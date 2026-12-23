<?php
/**
 * @file
 * Email for ticket notifications.
 *
 * When the site setting is on, a bell notification (assigned, mentioned,
 * activity on a watched ticket) is also emailed. Each person chooses on their
 * account page: every notification, a daily digest, or none. Notifications
 * someone has already read on the site are not emailed. Reactions stay in the
 * bell only.
 *
 * Every-notification emails go out at the end of the request that made the
 * notification; cron sends any that are left (for example after a mail
 * error). Digests go out from cron, at most once a day per person.
 */

/**
 * Email modes a person can choose.
 */
define('DROP_TICKETS_EMAIL_EACH', 'each');
define('DROP_TICKETS_EMAIL_DIGEST', 'digest');
define('DROP_TICKETS_EMAIL_OFF', 'off');

/**
 * Tells whether ticket notification emails are on for this site.
 *
 * @return bool
 *   TRUE when the Drop Tickets setting "Email notifications" is on.
 */
function drop_tickets_email_enabled() {
  return (bool) config_get('drop_tickets.settings', 'email_notifications');
}

/**
 * Returns the email modes, keyed by machine name, for the account form.
 *
 * @return array
 *   Mode => label.
 */
function drop_tickets_email_mode_options() {
  return array(
    DROP_TICKETS_EMAIL_EACH => t('Email me about each notification'),
    DROP_TICKETS_EMAIL_DIGEST => t('One email a day with what I missed'),
    DROP_TICKETS_EMAIL_OFF => t('No email (notifications stay in the bell)'),
  );
}

/**
 * Returns a person's email mode.
 *
 * @param int $uid
 *   Account ID.
 *
 * @return string
 *   One of the DROP_TICKETS_EMAIL_* modes. People who never chose get every
 *   notification.
 */
function drop_tickets_email_mode($uid) {
  $modes = &backdrop_static(__FUNCTION__, array());
  if (!isset($modes[$uid])) {
    $mode = db_query('SELECT mode FROM {drop_ticket_email_pref} WHERE uid = :uid', array(':uid' => $uid))->fetchField();
    $modes[$uid] = ($mode && array_key_exists($mode, drop_tickets_email_mode_options())) ? $mode : DROP_TICKETS_EMAIL_EACH;
  }
  return $modes[$uid];
}

/**
 * Saves a person's email mode.
 *
 * @param int $uid
 *   Account ID.
 * @param string $mode
 *   One of the DROP_TICKETS_EMAIL_* modes.
 */
function drop_tickets_email_set_mode($uid, $mode) {
  if (!array_key_exists($mode, drop_tickets_email_mode_options())) {
    return;
  }
  db_merge('drop_ticket_email_pref')
    ->key(array('uid' => $uid))
    ->fields(array('mode' => $mode))
    ->execute();
  backdrop_static_reset('drop_tickets_email_mode');
}

/**
 * Notification types that are emailed. Reactions stay in the bell only.
 *
 * @return string[]
 *   Notification types.
 */
function drop_tickets_email_types() {
  return array('assigned', 'mentioned', 'commented', 'updated', 'created');
}

/**
 * Called when a bell notification is created.
 *
 * Remembers it for sending at the end of the request when the person wants
 * every notification by email.
 *
 * @param int $notification_id
 *   The drop_notification row ID.
 * @param int $uid
 *   The recipient.
 * @param string $type
 *   The notification type.
 */
function drop_tickets_email_notification_created($notification_id, $uid, $type) {
  if (!drop_tickets_email_enabled() || !in_array($type, drop_tickets_email_types(), TRUE)) {
    return;
  }
  if (drop_tickets_email_mode($uid) !== DROP_TICKETS_EMAIL_EACH) {
    return;
  }
  $pending = &backdrop_static('drop_tickets_email_pending', array());
  if (!$pending) {
    backdrop_register_shutdown_function('drop_tickets_email_send_pending');
  }
  $pending[] = (int) $notification_id;
}

/**
 * Shutdown function: emails the notifications made during this request.
 */
function drop_tickets_email_send_pending() {
  $pending = &backdrop_static('drop_tickets_email_pending', array());
  foreach (array_unique($pending) as $notification_id) {
    drop_tickets_email_send_notification($notification_id);
  }
  $pending = array();
}

/**
 * Emails one notification, unless it was already emailed or read.
 *
 * @param int $notification_id
 *   The drop_notification row ID.
 *
 * @return bool
 *   TRUE when an email was sent.
 */
function drop_tickets_email_send_notification($notification_id) {
  $n = db_query('SELECT * FROM {drop_notification} WHERE nid = :nid', array(':nid' => $notification_id))->fetchObject();
  if (!$n || $n->emailed || $n->is_read) {
    return FALSE;
  }
  $account = user_load($n->uid);
  $item = $account ? drop_tickets_email_item($n, $account) : NULL;
  if (!$item) {
    // Nothing to send (blocked account, no address, ticket gone or hidden):
    // mark it so cron doesn't try again.
    drop_tickets_email_mark_sent(array($n->nid));
    return FALSE;
  }

  $result = backdrop_mail('drop_tickets', 'notification', $account->mail, user_preferred_language($account), array(
    'account' => $account,
    'item' => $item,
  ));
  if (!empty($result['result'])) {
    drop_tickets_email_mark_sent(array($n->nid));
    return TRUE;
  }
  watchdog('drop_tickets', 'Could not email notification @nid to @name.', array('@nid' => $n->nid, '@name' => $account->name), WATCHDOG_WARNING);
  return FALSE;
}

