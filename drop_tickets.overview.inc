<?php
/**
 * @file
 * Overview of the work: summary counts and milestone progress.
 *
 * Both parts are blocks, so a Site Architect can place them on any layout;
 * the Overview page (drop/tickets/overview) shows the two together. Every
 * count goes through the drop_ticket_access query tag, so people only count
 * tickets they can see.
 */

/**
 * Page callback: the tickets overview.
 */
function drop_tickets_overview_page() {
  backdrop_set_title(t('Overview'));
  return array(
    'summary'    => drop_tickets_overview_summary(),
    'milestones_heading' => array(
      '#markup' => '<h2 class="drop-tickets-overview-heading">' . t('Milestone progress') . '</h2>',
    ),
    'milestones' => drop_tickets_overview_milestones(),
  );
}

/**
 * Builds a ticket count query with the filters every overview count shares.
 *
 * @return SelectQuery
 *   Tickets the viewer can see, not imported, not discussions.
 */
function _drop_tickets_overview_query() {
  return db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->isNull('t.import_id')
    ->condition('t.type', 'discussion', '!=');
}

/**
 * Counts the tickets matching a query.
 *
 * @param SelectQuery $query
 *   A query from _drop_tickets_overview_query().
 *
 * @return int
 */
function _drop_tickets_overview_count($query) {
  return (int) $query->countQuery()->execute()->fetchField();
}

/**
 * Returns the counts shown in the summary block.
 *
 * @return array
 *   Keys: milestones, open, unassigned, finished, overdue.
 */
function drop_tickets_overview_counts() {
  $open     = drop_tickets_open_statuses();
  $finished = drop_tickets_finished_statuses();
  $counts = array_fill_keys(array('milestones', 'open', 'unassigned', 'finished', 'overdue'), 0);

  if ($open) {
    $counts['milestones'] = _drop_tickets_overview_count(_drop_tickets_overview_query()
      ->condition('t.type', 'milestone')
      ->condition('t.status', $open, 'IN'));

    $counts['open'] = _drop_tickets_overview_count(_drop_tickets_overview_query()
      ->condition('t.type', 'milestone', '!=')
      ->condition('t.status', $open, 'IN'));

    $counts['unassigned'] = _drop_tickets_overview_count(_drop_tickets_overview_query()
      ->condition('t.type', 'milestone', '!=')
      ->condition('t.status', $open, 'IN')
      ->condition('t.assignee_mode', 'user')
      ->condition(db_or()->isNull('t.assignee_uid')->condition('t.assignee_uid', 0)));

    $counts['overdue'] = _drop_tickets_overview_count(_drop_tickets_overview_query()
      ->condition('t.status', $open, 'IN')
      ->condition('t.due_date', 0, '>')
      ->condition('t.due_date', drop_tickets_today_start(), '<'));
  }
  if ($finished) {
    // The last edit stands in for the date a ticket was finished.
    $counts['finished'] = _drop_tickets_overview_count(_drop_tickets_overview_query()
      ->condition('t.type', 'milestone', '!=')
      ->condition('t.status', $finished, 'IN')
      ->condition('t.changed', REQUEST_TIME - DROP_TICKETS_FINISHED_RECENT_DAYS * 86400, '>='));
  }
  return $counts;
}

/**
 * Builds the summary block: four counts, each linking to its list.
 *
 * @return array
 *   Render array.
 */