/**
 * Builds what an email says about one notification.
 *
 * @param object $n
 *   A drop_notification row.
 * @param object $account
 *   The recipient.
 *
 * @return array|null
 *   Keys: label, title, url, message, excerpt. NULL when nothing should be
 *   sent: blocked account, no email address, ticket deleted or hidden from
 *   the person.
 */
function drop_tickets_email_item($n, $account) {
  if (empty($account->status) || empty($account->mail)) {
    return NULL;
  }
  $tickets = entity_load('drop_ticket', array($n->tid));
  $ticket = $tickets ? reset($tickets) : NULL;
  if (!$ticket || drop_tickets_ticket_hidden($ticket, $account)) {
    return NULL;
  }

  $actor = $n->actor_uid ? user_load($n->actor_uid) : NULL;
  $name = $actor ? user_format_name($actor) : t('Someone');
  $messages = array(
    'assigned' => t('!actor assigned this ticket to you', array('!actor' => $name)),
    'mentioned' => $n->tcid
      ? t('!actor mentioned you in a comment', array('!actor' => $name))
      : t('!actor mentioned you in this ticket', array('!actor' => $name)),
    'commented' => t('!actor added a comment', array('!actor' => $name)),
    'updated' => t('!actor updated this ticket', array('!actor' => $name)),
    'created' => t('!actor created this ticket', array('!actor' => $name)),
  );

  // The comment that caused it, or the ticket itself.
  $html = '';
  if ($n->tcid) {
    $comments = entity_load('drop_ticket_comment', array($n->tcid));
    if ($comments) {
      $html = reset($comments)->body;
    }
  }
  elseif (in_array($n->type, array('created', 'assigned', 'mentioned'), TRUE)) {
    $html = isset($ticket->body) ? $ticket->body : '';
  }

  return array(
    'label' => drop_tickets_ticket_label($ticket),
    'title' => $ticket->title,
    'url' => url('drop/tickets/' . $ticket->tid, array('absolute' => TRUE)),
    'message' => isset($messages[$n->type]) ? $messages[$n->type] : $n->type,
    'excerpt' => drop_tickets_email_excerpt($html),
    'reason' => drop_tickets_email_reason($n->type),
  );
}

/**
 * Says why a person got a notification, for the email.
 *
 * Specific on purpose: it tells people which setting or habit to change, and
 * makes duplicate or unexpected emails easy to trace.
 *
 * @param string $type
 *   The notification type.
 *
 * @return string
 *   A short sentence fragment such as "you were mentioned".
 */
function drop_tickets_email_reason($type) {
  switch ($type) {
    case 'mentioned':
      return t('you were mentioned');

    case 'assigned':
      return t('the ticket was assigned to you');

    default:
      return t('you are watching this ticket');
  }
}

/**
 * Turns comment or ticket HTML into a short plain-text excerpt.
 *
 * Images are not sent (pasted screenshots can show private things, and the
 * email is plain text), but the excerpt says where one was: "[Image]", or
 * "[Image: alt text]". Otherwise a comment that is only a screenshot would
 * arrive empty.
 *
 * @param string $html
 *   The body HTML.
 *
 * @return string
 *   Up to 600 characters of plain text.
 */
function drop_tickets_email_excerpt($html) {
  if (trim((string) $html) === '') {
    return '';
  }
  $html = preg_replace_callback('~<img\b[^>]*>~i', function ($match) {
    $alt = preg_match('~\salt\s*=\s*"([^"]*)"~i', $match[0], $found) ? trim(decode_entities($found[1])) : '';
    $label = $alt !== '' ? t('Image: @alt', array('@alt' => $alt)) : t('Image');
    return ' [' . $label . '] ';
  }, (string) $html);
  $text = trim(backdrop_html_to_text($html));
  return truncate_utf8($text, 600, TRUE, TRUE);
}

/**
 * Marks notifications as emailed.
 *
 * @param int[] $notification_ids
 *   drop_notification row IDs.
 */
function drop_tickets_email_mark_sent(array $notification_ids) {
  if ($notification_ids) {
    db_update('drop_notification')
      ->fields(array('emailed' => REQUEST_TIME))
      ->condition('nid', $notification_ids, 'IN')
      ->execute();
  }
}

/**
 * Cron: sends leftover every-notification emails and the daily digests.
 */