function drop_tickets_overview_summary() {
  $counts = drop_tickets_overview_counts();

  $tiles = array(
    'milestones' => array(
      'label' => t('Open milestones'),
      'icon'  => 'flag-checkered',
      'count' => $counts['milestones'],
      'note'  => '',
      'status' => 'milestones',
    ),
    'open' => array(
      'label' => t('Open tickets'),
      'icon'  => 'list-checks',
      'count' => $counts['open'],
      'note'  => $counts['unassigned'] ? format_plural($counts['unassigned'], '1 unassigned', '@count unassigned') : '',
      'status' => 'open_work',
    ),
    'finished' => array(
      'label' => t('Finished'),
      'icon'  => 'check-circle',
      'count' => $counts['finished'],
      'note'  => t('last @days days', array('@days' => DROP_TICKETS_FINISHED_RECENT_DAYS)),
      'status' => 'finished_recent',
    ),
    'overdue' => array(
      'label' => t('Overdue'),
      'icon'  => 'warning-circle',
      'count' => $counts['overdue'],
      'note'  => '',
      'status' => 'overdue',
    ),
  );

  $html = '<div class="drop-tickets-overview-tiles">';
  foreach ($tiles as $key => $tile) {
    $classes = array('drop-tickets-tile', 'drop-tickets-tile--' . $key);
    if ($key === 'overdue' && $tile['count']) {
      $classes[] = 'drop-tickets-tile--alert';
    }
    $inner = '<span class="drop-tickets-tile-label">'
      . icon($tile['icon'], array('attributes' => array('width' => 16, 'height' => 16, 'aria-hidden' => 'true')))
      . ' ' . check_plain($tile['label']) . '</span>'
      . '<span class="drop-tickets-tile-count">' . (int) $tile['count'] . '</span>'
      . ($tile['note'] !== '' ? '<span class="drop-tickets-tile-note">' . check_plain($tile['note']) . '</span>' : '');
    $html .= l($inner, 'drop/tickets', array(
      'html' => TRUE,
      'query' => array('status' => $tile['status'], 'pid' => 'all'),
      'attributes' => array('class' => $classes),
    ));
  }
  $html .= '</div>';

  return array(
    '#markup' => $html,
    '#attached' => array(
      'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
    ),
  );
}

/**
 * Builds the milestone progress block: open milestones, soonest due first.
 *
 * @param int $limit
 *   The most milestones to list; 0 for all.
 *
 * @return array
 *   Render array.
 */
function drop_tickets_overview_milestones($limit = 0) {
  $open = drop_tickets_open_statuses();
  $milestones = array();
  if ($open) {
    $query = db_select('drop_ticket', 't')
      ->addTag('drop_ticket_access')
      ->fields('t', array('tid', 'title', 'status', 'pid', 'ticket_number', 'due_date'))
      ->isNull('t.import_id')
      ->condition('t.type', 'milestone')
      ->condition('t.status', $open, 'IN');
    // Milestones with a due date first, soonest first; then the rest by title.
    $query->addExpression('CASE WHEN t.due_date IS NULL OR t.due_date = 0 THEN 1 ELSE 0 END', 'no_due');
    $query->orderBy('no_due')->orderBy('t.due_date')->orderBy('t.title');
    if ($limit) {
      $query->range(0, $limit);
    }
    $milestones = $query->execute()->fetchAll();
  }

  $attached = array(
    'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
  );
  if (!$milestones) {
    return array(
      '#markup' => '<p class="drop-tickets-empty">' . t('No open milestones. A milestone is a goal to reach, with the work as its child tickets and, if you like, a target date.') . '</p>',
      '#attached' => $attached,
    );
  }

  $tids     = array_map('intval', array_column($milestones, 'tid'));
  $progress = drop_tickets_milestone_progress($tids);
  $pids     = array_unique(array_filter(array_column($milestones, 'pid')));
  $projects = $pids ? entity_load('drop_project', $pids) : array();

  $rows = array();
  foreach ($milestones as $milestone) {
    $project  = isset($projects[$milestone->pid]) ? $projects[$milestone->pid] : NULL;
    $overdue  = drop_tickets_ticket_is_overdue($milestone);
    $total    = isset($progress[$milestone->tid]) ? $progress[$milestone->tid]['total'] : 0;
    $finished = isset($progress[$milestone->tid]) ? $progress[$milestone->tid]['finished'] : 0;

    $due = $milestone->due_date ? format_date($milestone->due_date, 'custom', 'M j, Y') : t('No target date');
    if ($overdue) {
      $due = '<span class="drop-tickets-milestone-due--overdue" title="' . check_plain(t('Overdue')) . '">'
        . icon('warning-circle', array('attributes' => array('width' => 12, 'height' => 12, 'aria-hidden' => 'true')))
        . ' ' . $due . '</span>';
    }

    $rows[] = array(
      'data' => array(
        array(
          'data' => l($milestone->title, 'drop/tickets/' . $milestone->tid)
            . '<span class="drop-tickets-overview-project">' . ($project ? check_plain($project->name) : '') . '</span>',
          'class' => array('drop-tickets-overview-col-title'),
        ),
        array('data' => drop_tickets_progress_bar($finished, $total, $overdue), 'class' => array('drop-tickets-overview-col-progress')),
        array('data' => $due, 'class' => array('drop-tickets-overview-col-due')),
      ),
      'class' => $overdue ? array('drop-row-overdue') : array(),
    );
  }

  $build = array(
    '#attached' => $attached,
    'table' => array(
      '#theme' => 'table',
      '#header' => array(t('Milestone'), t('Progress'), t('Target date')),
      '#rows' => $rows,
      '#attributes' => array('class' => array('drop-tickets-overview-milestones')),
    ),
  );
  if ($limit && count($milestones) >= $limit) {
    $build['more'] = array(
      '#markup' => '<p class="drop-tickets-overview-more">' . l(t('All open milestones'), 'drop/tickets', array('query' => array('status' => 'milestones', 'pid' => 'all'))) . '</p>',
    );
  }
  return $build;
}

/**
 * Builds the "My tickets" block: open tickets assigned to the viewer.
 *
 * Highest priority first, then oldest. Goes through the drop_ticket_access
 * query tag, so tickets the viewer can no longer see are left out.
 *
 * @param int $limit
 *   The most tickets to list; 0 for all.
 *
 * @return array
 *   Render array.
 */
function drop_tickets_my_tickets_block($limit = 10) {
  global $user;
  $attached = array(
    'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
  );
  $active = drop_tickets_active_statuses();
  $tids = array();
  if ($user->uid && $active) {
    $query = db_select('drop_ticket', 't')
      ->addTag('drop_ticket_access')
      ->fields('t', array('tid'))
      ->isNull('t.import_id')
      ->condition('t.assignee_uid', $user->uid)
      ->condition('t.status', $active, 'IN')
      ->orderBy('t.priority', 'DESC')
      ->orderBy('t.created', 'ASC');
    // One more than shown tells whether to link to the full list.
    if ($limit) {
      $query->range(0, $limit + 1);
    }
    $tids = $query->execute()->fetchCol();
  }

  if (!$tids) {
    return array(
      '#markup' => '<p class="drop-tickets-empty">' . t('Nothing is assigned to you right now.') . '</p>',
      '#attached' => $attached,
    );
  }

  $has_more = $limit && count($tids) > $limit;
  if ($has_more) {
    array_pop($tids);
  }
  $tickets  = entity_load('drop_ticket', $tids);
  $statuses = drop_tickets_status_options();
  $can_close = user_access('close drop_tickets');

  $items = array();
  foreach ($tids as $tid) {
    if (!isset($tickets[$tid])) {
      continue;
    }
    $ticket  = $tickets[$tid];
    $overdue = drop_tickets_ticket_is_overdue($ticket);
    $meta = '';
    if ($ticket->due_date) {
      $due = format_date($ticket->due_date, 'custom', 'M j');
      $meta .= '<span class="drop-tickets-my-due' . ($overdue ? ' drop-tickets-my-due--overdue' : '') . '">'
        . check_plain($overdue ? t('@date, overdue', array('@date' => $due)) : $due) . '</span>';
    }
    $status = isset($statuses[$ticket->status]) ? $statuses[$ticket->status] : $ticket->status;
    $meta .= '<span class="drop-tickets-my-status drop-ticket-status--' . check_plain($ticket->status) . '">' . check_plain($status) . '</span>';
    $done = $can_close ? l(t('Mark done'), 'drop/tickets/' . $tid . '/done', array('query' => backdrop_get_destination())) : '';

    $items[] = '<li class="drop-tickets-my-item' . ($overdue ? ' drop-tickets-my-item--overdue' : '') . '">'
      . '<span class="drop-tickets-my-title">' . l(drop_tickets_ticket_label($ticket) . ': ' . $ticket->title, 'drop/tickets/' . $tid) . '</span>'
      . '<span class="drop-tickets-my-meta">' . $meta . '</span>'
      . ($done ? '<span class="drop-tickets-my-done">' . $done . '</span>' : '')
      . '</li>';
  }

  $html = '<ul class="drop-tickets-my-list">' . implode('', $items) . '</ul>';
  if ($has_more) {
    $html .= '<p class="drop-tickets-overview-more">' . l(t('All my tickets'), 'drop/tickets', array('query' => array('assignee' => 'me', 'pid' => 'all'))) . '</p>';
  }
  return array('#markup' => $html, '#attached' => $attached);
}