function drop_tickets_email_cron() {
  if (!drop_tickets_email_enabled()) {
    return;
  }

  // Leftovers from the last day, at least five minutes old, for people who
  // want every notification (for example after a mail error).
  $rows = db_select('drop_notification', 'n')
    ->fields('n', array('nid', 'uid'))
    ->condition('n.emailed', 0)
    ->condition('n.is_read', 0)
    ->condition('n.type', drop_tickets_email_types(), 'IN')
    ->condition('n.created', REQUEST_TIME - 86400, '>=')
    ->condition('n.created', REQUEST_TIME - 300, '<')
    ->orderBy('n.nid')
    ->range(0, 200)
    ->execute()
    ->fetchAll();
  foreach ($rows as $row) {
    if (drop_tickets_email_mode($row->uid) === DROP_TICKETS_EMAIL_EACH) {
      drop_tickets_email_send_notification($row->nid);
    }
  }

  // Digests: people who chose one, last sent a day or more ago.
  $uids = db_select('drop_ticket_email_pref', 'p')
    ->fields('p', array('uid'))
    ->condition('p.mode', DROP_TICKETS_EMAIL_DIGEST)
    ->condition('p.digest_sent', REQUEST_TIME - 86400, '<=')
    ->execute()
    ->fetchCol();
  foreach ($uids as $uid) {
    drop_tickets_email_send_digest($uid);
  }
}

/**
 * Sends one person's digest of unread, not yet emailed notifications.
 *
 * @param int $uid
 *   Account ID.
 *
 * @return bool
 *   TRUE when a digest was sent.
 */
function drop_tickets_email_send_digest($uid) {
  $account = user_load($uid);
  if (!$account) {
    return FALSE;
  }
  // Notifications from the last week; older ones are stale news.
  $rows = db_select('drop_notification', 'n')
    ->fields('n')
    ->condition('n.uid', $uid)
    ->condition('n.emailed', 0)
    ->condition('n.is_read', 0)
    ->condition('n.type', drop_tickets_email_types(), 'IN')
    ->condition('n.created', REQUEST_TIME - 7 * 86400, '>=')
    ->orderBy('n.nid')
    ->execute()
    ->fetchAll();
  if (!$rows) {
    return FALSE;
  }

  $items = array();
  $nids = array();
  foreach ($rows as $n) {
    $nids[] = $n->nid;
    $item = drop_tickets_email_item($n, $account);
    if ($item) {
      $items[] = $item;
    }
  }
  if (!$items) {
    drop_tickets_email_mark_sent($nids);
    return FALSE;
  }

  $result = backdrop_mail('drop_tickets', 'digest', $account->mail, user_preferred_language($account), array(
    'account' => $account,
    'items' => $items,
  ));
  if (empty($result['result'])) {
    watchdog('drop_tickets', 'Could not email the ticket digest to @name.', array('@name' => $account->name), WATCHDOG_WARNING);
    return FALSE;
  }
  drop_tickets_email_mark_sent($nids);
  db_update('drop_ticket_email_pref')
    ->fields(array('digest_sent' => REQUEST_TIME))
    ->condition('uid', $uid)
    ->execute();
  return TRUE;
}

/**
 * Builds the notification and digest emails (called from drop_tickets_mail()).
 *
 * @param string $key
 *   'notification' or 'digest'.
 * @param array $message
 *   The message being built.
 * @param array $params
 *   'account' plus 'item' (notification) or 'items' (digest).
 */
function drop_tickets_email_build($key, array &$message, array $params) {
  $options = array('langcode' => $message['language']->langcode);
  $site = config_get('system.core', 'site_name');
  $account = $params['account'];

  if ($key === 'notification') {
    $item = $params['item'];
    $message['subject'] = t('[!site] !label: !title', array('!site' => $site, '!label' => $item['label'], '!title' => $item['title']), $options);
    $body = $item['message'] . ' (' . $item['label'] . ': ' . $item['title'] . ').';
    if ($item['excerpt'] !== '') {
      $body .= "\n\n" . $item['excerpt'];
    }
    $body .= "\n\n" . t('View the ticket: !url', array('!url' => $item['url']), $options);
    $message['body'][] = $body;
    $why = t('You got this email because @reason.', array('@reason' => $item['reason']), $options);
  }
  elseif ($key === 'digest') {
    $count = count($params['items']);
    $message['subject'] = format_plural($count, '[!site] 1 ticket notification', '[!site] @count ticket notifications', array('!site' => $site), $options);
    $message['body'][] = t('Here is what happened on tickets you follow since your last digest:', array(), $options);
    foreach ($params['items'] as $item) {
      $entry = $item['label'] . ': ' . $item['title'] . "\n" . $item['message'] . '.';
      if ($item['excerpt'] !== '') {
        $entry .= "\n" . truncate_utf8($item['excerpt'], 200, TRUE, TRUE);
      }
      $entry .= "\n" . $item['url'];
      $entry .= "\n" . t('(Because @reason.)', array('@reason' => $item['reason']), $options);
      $message['body'][] = $entry;
    }
    $why = t('You got this digest because you chose a daily summary of ticket notifications.', array(), $options);
  }
  else {
    return;
  }

  $message['body'][] = "--\n" . $why . ' ' . t('Notifications you have already seen on the site are not emailed. To change your email settings, go to !url', array('!url' => url('user/' . $account->uid . '/edit', array('absolute' => TRUE))), $options);
}