/**
 * Builds the "Notifications" block: the viewer's unread notifications.
 *
 * Empty (so the block is not shown) when there are none. Tickets the viewer
 * can no longer see are left out, as in the bell's count.
 *
 * @param int $limit
 *   The most notifications to list.
 *
 * @return array
 *   Render array, or an empty array when there is nothing unread.
 */
function drop_tickets_notifications_block($limit = 10) {
  global $user;
  if (!$user->uid) {
    return array();
  }
  $query = db_select('drop_notification', 'n');
  $query->innerJoin('drop_ticket', 't', 't.tid = n.tid');
  $query->fields('n')
    ->condition('n.uid', $user->uid)
    ->condition('n.is_read', 0)
    ->addTag('drop_ticket_access')
    ->addMetaData('account', $user)
    ->orderBy('n.created', 'DESC');
  if ($limit) {
    $query->range(0, $limit);
  }
  $unread = $query->execute()->fetchAll();
  if (!$unread) {
    return array();
  }

  $tickets = entity_load('drop_ticket', array_unique(array_column($unread, 'tid')));
  $pids    = array_filter(array_unique(array_map(function ($t) { return $t->pid; }, $tickets)));
  $projects = $pids ? entity_load('drop_project', $pids) : array();
  $actor_uids = array_unique(array_column($unread, 'actor_uid'));
  $actors = $actor_uids ? user_load_multiple($actor_uids) : array();
  $type_labels = array(
    'assigned'  => t('assigned to you'),
    'commented' => t('new comment'),
    'updated'   => t('updated'),
  );

  $items = '';
  foreach ($unread as $n) {
    if (!isset($tickets[$n->tid])) {
      continue;
    }
    $ticket  = $tickets[$n->tid];
    $project = isset($projects[$ticket->pid]) ? $projects[$ticket->pid] : NULL;
    $actor   = isset($actors[$n->actor_uid]) ? $actors[$n->actor_uid]->name : '';
    $type    = isset($type_labels[$n->type]) ? $type_labels[$n->type] : $n->type;
    $meta    = $type . ($actor ? ' · ' . $actor : '') . ' · ' . format_date($n->created, 'custom', 'M j');
    $items .= '<li class="drop-tickets-my-item">'
      . '<span class="drop-tickets-my-title">' . l(drop_tickets_ticket_label($ticket, $project) . ': ' . $ticket->title, 'drop/tickets/' . $n->tid) . '</span>'
      . '<span class="drop-tickets-my-meta">' . check_plain($meta) . '</span>'
      . '</li>';
  }

  return array(
    '#markup' => '<ul class="drop-tickets-my-list">' . $items . '</ul>'
      . '<p class="drop-tickets-overview-more">' . l(t('View all'), 'drop/notifications') . '</p>',
    '#attached' => array('css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css')),
  );
}
