<?php
/**
 * @file
 * Page callbacks for Drop Tickets.
 */

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

/**
 * Returns a child-count badge HTML string for use in ticket list rows.
 *
 * @param array $child_counts
 *   Map of tid => child count, from a bulk query.
 * @param int $tid
 *   The ticket ID to look up.
 *
 * @return string
 */
function _drop_tickets_child_count_badge(array $child_counts, $tid) {
  if (empty($child_counts[$tid])) {
    return '';
  }
  $count = (int) $child_counts[$tid];
  return ' <span class="drop-tickets-child-count" title="' . format_plural($count, '1 subtask', '@count subtasks') . '">'
    . icon('git-branch', array('attributes' => array('width' => 11, 'height' => 11)))
    . ' ' . $count
    . '</span>';
}

/**
 * Returns the subtask badge for a ticket row: progress for a milestone.
 *
 * @param object $ticket
 *   The ticket row.
 * @param array $child_counts
 *   Map of tid => child count.
 * @param array $milestone_progress
 *   Result of drop_tickets_milestone_progress() for the rows on the page.
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_child_badge($ticket, array $child_counts, array $milestone_progress) {
  if ($ticket->type === 'milestone') {
    return drop_tickets_milestone_chip(isset($milestone_progress[$ticket->tid]) ? $milestone_progress[$ticket->tid] : NULL);
  }
  return _drop_tickets_child_count_badge($child_counts, $ticket->tid);
}

/**
 * Returns the IDs of the milestones among a list of ticket rows.
 *
 * @param array $tickets
 *   Ticket rows with tid and type.
 *
 * @return int[]
 */
function _drop_tickets_milestone_tids(array $tickets) {
  $tids = array();
  foreach ($tickets as $ticket) {
    if (isset($ticket->type) && $ticket->type === 'milestone') {
      $tids[] = (int) $ticket->tid;
    }
  }
  return $tids;
}

/**
 * Returns a small overdue marker for a ticket row, or '' when not overdue.
 *
 * @param object $ticket
 *   The ticket row, with due_date and status.
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_overdue_flag($ticket) {
  if (!drop_tickets_ticket_is_overdue($ticket)) {
    return '';
  }
  $title = t('Overdue: due @date', array('@date' => format_date($ticket->due_date, 'custom', 'M j, Y')));
  return ' <span class="drop-tickets-overdue-flag" title="' . check_plain($title) . '">'
    . icon('warning-circle', array('attributes' => array('width' => 12, 'height' => 12, 'aria-hidden' => 'true')))
    . '<span class="element-invisible">' . check_plain($title) . '</span>'
    . '</span>';
}

/**
 * Returns the "Add child ticket" button for a ticket page.
 *
 * It opens the add form in a modal (drop/tickets/add is a modal path); saving
 * reloads the parent's page, where the child shows under Linked tickets.
 * Without JavaScript the link opens the form and returns to the parent.
 *
 * @param DropTicket $ticket
 *   The parent ticket.
 *
 * @return string
 *   HTML for the link, styled as a small outline button.
 */
function _drop_tickets_add_child_link(DropTicket $ticket) {
  $options = drop_suite_return_link_options(array(
    'query'      => array('parent_tid' => $ticket->tid),
    'attributes' => array('class' => array('drop-section-add', 'drop-tickets-add-child')),
  ));
  drop_suite_modal_link_options('drop/tickets/add', $options);
  return l(t('Add child ticket'), 'drop/tickets/add', $options);
}

/**
 * Renders the progress panel at the top of a milestone's page.
 *
 * @param DropTicket $ticket
 *   The milestone.
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_milestone_panel(DropTicket $ticket) {
  $progress = drop_tickets_milestone_progress(array($ticket->tid));
  $total    = isset($progress[$ticket->tid]) ? $progress[$ticket->tid]['total'] : 0;
  $finished = isset($progress[$ticket->tid]) ? $progress[$ticket->tid]['finished'] : 0;
  $overdue  = drop_tickets_ticket_is_overdue($ticket);
  $is_finished = in_array($ticket->status, drop_tickets_finished_statuses(), TRUE);

  if ($ticket->due_date) {
    $date = format_date($ticket->due_date, 'custom', 'M j, Y');
    $due = $overdue
      ? '<span class="drop-tickets-milestone-due drop-tickets-milestone-due--overdue">' . t('Overdue: was due @date', array('@date' => $date)) . '</span>'
      : '<span class="drop-tickets-milestone-due">' . t('Due @date', array('@date' => $date)) . '</span>';
  }
  else {
    $due = '<span class="drop-tickets-milestone-due drop-tickets-milestone-due--none">' . t('No target date') . '</span>';
  }

  $html = '<div class="drop-tickets-card drop-tickets-milestone-panel">';
  $html .= '<div class="drop-tickets-milestone-panel-head">'
    . '<span class="drop-tickets-section-heading">'
    . icon('flag-checkered', array('attributes' => array('width' => 14, 'height' => 14, 'aria-hidden' => 'true')))
    . ' ' . t('Milestone progress') . '</span>'
    . $due
    . '</div>';
  $html .= drop_tickets_progress_bar($finished, $total, $overdue);
  if (!$total) {
    $html .= '<p class="drop-tickets-milestone-note">' . t('Add child tickets for the work this milestone needs. Its progress counts them as they are marked Done or Closed.') . '</p>';
    if (drop_tickets_ticket_access('create')) {
      $html .= '<p class="drop-tickets-milestone-add">' . _drop_tickets_add_child_link($ticket) . '</p>';
    }
  }
  elseif ($finished === $total && !$is_finished) {
    $html .= '<p class="drop-tickets-milestone-note">' . t('All tickets in this milestone are finished. Set its status to Done or Closed when the goal is met.') . '</p>';
  }
  $html .= '</div>';
  return $html;
}

/**
 * Bulk-load comment info for a set of tickets.
 *
 * Returns a map keyed by tid with: count, last_created, last_body,
 * last_format, last_author. Tickets with no comments are omitted.
 *
 * @param int[] $tids
 *
 * @return array
 */
function _drop_tickets_bulk_comment_info(array $tids) {
  $info = array();
  if (empty($tids)) {
    return $info;
  }

  // Count + max(created) per ticket.
  $agg = db_select('drop_ticket_comment', 'c')
    ->fields('c', array('tid'))
    ->condition('c.tid', $tids, 'IN')
    ->groupBy('c.tid');
  $agg->addExpression('COUNT(*)', 'cnt');
  $agg->addExpression('MAX(c.created)', 'last_created');
  foreach ($agg->execute()->fetchAll() as $r) {
    $info[(int) $r->tid] = array(
      'count'        => (int) $r->cnt,
      'last_created' => (int) $r->last_created,
      'last_body'    => '',
      'last_format'  => NULL,
      'last_author'  => '',
    );
  }

  if (empty($info)) {
    return $info;
  }

  // Fetch the actual latest-comment row for each ticket. Using a correlated
  // sub-select keeps this a single round trip.
  $sql = "SELECT c.tid, c.body, c.body_format, c.uid, c.created
          FROM {drop_ticket_comment} c
          INNER JOIN (
            SELECT tid, MAX(created) AS mc
            FROM {drop_ticket_comment}
            WHERE tid IN (:tids)
            GROUP BY tid
          ) latest ON latest.tid = c.tid AND latest.mc = c.created";
  $rows = db_query($sql, array(':tids' => array_keys($info)))->fetchAll();

  // Collect author uids for a single user_load_multiple.
  $author_uids = array();
  foreach ($rows as $row) {
    if ($row->uid) {
      $author_uids[(int) $row->uid] = (int) $row->uid;
    }
  }
  $authors = $author_uids ? user_load_multiple($author_uids) : array();

  // It's possible (though unlikely) for two comments to share max(created).
  // In that case we take whichever row comes first.
  $seen = array();
  foreach ($rows as $row) {
    $tid = (int) $row->tid;
    if (isset($seen[$tid])) {
      continue;
    }
    $seen[$tid] = TRUE;
    $info[$tid]['last_body']   = $row->body;
    $info[$tid]['last_format'] = $row->body_format;
    $uid = (int) $row->uid;
    $info[$tid]['last_author'] = ($uid && isset($authors[$uid]))
      ? user_format_name($authors[$uid])
      : t('Anonymous');
  }

  return $info;
}

/**
 * Render the combined "comment count + relative date" table cell.
 *
 * When there is a latest comment, the cell carries data attributes that
 * the popover JS behavior reads on hover to display body + author + date.
 *
 * @param int $tid
 * @param array $info
 *   Output of _drop_tickets_bulk_comment_info().
 *
 * @return string
 */
function _drop_tickets_comment_cell_markup($tid, array $info) {
  if (empty($info[$tid]) || $info[$tid]['count'] === 0) {
    return '<span class="drop-tickets-comment-count drop-tickets-comment-count--none">—</span>';
  }

  $row   = $info[$tid];
  $count = (int) $row['count'];
  $when  = (int) $row['last_created'];

  $rel   = format_interval(REQUEST_TIME - $when, 1) . ' ' . t('ago');
  $abs   = format_date($when, 'short');

  // Render the latest body through its text format, then strip tags for the
  // popover snippet. This keeps the popover lightweight while still using
  // the same filter pipeline as the ticket view.
  $body_html = check_markup($row['last_body'], $row['last_format']);
  $body_text = trim(preg_replace('/\s+/', ' ', strip_tags($body_html)));
  $snippet   = truncate_utf8($body_text, 400, TRUE, TRUE);

  $attrs = array(
    'class'              => 'drop-tickets-comment-cell has-popover',
    'data-popover-body'  => $snippet,
    'data-popover-meta'  => t('@author — @when', array('@author' => $row['last_author'], '@when' => $abs)),
    'data-popover-count' => format_plural($count, '1 comment', '@count comments'),
  );
  $attr_str = '';
  foreach ($attrs as $k => $v) {
    $attr_str .= ' ' . $k . '="' . check_plain($v) . '"';
  }

  return '<span' . $attr_str . '>'
    . '<span class="drop-tickets-comment-count">' . $count . '</span>'
    . '<span class="drop-tickets-comment-when">' . check_plain($rel) . '</span>'
    . '</span>';
}

/**
 * Returns the assignee field HTML for the ticket view sidebar.
 *
 * Editors get an inline SELECT; viewers get a static label.
 *
 * @param DropTicket $ticket
 *
 * @return string
 */
function _drop_tickets_assignee_field(DropTicket $ticket) {
  if (!drop_tickets_ticket_access('update', $ticket)) {
    return drop_tickets_assignee_label($ticket);
  }

  // Encode the current ticket value as a select option value.
  if ($ticket->assignee_mode === 'team') {
    $current_val = 'team';
  }
  elseif ($ticket->assignee_mode === 'on_hold') {
    $current_val = 'on_hold';
  }
  elseif (!empty($ticket->assignee_uid)) {
    $current_val = (string) (int) $ticket->assignee_uid;
  }
  else {
    $current_val = '';
  }

  $team = drop_tickets_assignee_options();

  $select = '<select class="drop-tickets-assignee-select"'
    . ' data-endpoint="' . url('drop/tickets/' . $ticket->tid . '/inline-assignee') . '"'
    . ' data-token="' . backdrop_get_token('drop_tickets_inline_assignee') . '"'
    . ' data-current="' . check_plain($current_val) . '">';
  $select .= '<option value=""' . ($current_val === '' ? ' selected' : '') . '>— ' . t('Unassigned') . ' —</option>';
  $select .= '<option value="team"' . ($current_val === 'team' ? ' selected' : '') . '>' . t('Anyone') . '</option>';
  $select .= '<option value="on_hold"' . ($current_val === 'on_hold' ? ' selected' : '') . '>' . t('On Hold') . '</option>';
  foreach ($team as $uid => $name) {
    $select .= '<option value="' . (int) $uid . '"' . ($current_val === (string) $uid ? ' selected' : '') . '>' . check_plain($name) . '</option>';
  }
  $select .= '</select>';

  return $select;
}

/**
 * Returns inline priority select for editors, or static label for viewers.
 */
function _drop_tickets_priority_field(DropTicket $ticket) {
  $priority_labels = drop_suite_priority_labels();

  if (!drop_tickets_ticket_access('update', $ticket)) {
    $label = isset($priority_labels[$ticket->priority]) ? $priority_labels[$ticket->priority] : '—';
    return check_plain($label);
  }

  $select = '<select class="drop-tickets-priority-select drop-priority-' . check_plain(drop_suite_priority_class($ticket->priority)) . '"'
    . ' data-endpoint="' . url('drop/tickets/' . $ticket->tid . '/inline-priority') . '"'
    . ' data-token="' . backdrop_get_token('drop_tickets_inline_priority') . '"'
    . ' data-current="' . (int) $ticket->priority . '">';
  foreach ($priority_labels as $key => $label) {
    $select .= '<option value="' . (int) $key . '"' . ($key == $ticket->priority ? ' selected' : '') . '>' . check_plain($label) . '</option>';
  }
  $select .= '</select>';

  return $select;
}

// ---------------------------------------------------------------------------
// Ticket list
// ---------------------------------------------------------------------------

/**
 * Applies the main ticket list's status, ticket type, and subtask filters.
 *
 * @param SelectQueryInterface $query
 *   A query on {drop_ticket} with the alias "t".
 * @param string $status
 *   A status key, or one of drop_tickets_list_status_extras(), or 'all'
 *   (active) or 'imported'.
 * @param bool $show_children
 *   FALSE to leave out subtasks.
 * @param string $type
 *   '' for all work (every type but discussions), 'any' for every type, or a
 *   type key. See drop_tickets_list_type_param().
 */
function _drop_tickets_filter_ticket_list_query($query, $status, $show_children, $type = '') {
  if ($status === 'imported') {
    $query->isNotNull('t.import_id');
    return;
  }

  $query->isNull('t.import_id');
  _drop_tickets_list_legacy_status($status, $type);

  // Discussions aren't work: they have their own statuses, and would skew
  // Open work and Overdue. "All work" leaves them out; the list says how many
  // it hides.
  if ($type === '') {
    $query->condition('t.type', 'discussion', '!=');
  }
  elseif ($type !== 'any') {
    $query->condition('t.type', $type);
  }
  if (!$show_children) {
    $query->condition(db_or()->condition('t.parent_tid', 0)->isNull('t.parent_tid'));
  }

  if ($status === 'all') {
    // Active: ordinary tickets that aren't on ice or closed, and discussions
    // that haven't concluded.
    $query->condition('t.status', array_merge(drop_tickets_active_statuses(), drop_tickets_active_discussion_statuses()), 'IN');
  }
  elseif ($status === 'open_work') {
    // Open (not Done yet). For all work, without the milestones that group
    // it: the overview's "Open tickets" count.
    if ($type === '') {
      $query->condition('t.type', 'milestone', '!=');
    }
    $query->condition('t.status', array_merge(drop_tickets_open_statuses(), drop_tickets_active_discussion_statuses()), 'IN');
  }
  elseif ($status === 'overdue') {
    // Open work past its due date: the overview's "Overdue" count. A
    // discussion's date is when it should be decided, not a deadline.
    $query->condition('t.type', 'discussion', '!=');
    $query->condition('t.status', drop_tickets_open_statuses(), 'IN');
    $query->condition('t.due_date', 0, '>');
    $query->condition('t.due_date', drop_tickets_today_start(), '<');
  }
  elseif ($status === 'finished_recent') {
    // Finished in the last 30 days: the overview's "Finished" count. The last
    // edit stands in for the finishing date.
    if ($type === '') {
      $query->condition('t.type', 'milestone', '!=');
    }
    $query->condition('t.status', array_merge(drop_tickets_finished_statuses(), array('disc_concluded')), 'IN');
    $query->condition('t.changed', REQUEST_TIME - DROP_TICKETS_FINISHED_RECENT_DAYS * 86400, '>=');
  }
  elseif (!in_array($status, drop_tickets_list_status_extras(), TRUE)) {
    $query->condition('t.status', $status);
  }
}

/**
 * Renders the Display menu for a ticket list.
 *
 * Collects options that change how a list looks (not which tickets are in
 * it) behind one small button, so they don't crowd the filters. Each option
 * is a link that flips it and keeps the current filters. drop_tickets.js opens
 * and closes the list.
 *
 * @param array $items
 *   A list of options, each an array with:
 *   - title: The option label.
 *   - on: TRUE when the option is currently on.
 *   - href: The path to link to.
 *   - query: The query for the link, with the option flipped.
 *
 * @return string
 *   The menu markup.
 */
function _drop_tickets_display_menu_html(array $items) {
  static $counter = 0;
  $counter++;
  $list_id = 'drop-tickets-display-list-' . $counter;
  $on_count = 0;
  $links = '';
  foreach ($items as $item) {
    if ($item['on']) {
      $on_count++;
    }
    $mark = icon($item['on'] ? 'check-square' : 'square', array('attributes' => array('width' => 15, 'height' => 15)));
    $state = '<span class="element-invisible">' . ($item['on'] ? t('(on)') : t('(off)')) . '</span>';
    $links .= '<li>' . l($mark . ' ' . check_plain($item['title']) . ' ' . $state, $item['href'], array(
      'query' => $item['query'],
      'html' => TRUE,
      'attributes' => array('class' => array('drop-tickets-display-menu__item', $item['on'] ? 'is-on' : 'is-off')),
    )) . '</li>';
  }
  $count = $on_count ? ' <span class="drop-tickets-display-menu__count">' . $on_count . '</span>' : '';
  // A plain button and list, not <details>: themes style details and summary
  // as collapsible fieldsets (with their own triangle), which would fight
  // this button. Without JavaScript the options just show as a list.
  return '<div class="drop-tickets-display-menu">'
    . '<button type="button" class="drop-tickets-display-menu__button" aria-expanded="false" aria-controls="' . $list_id . '" title="' . t('Change how this list looks') . '">'
    . icon('sliders-horizontal', array('attributes' => array('width' => 14, 'height' => 14)))
    . ' <span>' . t('Display') . '</span>' . $count . '</button>'
    . '<ul class="drop-tickets-display-menu__list" id="' . $list_id . '">' . $links . '</ul>'
    . '</div>';
}

/**
 * Cleans an assignee value from the URL or saved Project Mode filters.
 *
 * @param mixed $value
 *   A uid, or "me".
 *
 * @return string|int
 *   'me', a positive uid, or '' when the value is not usable.
 */
function _drop_tickets_assignee_param($value) {
  if ($value === 'me') {
    return 'me';
  }
  if (is_numeric($value) && (int) $value > 0) {
    return (int) $value;
  }
  return '';
}

/**
 * Turns a cleaned assignee value into the uid to filter on.
 *
 * @param string|int $param
 *   A value from _drop_tickets_assignee_param().
 *
 * @return int
 *   The uid, or 0 for no assignee filter.
 */
function _drop_tickets_assignee_param_uid($param) {
  if ($param === 'me') {
    return (int) $GLOBALS['user']->uid;
  }
  return (int) $param;
}

/**
 * Page callback: ticket list with status and project filters.
 */
function drop_tickets_list_page() {
  global $user;
  backdrop_set_title(t('Tickets'));

  // Persist the Show-tags toggle before rendering — call issues a redirect.
  _drop_tickets_handle_show_tags_toggle('drop/tickets');

  $output = array(
    '#attached' => array(
      'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
      'js'  => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.js'),
    ),
  );

  // Status filter.
  // 'all'         = all non-done tickets (default)
  // 'all_tickets' = truly everything including done
  // 'imported'    = imported tickets only
  // anything else = a specific status value
  $valid_statuses = array_merge(array('all', 'imported'), drop_tickets_list_status_extras(), array_keys(drop_tickets_all_status_options()));
  $status = (isset($_GET['status']) && in_array($_GET['status'], $valid_statuses))
    ? $_GET['status']
    : 'all';

  // Type filter: all work (the default; every type but discussions), every
  // type, or one type.
  $type = drop_tickets_list_type_param(isset($_GET['type']) ? $_GET['type'] : '');
  _drop_tickets_list_legacy_status($status, $type);

  // Search query.
  $search = isset($_GET['search']) ? trim($_GET['search']) : '';

  // Project filter: a project ID, 'mine' (My projects, Drop Teams) or 'all'.
  // With no project in the URL, people in a project team start on My
  // projects.
  $pid_param = isset($_GET['pid']) ? drop_tickets_project_param($_GET['pid']) : drop_tickets_project_param_default();

  // Assignee filter: a person's uid, or "me" for whoever is viewing (the My
  // tickets tab, so one bookmark works for everyone). $assignee_param keeps
  // the form used in the URL; $assignee_filter is the uid to filter on.
  $assignee_param  = isset($_GET['assignee']) ? _drop_tickets_assignee_param($_GET['assignee']) : '';
  $assignee_filter = _drop_tickets_assignee_param_uid($assignee_param);

  // Tag filter.
  $tag_filter = (!empty($_GET['tag']) && is_numeric($_GET['tag'])) ? (int) $_GET['tag'] : 0;

  // Subtasks show by default; ?show_children=0 hides them. Older links with
  // show_children=1 still mean "show".
  $show_children = !isset($_GET['show_children']) || (string) $_GET['show_children'] !== '0';

  // Sort: most recent activity (edit or comment) first by default, or
  // highest priority first.
  $sort = drop_tickets_list_sort_param(isset($_GET['sort']) ? $_GET['sort'] : '');

  // --- Project Mode handling for All Tickets report ---
  $project_mode      = drop_tickets_project_mode_get($user->uid);
  $all_mode_active   = $project_mode && !empty($project_mode['report']) && $project_mode['report'] === 'all';

  // Handle enter/exit mode toggles.
  if (isset($_GET['enter_mode'])) {
    drop_tickets_project_mode_set($user->uid, 'all', t('All Tickets'), 'drop/tickets', array(
      'status'   => $status !== 'all' ? $status : NULL,
      'type'     => $type !== '' ? $type : NULL,
      'pid'      => $pid_param ?: NULL,
      'tag'      => $tag_filter ?: NULL,
      'search'   => $search ?: NULL,
      'assignee' => $assignee_param ?: NULL,
      'sort'     => $sort !== 'recent' ? $sort : NULL,
    ));
    $rq = array_filter(array('status' => $status !== 'all' ? $status : NULL, 'type' => $type !== '' ? $type : NULL, 'pid' => $pid_param ?: NULL, 'tag' => $tag_filter ?: NULL, 'search' => $search ?: NULL, 'assignee' => $assignee_param ?: NULL, 'sort' => $sort !== 'recent' ? $sort : NULL));
    backdrop_goto('drop/tickets', array('query' => $rq));
    return;
  }
  if (isset($_GET['exit_mode'])) {
    drop_tickets_project_mode_clear($user->uid);
    $rq = array_filter(array('status' => $status !== 'all' ? $status : NULL, 'type' => $type !== '' ? $type : NULL, 'pid' => $pid_param ?: NULL, 'tag' => $tag_filter ?: NULL, 'search' => $search ?: NULL, 'assignee' => $assignee_param ?: NULL, 'sort' => $sort !== 'recent' ? $sort : NULL));
    backdrop_goto('drop/tickets', array('query' => $rq));
    return;
  }

  // If in project mode on All Tickets and no URL params, restore frozen filters.
  if ($all_mode_active && !isset($_GET['status']) && !isset($_GET['type']) && !isset($_GET['pid']) && !isset($_GET['tag']) && !isset($_GET['search']) && !isset($_GET['assignee']) && !isset($_GET['sort'])) {
    $f              = $project_mode['filters'];
    $status         = !empty($f['status'])   ? $f['status']           : 'all';
    $type           = drop_tickets_list_type_param(!empty($f['type']) ? $f['type'] : '');
    _drop_tickets_list_legacy_status($status, $type);
    $pid_param      = !empty($f['pid'])      ? drop_tickets_project_param($f['pid']) : '';
    $tag_filter     = !empty($f['tag'])      ? (int) $f['tag']        : 0;
    $search         = !empty($f['search'])   ? (string) $f['search']  : '';
    $assignee_param  = !empty($f['assignee']) ? _drop_tickets_assignee_param($f['assignee']) : '';
    $assignee_filter = _drop_tickets_assignee_param_uid($assignee_param);
    $sort            = drop_tickets_list_sort_param(!empty($f['sort']) ? $f['sort'] : '');
  }
  // If in project mode on All Tickets and filters changed, update the saved state.
  elseif ($all_mode_active && (isset($_GET['status']) || isset($_GET['type']) || isset($_GET['pid']) || isset($_GET['tag']) || isset($_GET['search']) || isset($_GET['assignee']) || isset($_GET['sort']))) {
    drop_tickets_project_mode_set($user->uid, 'all', t('All Tickets'), 'drop/tickets', array(
      'status'   => $status !== 'all' ? $status : NULL,
      'type'     => $type !== '' ? $type : NULL,
      'pid'      => $pid_param ?: NULL,
      'tag'      => $tag_filter ?: NULL,
      'search'   => $search ?: NULL,
      'assignee' => $assignee_param ?: NULL,
      'sort'     => $sort !== 'recent' ? $sort : NULL,
    ));
    $project_mode    = drop_tickets_project_mode_get($user->uid);
    $all_mode_active = TRUE;
  }

  // The current filters, for links that change one thing and keep the rest.
  $current_query = array_filter(array(
    'status'        => $status !== 'all' ? $status : NULL,
    'type'          => $type !== '' ? $type : NULL,
    'pid'           => $pid_param ?: NULL,
    'tag'           => $tag_filter ?: NULL,
    'search'        => $search !== '' ? $search : NULL,
    'assignee'      => $assignee_param ?: NULL,
    'sort'          => $sort !== 'recent' ? $sort : NULL,
  ));
  if (!$show_children) {
    $current_query['show_children'] = 0;
  }

  // Combined filter row: status dropdown + project dropdown + search + add link.

  // Status select — "Active" (everything except Icebox and Closed) first,
  // then individual statuses grouped, then "Any status" and "Imported".
  // Discussions have their own statuses, so the list follows the type.
  if ($type === 'discussion') {
    $by_status = drop_tickets_discussion_status_options();
  }
  elseif ($type === 'any') {
    $by_status = drop_tickets_all_status_options();
  }
  else {
    $by_status = drop_tickets_status_options();
  }
  $status_opts_html = '<option value="all"' . ($status === 'all' ? ' selected' : '') . '>' . t('Active') . '</option>';
  $status_opts_html .= '<optgroup label="' . t('By status') . '">';
  foreach ($by_status as $skey => $slabel) {
    $status_opts_html .= '<option value="' . check_plain($skey) . '"' . ($status === $skey ? ' selected' : '') . '>' . check_plain($slabel) . '</option>';
  }
  $status_opts_html .= '</optgroup>';
  $status_opts_html .= '<optgroup label="' . t('Other') . '">';
  $status_opts_html .= '<option value="open_work"' . ($status === 'open_work' ? ' selected' : '') . '>' . t('Not done yet') . '</option>';
  $status_opts_html .= '<option value="overdue"' . ($status === 'overdue' ? ' selected' : '') . '>' . t('Overdue') . '</option>';
  $status_opts_html .= '<option value="finished_recent"' . ($status === 'finished_recent' ? ' selected' : '') . '>' . t('Finished in the last @days days', array('@days' => DROP_TICKETS_FINISHED_RECENT_DAYS)) . '</option>';
  $status_opts_html .= '<option value="all_tickets"' . ($status === 'all_tickets' ? ' selected' : '') . '>' . t('Any status') . '</option>';
  $status_opts_html .= '<option value="imported"' . ($status === 'imported' ? ' selected' : '') . '>' . t('Imported') . '</option>';
  $status_opts_html .= '</optgroup>';

  // Type select — "All work" (every type but discussions) first, then "All
  // types", then each type. The Discussions tab is a shortcut to one of them.
  $type_opts_html = '<option value=""' . ($type === '' ? ' selected' : '') . '>' . t('All work') . '</option>'
    . '<option value="any"' . ($type === 'any' ? ' selected' : '') . '>' . t('All types') . '</option>'
    . '<optgroup label="' . t('By type') . '">';
  foreach (drop_tickets_type_options() as $tkey => $tlabel) {
    $type_opts_html .= '<option value="' . check_plain($tkey) . '"' . ($type === $tkey ? ' selected' : '') . '>' . check_plain($tlabel) . '</option>';
  }
  $type_opts_html .= '</optgroup>';

  // Project select — All projects, My projects (teams sites), then every
  // active project.
  $all_projects = drop_suite_project_options();
  $proj_opts_html = drop_tickets_project_filter_options_html($pid_param, $all_projects);
  $show_proj_select = !empty($all_projects);

  // Tag select — lists every term in the drop_tags vocabulary so you can
  // filter on any tag (module label, cross-cutting theme, etc.).
  $tag_opts_html = '<option value="0"' . (!$tag_filter ? ' selected' : '') . '>' . t('— All tags —') . '</option>';
  $tags_vocab = taxonomy_vocabulary_load('drop_tags');
  $show_tag_select = FALSE;
  if ($tags_vocab) {
    $all_tag_terms = db_select('taxonomy_term_data', 'd')
      ->fields('d', array('tid', 'name'))
      ->condition('d.vocabulary', 'drop_tags')
      ->orderBy('d.name')
      ->execute()
      ->fetchAllKeyed();
    if (!empty($all_tag_terms)) {
      foreach ($all_tag_terms as $term_tid => $term_name) {
        $tag_opts_html .= '<option value="' . (int) $term_tid . '"'
          . ($tag_filter === (int) $term_tid ? ' selected' : '') . '>'
          . check_plain($term_name) . '</option>';
      }
      $show_tag_select = TRUE;
    }
  }

  // Active tag badge — shown inline when a tag filter is in use. Kept even
  // with the tag select above so there is an obvious one-click clear.
  $tag_badge = '';
  if ($tag_filter) {
    $term_load = entity_load('taxonomy_term', array($tag_filter));
    $term      = $term_load ? reset($term_load) : NULL;
    if ($term) {
      $clear_q = $current_query;
      unset($clear_q['tag']);
      $tag_badge = ' <a href="' . url('drop/tickets', array('query' => $clear_q)) . '" class="drop-tickets-tag-badge">'
        . check_plain($term->name) . ' ×</a>';
    }
  }

  // Active assignee badge — the one-click clear for My tickets and for a
  // name clicked in the Assignee column.
  $assignee_badge = '';
  if ($assignee_filter) {
    $clear_q = $current_query;
    unset($clear_q['assignee']);
    if ($assignee_param === 'me') {
      $badge_text = t('Assigned to me');
    }
    else {
      $badge_account = user_load($assignee_filter);
      $badge_text = t('Assigned to @name', array('@name' => $badge_account ? $badge_account->name : $assignee_filter));
    }
    $assignee_badge = ' <a href="' . url('drop/tickets', array('query' => $clear_q)) . '" class="drop-tickets-tag-badge" title="' . t('Show tickets for everyone') . '">'
      . check_plain($badge_text) . ' ×</a>';
  }

  // Assemble the single combined form.
  // Sort comes first and looks different from the filters (an icon and the
  // highlight colour), so it reads as "order", not as another filter.
  $sort_html = '<span class="drop-tickets-sort" title="' . t('Sort order') . '">'
    . icon('sort-descending', array('attributes' => array('width' => 15, 'height' => 15, 'aria-hidden' => 'true')))
    . '<select name="sort" class="drop-tickets-filter-select drop-tickets-sort-select" onchange="this.form.submit()" aria-label="' . t('Sort order') . '">';
  foreach (drop_tickets_list_sort_options() as $sort_key => $sort_label) {
    $sort_html .= '<option value="' . check_plain($sort_key) . '"' . ($sort === $sort_key ? ' selected' : '') . '>' . check_plain($sort_label) . '</option>';
  }
  $sort_html .= '</select></span>';

  $filter_form = '<form method="get" action="' . url('drop/tickets') . '" class="drop-tickets-filter-form">'
    . $sort_html
    . '<select name="status" class="drop-tickets-filter-select" onchange="this.form.submit()" aria-label="' . t('Status') . '">' . $status_opts_html . '</select>'
    . '<select name="type" class="drop-tickets-filter-select" onchange="this.form.submit()" aria-label="' . t('Type') . '">' . $type_opts_html . '</select>';
  if ($assignee_param) {
    // Keep the assignee when another filter changes.
    $filter_form .= '<input type="hidden" name="assignee" value="' . check_plain($assignee_param) . '">';
  }

  if ($show_proj_select) {
    $filter_form .= '<select name="pid" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $proj_opts_html . '</select>';
  }

  if ($show_tag_select) {
    $filter_form .= '<select name="tag" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $tag_opts_html . '</select>';
  }

  $filter_form .= '<input type="search" name="search" value="' . check_plain($search) . '" placeholder="' . t('Search tickets…') . '" class="drop-tickets-search-input">'
    . '<button type="submit" class="drop-tickets-search-btn">' . icon('magnifying-glass', array('attributes' => array('width' => 15, 'height' => 15))) . '</button>'
    . ($show_children ? '' : '<input type="hidden" name="show_children" value="0">')
    . '</form>';

  // "Show tags" toggle — rendered outside the filter form so it doesn't
  // submit alongside the GET filters. Clicking flips the persisted
  // preference while preserving the current filter query string.
  // Display menu: options that change how the list looks, not which
  // tickets are in it. Each item is a link that flips one option and keeps
  // the filters. Show tags is a saved preference (handled at the top of this
  // page); Hide subtasks is part of the URL.
  $subtasks_query = $current_query;
  if ($show_children) {
    $subtasks_query['show_children'] = 0;
  }
  else {
    unset($subtasks_query['show_children']);
  }
  $tags_query = $current_query;
  $tags_query['show_tags'] = drop_tickets_show_list_tags_get($user->uid) ? '0' : '1';
  $display_menu = _drop_tickets_display_menu_html(array(
    array(
      'title' => t('Hide subtasks'),
      'on'    => !$show_children,
      'href'  => 'drop/tickets',
      'query' => $subtasks_query,
    ),
    array(
      'title' => t('Show tags'),
      'on'    => drop_tickets_show_list_tags_get($user->uid),
      'href'  => 'drop/tickets',
      'query' => $tags_query,
    ),
  ));

  // Project Mode button for All Tickets.
  $all_mode_query = $current_query;
  unset($all_mode_query['show_children']);
  if ($all_mode_active) {
    $exit_url    = url('drop/tickets', array('query' => array('exit_mode' => 1) + $all_mode_query));
    $all_mode_btn = '<a href="' . $exit_url . '" class="drop-tickets-project-mode-btn drop-tickets-project-mode-btn--active" title="' . t('Project Mode is active. Current filters are frozen. Click to exit.') . '">'
      . icon('x-circle', array('attributes' => array('width' => 14, 'height' => 14)))
      . ' ' . t('Exit Project Mode') . '</a>';
  }
  else {
    $enter_url    = url('drop/tickets', array('query' => array('enter_mode' => 1) + $all_mode_query));
    $all_mode_btn = '<a href="' . $enter_url . '" class="drop-tickets-project-mode-btn" title="' . t('Enter Project Mode to freeze the current filters. A persistent back link will appear on each ticket, making it easy to work through this list.') . '">'
      . icon('play-circle', array('attributes' => array('width' => 14, 'height' => 14)))
      . ' ' . t('Enter Project Mode') . '</a>';
  }

  // Unverified tickets badge — only shown when inbound email is enabled and
  // there is at least one ticket awaiting review.
  $unverified_badge = '';
  if (config_get('drop_bridge.inbound', 'enabled')) {
    $unverified_count = db_query("SELECT COUNT(*) FROM {drop_ticket} WHERE is_verified = 0")->fetchField();
    if ($unverified_count > 0) {
      $unverified_badge = ' <a href="' . url('drop/tickets/unverified') . '" class="drop-tickets-unverified-badge" title="' . t('Tickets from unrecognized senders awaiting review') . '">'
        . icon('warning', array('attributes' => array('width' => 14, 'height' => 14)))
        . ' ' . t('!count unverified', array('!count' => $unverified_count))
        . '</a>';
    }
  }

  $output['filters'] = array(
    '#markup' => '<div class="drop-tickets-filter-row">' . $filter_form . $display_menu . $tag_badge . $assignee_badge . (drop_tickets_project_mode_enabled() ? $all_mode_btn : '') . $unverified_badge . _drop_tickets_triage_link_html() . '</div>',
    '#weight' => -18,
  );

  // Build query.
  $query = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t');
  if ($sort === 'priority') {
    $query->orderBy('t.priority', 'DESC')
      ->orderBy('t.created', 'ASC');
  }
  else {
    // Latest activity: the ticket's last change or its newest comment,
    // whichever is later.
    $last_comment = db_select('drop_ticket_comment', 'c');
    $last_comment->fields('c', array('tid'));
    $last_comment->addExpression('MAX(c.created)', 'last_comment');
    $last_comment->groupBy('c.tid');
    $query->leftJoin($last_comment, 'lc', 'lc.tid = t.tid');
    $query->addExpression('GREATEST(t.changed, COALESCE(lc.last_comment, 0))', 'last_activity');
    $query->orderBy('last_activity', 'DESC')
      ->orderBy('t.tid', 'DESC');
  }

  // Subtasks are left out below, after the other filters, so the hidden ones
  // can be counted.
  _drop_tickets_filter_ticket_list_query($query, $status, TRUE, $type);

  // Project, assignee, tag and search, for this list and for the count of
  // discussions it leaves out. Returns the search's full-text value, if any.
  $apply_filters = function ($q) use ($pid_param, $assignee_filter, $tag_filter, $search) {
    drop_tickets_project_param_apply($q, $pid_param);
    if ($assignee_filter) {
      $q->condition('t.assignee_uid', $assignee_filter);
    }
    if ($tag_filter) {
      $q->join('field_data_field_drop_tags', 'ftag', 'ftag.entity_id = t.tid AND ftag.entity_type = :et AND ftag.deleted = 0', array(':et' => 'drop_ticket'));
      $q->condition('ftag.field_drop_tags_tid', $tag_filter);
    }
    return $search !== '' ? drop_tickets_search_condition($q, $search) : NULL;
  };
  $ft = $apply_filters($query);
  if ($search !== '') {
    // Words in title, body or comments, or a label like TRIP-42. Best title
    // and body matches come first; ties keep the usual priority order.
    if ($ft !== NULL) {
      $query->addExpression('MATCH(t.title, t.body) AGAINST (:dt_rel IN BOOLEAN MODE)', 'search_relevance', array(':dt_rel' => $ft));
      $order = &$query->getOrderBy();
      $order = array('search_relevance' => 'DESC') + $order;
    }
  }

  // All work leaves discussions out: say how many match the other filters,
  // with a link to them, so a new discussion doesn't seem to disappear.
  if ($type === '' && in_array($status, array('all', 'all_tickets'), TRUE)) {
    $disc_query = db_select('drop_ticket', 't')
      ->addTag('drop_ticket_access');
    _drop_tickets_filter_ticket_list_query($disc_query, $status, TRUE, 'discussion');
    $apply_filters($disc_query);
    $disc_count = (int) $disc_query->countQuery()->execute()->fetchField();
    if ($disc_count) {
      $disc_list_query = array('type' => 'discussion') + $current_query;
      $output['hidden_discussions'] = array(
        '#markup' => '<p class="drop-tickets-hidden-notice">'
          . icon('chats', array('attributes' => array('width' => 14, 'height' => 14, 'aria-hidden' => 'true')))
          . ' ' . ($status === 'all'
            ? format_plural($disc_count, '1 open discussion is not shown here.', '@count open discussions are not shown here.')
            : format_plural($disc_count, '1 discussion is not shown here.', '@count discussions are not shown here.'))
          . ' ' . l(t('Show discussions'), 'drop/tickets', array('query' => $disc_list_query))
          . '</p>',
        '#weight' => -16,
      );
    }
  }

  // When subtasks are hidden, say how many this list leaves out, with a link
  // that shows them: a list that silently drops tickets is easy to trust by
  // mistake.
  if (!$show_children) {
    $hidden_query = clone $query;
    $hidden_query->condition('t.parent_tid', 0, '>');
    $hidden_count = (int) $hidden_query->countQuery()->execute()->fetchField();
    if ($hidden_count) {
      $show_query = $current_query;
      unset($show_query['show_children']);
      $output['hidden_subtasks'] = array(
        '#markup' => '<p class="drop-tickets-hidden-notice">'
          . icon('eye-slash', array('attributes' => array('width' => 14, 'height' => 14, 'aria-hidden' => 'true')))
          . ' ' . format_plural($hidden_count, '1 subtask is not shown.', '@count subtasks are not shown.')
          . ' ' . l(t('Show subtasks'), 'drop/tickets', array('query' => $show_query))
          . '</p>',
        '#weight' => -17,
      );
    }
    $query->condition(db_or()->condition('t.parent_tid', 0)->isNull('t.parent_tid'));
  }

  $tickets = $query->extend('PagerDefault')->limit(25)->execute()->fetchAll();

  if ($search !== '') {
    $empty_msg = t('No tickets matched "@search".', array('@search' => $search));
  }
  elseif ($assignee_param === 'me') {
    $empty_msg = t('No tickets with this status are assigned to you.');
  }
  elseif ($pid_param === 'mine') {
    $all_query = array('pid' => 'all') + $current_query;
    $empty_msg = t('No tickets with this status in your projects.') . ' ' . l(t('Show all projects'), 'drop/tickets', array('query' => $all_query));
  }
  else {
    $empty_msg = t('No tickets with this status.');
  }
  if (empty($tickets)) {
    $output['empty'] = array(
      '#markup' => '<p class="drop-tickets-empty">' . $empty_msg . '</p>',
    );
    return $output;
  }

  // Bulk-load comment info (count + latest comment body/date/author) for
  // all tickets on this page.
  $ticket_tids   = array_column((array) $tickets, 'tid');
  $comment_info  = _drop_tickets_bulk_comment_info($ticket_tids);

  // Load child counts for tickets on this page that are parents.
  $child_counts = array();
  if ($ticket_tids) {
    $child_count_query = db_select('drop_ticket', 'ch')
      ->addTag('drop_ticket_access')
      ->fields('ch', array('parent_tid'))
      ->condition('ch.parent_tid', $ticket_tids, 'IN');
    $child_count_query->addExpression('COUNT(*)', 'cnt');
    $child_count_query->groupBy('ch.parent_tid');
    foreach ($child_count_query->execute()->fetchAll() as $cr) {
      $child_counts[(int) $cr->parent_tid] = (int) $cr->cnt;
    }
  }
  $milestone_progress = drop_tickets_milestone_progress(_drop_tickets_milestone_tids($tickets));

  // Load projects and users in bulk.
  $pids     = array_unique(array_column((array) $tickets, 'pid'));
  $projects = entity_load('drop_project', $pids);

  $assignee_uids = array_filter(array_unique(array_column((array) $tickets, 'assignee_uid')));
  $accounts      = $assignee_uids ? user_load_multiple($assignee_uids) : array();

  $type_options     = drop_tickets_type_options();
  $status_options   = drop_tickets_all_status_options();
  $priority_labels  = drop_suite_priority_labels();

  // Load current flags for quick lookup.
  // Bulk-load the flag map: tid → list of type_tids. Old code loaded just a
  // tid array (binary on/off); now each ticket can carry multiple flag types.
  $flag_rows = db_query('SELECT tid, type_tid FROM {drop_ticket_flag} ORDER BY created ASC')->fetchAll();
  $ticket_flags_map = array();
  foreach ($flag_rows as $_fr) {
    $ticket_flags_map[(int) $_fr->tid][] = (int) $_fr->type_tid;
  }
  $flagged_tids = array_flip(array_keys($ticket_flags_map));
  $can_flag     = user_access('flag drop_tickets');
  $flag_count   = count($flagged_tids);

  // Bulk-load board tags per ticket so we can render the Boards column.
  // The "All" board tid is excluded — every ticket implicitly belongs to
  // All, so showing it as a tag would add noise with no information.
  $ticket_boards_map = array();
  $visible_tids = array_column((array) $tickets, 'tid');
  if (!empty($visible_tids)) {
    $all_board_tid_for_list = (int) drop_tickets_all_board_tid();
    $board_query = db_select('field_data_field_drop_board', 'fb')
      ->fields('fb', array('entity_id', 'field_drop_board_tid'))
      ->condition('fb.entity_type', 'drop_ticket')
      ->condition('fb.deleted', 0)
      ->condition('fb.entity_id', $visible_tids, 'IN');
    $board_query->innerJoin('taxonomy_term_data', 'd', 'd.tid = fb.field_drop_board_tid');
    $board_query->fields('d', array('name', 'weight'));
    $board_query->orderBy('d.weight')->orderBy('d.name');
    foreach ($board_query->execute() as $br) {
      if ((int) $br->field_drop_board_tid === $all_board_tid_for_list) {
        continue;
      }
      $ticket_boards_map[(int) $br->entity_id][] = $br->name;
    }
  }

  // Bulk-load parent ticket titles.
  $list_parent_tids = array_filter(array_unique(array_column((array) $tickets, 'parent_tid')));
  $list_parent_titles = array();
  if (!empty($list_parent_tids)) {
    $list_parent_titles = db_select('drop_ticket', 'p')
      ->addTag('drop_ticket_access')
      ->fields('p', array('tid', 'title'))
      ->condition('p.tid', $list_parent_tids, 'IN')
      ->execute()->fetchAllKeyed();
  }

  // Bulk-load drop_tags per ticket for the untagged indicator + optional
  // chip strip. One query regardless of how many tickets are on the page.
  $ticket_tags_map = _drop_tickets_bulk_tags_map($visible_tids);
  $show_list_tags  = drop_tickets_show_list_tags_get($user->uid);

  $report_query = array_filter(array(
    'status' => $status,
    'pid' => $pid_param,
    'tag' => $tag_filter,
    'assignee' => $assignee_param,
    'sort' => $sort !== 'recent' ? $sort : NULL,
    'page' => pager_find_page(),
  ));
  if (!$show_children) {
    $report_query['show_children'] = 0;
  }
  if ($search !== '') {
    $report_query['search'] = $search;
  }
  $ticket_link_options = drop_tickets_ticket_report_link_options(array('path' => 'drop/tickets', 'query' => $report_query));
  $rows = array();

  foreach ($tickets as $ticket) {
    $project  = isset($projects[$ticket->pid]) ? $projects[$ticket->pid] : NULL;
    $label    = drop_tickets_ticket_label($ticket, $project);
    if (!$project) {
      $proj_name = t('—');
    }
    elseif (module_exists('drop_crm') && drop_suite_project_access('view', $project)) {
      $proj_name = l($project->name, 'drop/projects/' . $project->pid);
    }
    else {
      $proj_name = check_plain($project->name);
    }
    $assignee  = drop_tickets_assignee_label($ticket, $accounts);
    $type_label   = isset($type_options[$ticket->type]) ? $type_options[$ticket->type] : $ticket->type;
    $status_label = isset($status_options[$ticket->status]) ? $status_options[$ticket->status] : $ticket->status;
    $priority_class = 'drop-priority-' . drop_suite_priority_class($ticket->priority);

    // Flags column: render the chip row (term-driven color + optional icon).
    // For users with the flag permission, the cell is wrapped in a link to
    // the ticket's edit page where the full flag picker lives. Bare display
    // (no link) for users without the permission.
    $flag_chips = isset($ticket_flags_map[$ticket->tid])
      ? drop_tickets_ticket_flags_render($ticket_flags_map[$ticket->tid], 'compact')
      : '';
    $flag_cell = $flag_chips;

    $priority_dot = '<span class="drop-tickets-priority-dot drop-priority-' . check_plain(drop_suite_priority_class($ticket->priority)) . '" title="' . check_plain(isset($priority_labels[$ticket->priority]) ? $priority_labels[$ticket->priority] : '') . '"></span>';

    $parent_indicator = '';
    if (!empty($ticket->parent_tid) && isset($list_parent_titles[$ticket->parent_tid])) {
      $parent_indicator = '<span class="drop-tickets-parent-indicator">'
        . icon('arrow-bend-up-left', array('attributes' => array('width' => 10, 'height' => 10)))
        . ' ' . l(truncate_utf8(check_plain($list_parent_titles[$ticket->parent_tid]), 50, FALSE, TRUE), 'drop/tickets/' . (int) $ticket->parent_tid)
        . '</span>';
    }

    // Board chips cell — one small pill per board tag, excluding All.
    $board_cell = '';
    if (!empty($ticket_boards_map[$ticket->tid])) {
      $board_pieces = array();
      foreach ($ticket_boards_map[$ticket->tid] as $board_name) {
        $board_pieces[] = '<span class="drop-tickets-board-tag">' . check_plain($board_name) . '</span>';
      }
      $board_cell = implode(' ', $board_pieces);
    }

    // Tag-related cell extras: untagged indicator (always on) plus optional
    // chip strip under the title (per-user toggle).
    $ticket_tag_terms  = isset($ticket_tags_map[$ticket->tid]) ? $ticket_tags_map[$ticket->tid] : array();
    $untagged_icon     = _drop_tickets_untagged_indicator(!empty($ticket_tag_terms));
    $tag_chip_strip    = _drop_tickets_tag_chip_strip($ticket_tag_terms, $show_list_tags);

    $title_cell_html = l($ticket->title, 'drop/tickets/' . $ticket->tid, $ticket_link_options)
      . _drop_tickets_child_badge($ticket, $child_counts, $milestone_progress)
      . _drop_tickets_overdue_flag($ticket)
      . $parent_indicator
      . $untagged_icon
      . $tag_chip_strip;

    $row_data = array(
      array('data' => $flag_cell, 'class' => array('drop-tickets-col-flag')),
      array('data' => drop_tickets_milestone_marker($ticket) . '<span class="drop-tickets-ticket-id">' . check_plain($label) . '</span>', 'class' => array('drop-tickets-col-id')),
      array('data' => $proj_name, 'class' => array('drop-tickets-col-project')),
      array('data' => $title_cell_html, 'class' => array('drop-tickets-col-title')),
      array('data' => $priority_dot, 'class' => array('drop-tickets-col-priority')),
      array('data' => drop_tickets_status_cell_markup($ticket, $status_label, !empty($comment_info[$ticket->tid]['last_created']) ? (int) $comment_info[$ticket->tid]['last_created'] : 0)),
      array('data' => $board_cell, 'class' => array('drop-tickets-col-boards')),
    );

    $comment_cell = _drop_tickets_comment_cell_markup($ticket->tid, $comment_info);

    // A person's name filters the list to their tickets ("me" for your own,
    // so the My tickets tab lights up). Anyone and On Hold stay plain.
    $ticket_mode = isset($ticket->assignee_mode) ? $ticket->assignee_mode : 'user';
    if ($ticket_mode === 'user' && !empty($ticket->assignee_uid) && (int) $ticket->assignee_uid !== $assignee_filter) {
      $name_q = $current_query;
      $name_q['assignee'] = ((int) $ticket->assignee_uid === (int) $user->uid) ? 'me' : (int) $ticket->assignee_uid;
      $assignee = '<a href="' . url('drop/tickets', array('query' => $name_q)) . '" class="drop-tickets-assignee-filter" title="' . t('Show only tickets assigned to this person') . '">' . $assignee . '</a>';
    }
    $row_data[] = array('data' => $assignee);
    $last_comment_ts = !empty($comment_info[$ticket->tid]['last_created']) ? (int) $comment_info[$ticket->tid]['last_created'] : 0;
    $last_activity_ts = max((int) $ticket->changed, $last_comment_ts);
    $row_data[] = array(
      'data'  => '<span title="' . check_plain(drop_tickets_ticket_dates_title($ticket, $last_comment_ts)) . '">' . format_date($last_activity_ts, 'custom', 'M j, g:ia') . '</span>',
      'class' => array('drop-tickets-col-activity'),
    );
    $row_data[] = array('data' => $comment_cell, 'class' => array('drop-tickets-col-comments'));
    $row_data[] = array('data' => l(t('Edit'), 'drop/tickets/' . $ticket->tid . '/edit', $ticket_link_options));

    $row_classes = array($priority_class);
    if ($ticket->type === 'milestone') {
      $row_classes[] = 'drop-tickets-row--milestone';
    }
    $rows[] = array(
      'data'  => $row_data,
      'class' => $row_classes,
    );
  }

  $header = array('', t('ID'), t('Project'), t('Title'), t('P'), t('Status'), t('Boards'));
  $header[] = t('Assignee');
  $header[] = t('Last activity');
  $header[] = icon('chat-circle', array('attributes' => array('width' => 14, 'height' => 14, 'title' => t('Comments'))));
  $header[] = t('Actions');

  $output['table'] = array(
    '#theme'      => 'table',
    '#header'     => $header,
    '#rows'       => $rows,
    '#attributes' => array('class' => array('drop-tickets-list')),
  );

  $output['pager'] = array(
    '#theme'  => 'pager',
    '#weight' => 10,
  );

  return $output;
}

// ---------------------------------------------------------------------------
// Member ticket page
// ---------------------------------------------------------------------------

/**
 * Page callback: tickets owned by or assigned to a specific team member.
 *
 * @param object $account
 *   The fully-loaded user account (from %user wildcard).
 */
function drop_tickets_member_page($account) {
  global $user;
  backdrop_set_title(t('@name — tickets', array('@name' => $account->name)));

  _drop_tickets_handle_show_tags_toggle('drop/tickets/member/' . $account->uid);

  $output = array(
    '#attached' => array(
      'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
    ),
  );

  $show_tags_toggle = _drop_tickets_show_tags_toggle_html($user->uid, 'drop/tickets/member/' . $account->uid);

  $output['actions'] = array(
    '#markup' => '<p>'
      . l(t('← Back to the Directory'), 'drop/directory')
      . ' &nbsp; '
      . l(t('View Kanban'), 'drop/tickets/kanban', array('query' => array('assignee' => $account->uid)))
      . ' &nbsp; '
      . $show_tags_toggle
      . '</p>',
    '#weight' => -10,
  );

  $status_options   = drop_tickets_all_status_options();
  $priority_labels  = drop_suite_priority_labels();
  $show_list_tags   = drop_tickets_show_list_tags_get($user->uid);

  // Fetch assigned tickets (active statuses only).
  $active = drop_tickets_active_statuses();

  $assigned_tickets = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t')
    ->condition('t.assignee_uid', $account->uid)
    ->condition('t.status', $active, 'IN')
    ->isNull('t.import_id')
    ->orderBy('t.priority', 'DESC')
    ->orderBy('t.created', 'ASC')
    ->execute()->fetchAll();

  $pids     = array_unique(array_column((array) $assigned_tickets, 'pid'));
  $projects = $pids ? entity_load('drop_project', $pids) : array();

  // Helper to build a ticket table.
  $build_table = function($tickets, $projects) use ($status_options, $priority_labels, $show_list_tags) {
    if (empty($tickets)) {
      return array('#markup' => '<p class="drop-tickets-empty">' . t('None.') . '</p>');
    }
    $member_tids     = array_column((array) $tickets, 'tid');
    $member_tags_map = _drop_tickets_bulk_tags_map($member_tids);
    $rows = array();
    foreach ($tickets as $ticket) {
      $project = isset($projects[$ticket->pid]) ? $projects[$ticket->pid] : NULL;
      $label   = drop_tickets_ticket_label($ticket, $project);
      $proj_name      = $project ? check_plain($project->name) : '—';
      $status_label   = isset($status_options[$ticket->status]) ? $status_options[$ticket->status] : $ticket->status;
      $priority_class = 'drop-priority-' . drop_suite_priority_class($ticket->priority);
      $priority_dot   = '<span class="drop-tickets-priority-dot ' . $priority_class . '" title="' . check_plain(isset($priority_labels[$ticket->priority]) ? $priority_labels[$ticket->priority] : '') . '"></span>';
      $member_tag_terms = isset($member_tags_map[$ticket->tid]) ? $member_tags_map[$ticket->tid] : array();
      $title_cell_html  = l($ticket->title, 'drop/tickets/' . $ticket->tid)
        . _drop_tickets_untagged_indicator(!empty($member_tag_terms))
        . _drop_tickets_tag_chip_strip($member_tag_terms, $show_list_tags);
      $rows[] = array(
        array('data' => '<span class="drop-tickets-ticket-id">' . check_plain($label) . '</span>'),
        array('data' => $proj_name),
        array('data' => $title_cell_html, 'class' => array('drop-tickets-col-title')),
        array('data' => $priority_dot),
        array('data' => '<span class="drop-tickets-status drop-tickets-status--' . check_plain($ticket->status) . '">' . check_plain($status_label) . '</span>'),
      );
    }
    return array(
      '#theme'      => 'table',
      '#header'     => array(t('ID'), t('Project'), t('Title'), t('P'), t('Status')),
      '#rows'       => $rows,
      '#attributes' => array('class' => array('drop-tickets-list')),
    );
  };

  $output['assigned_heading'] = array(
    '#markup' => '<h2>' . t('Assigned') . '</h2>',
    '#weight' => 20,
  );
  $output['assigned'] = $build_table($assigned_tickets, $projects) + array('#weight' => 21);

  return $output;
}

// ---------------------------------------------------------------------------
// Kanban board
// ---------------------------------------------------------------------------

/**
 * Page callback: Kanban board showing active tickets in 5 columns.
 */
function drop_tickets_kanban_page() {
  backdrop_set_title(t('Kanban'));

  // Ensure the Kanban board field exists, creating it if missing.
  if (!db_table_exists('field_data_field_drop_board')) {
    module_load_install('drop_tickets');
    _drop_tickets_ensure_boards_field();

    // Check again after attempting to create it.
    if (!db_table_exists('field_data_field_drop_board')) {
      watchdog('drop_tickets', 'Kanban board failed to load: field_data_field_drop_board table could not be created.', array(), WATCHDOG_ERROR);
      return '<div class="messages error">'
        . '<h2>' . t('Kanban board is not available') . '</h2>'
        . '<p>' . t('The Kanban Boards field could not be set up. Please contact your site administrator.') . '</p>'
        . '</div>';
    }
  }

  $module_path = backdrop_get_path('module', 'drop_tickets');
  $kanban_modals = (bool) config_get('drop_tickets.settings', 'kanban_modals');
  // Tickets opened from the board remember it, so a later Edit or Delete
  // returns here with the same filters.
  $kanban_link_options = drop_tickets_ticket_report_link_options(array(
    'path'  => 'drop/tickets/kanban',
    'query' => backdrop_get_query_parameters(),
  ));

  $js_settings = array(
    'kanbanStatusUrl' => url('drop/tickets/'),
    'kanbanToken'     => backdrop_get_token('drop_tickets_kanban'),
    'kanbanModals'    => $kanban_modals,
  );

  $js_files = array($module_path . '/drop_tickets.kanban.js');

  if ($kanban_modals) {
    $js_files[] = $module_path . '/drop_tickets.modal.js';

    // Assignee options for modal selects.
    $team = drop_tickets_assignee_options();
    $assignee_list = array();
    foreach ($team as $uid => $name) {
      $assignee_list[] = array('value' => (string) $uid, 'label' => $name);
    }

    // Project options.
    $all_projects_raw = drop_suite_project_options();
    $project_list = array();
    foreach ($all_projects_raw as $pid => $name) {
      $project_list[] = array('value' => (string) $pid, 'label' => $name);
    }

    $js_settings['modalAssignees']      = $assignee_list;
    $js_settings['modalProjects']       = $project_list;
    $js_settings['modalTypes']          = drop_tickets_work_type_options();
    $js_settings['modalPriorities']     = drop_suite_priority_labels();
    $js_settings['modalQuickAddUrl']    = url('drop/tickets/kanban/quick-add');
    $js_settings['tokenAssignee']       = backdrop_get_token('drop_tickets_inline_assignee');
    $js_settings['tokenPriority']       = backdrop_get_token('drop_tickets_inline_priority');
    $js_settings['tokenStatus']         = backdrop_get_token('drop_tickets_inline_status');

    // Board options for modal (only if taxonomy and field exist). The
    // "All" board is filtered out because it's the unscoped view — tagging
    // a ticket with "All" would be meaningless.
    $board_list = array();
    $modal_all_tid = (int) drop_tickets_all_board_tid();
    if (field_info_field('field_drop_board') && taxonomy_vocabulary_load('drop_boards')) {
      $modal_boards = db_select('taxonomy_term_data', 'd')
        ->fields('d', array('tid', 'name'))
        ->condition('d.vocabulary', 'drop_boards')
        ->orderBy('d.weight')
        ->orderBy('d.name')
        ->execute()->fetchAllKeyed();
      foreach ($modal_boards as $tid => $name) {
        if ((int) $tid === $modal_all_tid) {
          continue;
        }
        $board_list[] = array('value' => (string) $tid, 'label' => $name);
      }
    }
    $js_settings['modalBoards'] = $board_list;
  }

  $output = array(
    '#attached' => array(
      'css' => array($module_path . '/drop_tickets.css'),
      'js'  => array_merge($js_files, array(
        array(
          'data' => array('drop_tickets' => $js_settings),
          'type' => 'setting',
        ),
      )),
    ),
  );

  $kanban_statuses = drop_tickets_kanban_statuses();

  // --- Board filter ---
  // Precedence: explicit ?board=N in the URL, otherwise the configured
  // default board. If the default isn't set either, fall back to the All
  // board. The All board is a special term whose tid is cached in config.
  $all_board_tid = (int) drop_tickets_all_board_tid();
  $default_board_tid = (int) drop_tickets_default_board_tid();

  if (isset($_GET['board']) && is_numeric($_GET['board'])) {
    $board_filter = (int) $_GET['board'];
  }
  else {
    $board_filter = $default_board_tid ?: $all_board_tid;
  }

  // Load all boards from the drop_boards vocabulary.
  $all_boards = db_select('taxonomy_term_data', 'd')
    ->fields('d', array('tid', 'name'))
    ->condition('d.vocabulary', 'drop_boards')
    ->orderBy('d.weight')
    ->orderBy('d.name')
    ->execute()->fetchAllKeyed();

  // Is the current selection the All board? "All" means show every ticket,
  // no scoping. Anything else is a focused board and runs the field filter.
  $is_all_board = ($board_filter === $all_board_tid) && $all_board_tid > 0;

  // Board switcher pills. The All board always renders first.
  $switcher = '<div class="drop-tickets-board-switcher">'
    . '<span class="drop-tickets-board-switcher-label">' . t('Board:') . '</span>';
  if ($all_board_tid > 0 && isset($all_boards[$all_board_tid])) {
    $switcher .= '<a href="' . url('drop/tickets/kanban', array('query' => array('board' => $all_board_tid))) . '"'
      . ' class="drop-tickets-board-pill' . ($is_all_board ? ' drop-tickets-board-pill--active' : '') . '">'
      . check_plain($all_boards[$all_board_tid])
      . '</a>';
  }
  foreach ($all_boards as $tid => $name) {
    if ((int) $tid === $all_board_tid) { continue; }
    $active    = ($board_filter === (int) $tid);
    $switcher .= '<a href="' . url('drop/tickets/kanban', array('query' => array('board' => $tid))) . '"'
      . ' class="drop-tickets-board-pill' . ($active ? ' drop-tickets-board-pill--active' : '') . '">'
      . check_plain($name) . '</a>';
  }
  $switcher .= '</div>';
  $output['controls_open'] = array('#markup' => '<div class="drop-tickets-kanban-controls">', '#weight' => -25);
  $output['board_switcher'] = array('#markup' => $switcher, '#weight' => -20);

  // --- Project filter --- (a project ID, 'mine' or 'all'; see the list page)
  $pid_param = isset($_GET['pid']) ? drop_tickets_project_param($_GET['pid']) : drop_tickets_project_param_default();

  // Assignee filter.
  $assignee_filter = (!empty($_GET['assignee']) && is_numeric($_GET['assignee'])) ? (int) $_GET['assignee'] : 0;

  // Top-level only toggle.
  $toplevel_only = !empty($_GET['toplevel']) ? 1 : 0;

  $all_projects = drop_suite_project_options();

  // Load team members who have tickets assigned to them.
  $assignee_uids = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t', array('assignee_uid'))
    ->condition('t.assignee_mode', 'user')
    ->isNotNull('t.assignee_uid')
    ->distinct()
    ->execute()->fetchCol();
  $kanban_accounts = $assignee_uids ? user_load_multiple($assignee_uids) : array();
  uasort($kanban_accounts, function($a, $b) { return strcasecmp($a->name, $b->name); });

  $opts = drop_tickets_project_filter_options_html($pid_param, $all_projects);

  $assignee_opts = '<option value="0"' . (!$assignee_filter ? ' selected' : '') . '>' . t('— All people —') . '</option>';
  foreach ($kanban_accounts as $account) {
    $sel = ($assignee_filter === (int) $account->uid) ? ' selected' : '';
    $assignee_opts .= '<option value="' . (int) $account->uid . '"' . $sel . '>' . check_plain($account->name) . '</option>';
  }

  // Preserve board selection when changing filters.
  $board_hidden = $board_filter ? '<input type="hidden" name="board" value="' . (int) $board_filter . '">' : '';
  $toplevel_check = '<label class="drop-tickets-kanban-toplevel-toggle">'
    . '<input type="checkbox" name="toplevel" value="1" onchange="this.form.submit()"' . ($toplevel_only ? ' checked' : '') . '>'
    . t('Top-level only')
    . '</label>';

  // "My Kanban" quick link — pill that pre-filters to the current user.
  global $user;
  $my_query = array('assignee' => $user->uid);
  if ($board_filter) { $my_query['board'] = $board_filter; }
  $my_kanban_active = ($assignee_filter === (int) $user->uid);
  $my_kanban_link = '<a href="' . url('drop/tickets/kanban', array('query' => $my_query)) . '"'
    . ' class="drop-tickets-board-pill' . ($my_kanban_active ? ' drop-tickets-board-pill--active' : '') . '"'
    . ' title="' . t('Show only my tickets') . '">'
    . icon('user', array('attributes' => array('width' => 13, 'height' => 13)))
    . ' ' . t('My Kanban')
    . '</a>';

  $filter_form = '<form class="drop-tickets-filter-form" method="get" action="' . url('drop/tickets/kanban') . '">'
    . $board_hidden
    . '<select name="pid" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $opts . '</select>'
    . '<select name="assignee" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $assignee_opts . '</select>'
    . $toplevel_check
    . '</form>';

  $output['filter'] = array(
    '#markup' => '<div class="drop-tickets-filter-row">' . $filter_form . $my_kanban_link . '</div>',
    '#weight' => -10,
  );
  $output['controls_close'] = array('#markup' => '</div>', '#weight' => -5);

  // --- Base query ---
  $query = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t')
    ->condition('t.status', array_keys($kanban_statuses), 'IN')
    ->isNull('t.import_id')
    ->orderBy('t.priority', 'DESC')
    ->orderBy('t.created', 'ASC');

  drop_tickets_project_param_apply($query, $pid_param);
  if ($assignee_filter) {
    $query->condition('t.assignee_uid', $assignee_filter);
    $query->condition('t.assignee_mode', 'user');
  }
  if ($toplevel_only) {
    $query->condition(
      db_or()
        ->condition('t.parent_tid', 0)
        ->isNull('t.parent_tid')
    );
  }

  // --- Board scoping ---
  // The "All" board means no scoping — every ticket shows regardless of its
  // field_drop_board value. A focused board filters to tickets explicitly
  // tagged with that board.
  if (!$is_all_board) {
    $board_tids = db_select('field_data_field_drop_board', 'fb')
      ->fields('fb', array('entity_id'))
      ->condition('fb.entity_type', 'drop_ticket')
      ->condition('fb.deleted', 0)
      ->condition('fb.field_drop_board_tid', $board_filter)
      ->execute()->fetchCol();
    if (empty($board_tids)) {
      $output['empty'] = array('#markup' => '<p class="drop-tickets-empty">' . t('No tickets on this board yet.') . '</p>');
      return $output;
    }
    $query->condition('t.tid', $board_tids, 'IN');
  }
  // else: All board selected — no board condition on the query.

  $tickets = $query->execute()->fetchAll();

  // Bulk-load related data.
  $pids          = array_unique(array_filter(array_column((array) $tickets, 'pid')));
  $projects      = $pids ? entity_load('drop_project', $pids) : array();
  $assignee_uids = array_filter(array_unique(array_column((array) $tickets, 'assignee_uid')));
  $accounts      = $assignee_uids ? user_load_multiple($assignee_uids) : array();
  $flagged_tids  = array_flip(
    db_select('drop_ticket_flag', 'f')->fields('f', array('tid'))->execute()->fetchCol()
  );
  // Bulk-load full flag map (tid → list of type_tids) for chip rendering.
  $kanban_flag_rows = db_query('SELECT tid, type_tid FROM {drop_ticket_flag} ORDER BY created ASC')->fetchAll();
  $kanban_flags_map = array();
  foreach ($kanban_flag_rows as $_kfr) {
    $kanban_flags_map[(int) $_kfr->tid][] = (int) $_kfr->type_tid;
  }
  $type_options  = drop_tickets_type_options();

  // Bulk-load comment counts for cards.
  $kanban_tids = array_column((array) $tickets, 'tid');
  $kanban_milestone_progress = drop_tickets_milestone_progress(_drop_tickets_milestone_tids((array) $tickets));
  $kanban_comment_counts = array();
  if ($kanban_tids) {
    $kc_query = db_select('drop_ticket_comment', 'c')
      ->fields('c', array('tid'))
      ->condition('c.tid', $kanban_tids, 'IN')
      ->groupBy('c.tid');
    $kc_query->addExpression('COUNT(*)', 'cnt');
    foreach ($kc_query->execute()->fetchAll() as $cr) {
      $kanban_comment_counts[(int) $cr->tid] = (int) $cr->cnt;
    }
  }

  // Bulk-load parent ticket titles for cards that have a parent.
  $parent_tids = array_filter(array_unique(array_column((array) $tickets, 'parent_tid')));
  $parent_titles = array();
  if (!empty($parent_tids)) {
    $parent_rows = db_select('drop_ticket', 'p')
      ->addTag('drop_ticket_access')
      ->fields('p', array('tid', 'title'))
      ->condition('p.tid', $parent_tids, 'IN')
      ->execute()->fetchAllKeyed();
    $parent_titles = $parent_rows;
  }

  // Group by status.
  $by_status = array_fill_keys(array_keys($kanban_statuses), array());
  foreach ($tickets as $ticket) {
    if (isset($by_status[$ticket->status])) {
      $by_status[$ticket->status][] = $ticket;
    }
  }

  // Load per-column soft limits.
  // Load per-lane limits from statuses config, falling back to old settings.
  $all_statuses = _drop_tickets_load_statuses();
  $kanban_limits = array();
  foreach ($all_statuses as $skey => $sinfo) {
    if (!empty($sinfo['kanban_limit'])) {
      $kanban_limits[$skey] = (int) $sinfo['kanban_limit'];
    }
  }
  if (empty($kanban_limits)) {
    $kanban_limits = config_get('drop_tickets.settings', 'kanban_limits') ?: array();
  }

  // Render board.
  $board = '<div class="drop-tickets-kanban">';
  foreach ($kanban_statuses as $status_key => $status_label) {
    $col_tickets = $by_status[$status_key];
    $count       = count($col_tickets);
    $limit       = isset($kanban_limits[$status_key]) ? (int) $kanban_limits[$status_key] : 0;
    $over_limit  = $limit > 0 && $count > $limit;

    $board .= '<div class="drop-tickets-kanban-col drop-tickets-kanban-col--' . check_plain($status_key) . '" data-status="' . check_plain($status_key) . '">';
    $board .= '<div class="drop-tickets-kanban-col-header">';
    $board .= '<span class="drop-tickets-status drop-tickets-status--' . check_plain($status_key) . ' drop-tickets-kanban-status-label">' . check_plain($status_label) . '</span>';
    $board .= '<span class="drop-tickets-kanban-col-count' . ($over_limit ? ' drop-tickets-kanban-col-count--over' : '') . '">' . $count . ($limit ? '/' . $limit : '') . '</span>';
    if ($kanban_modals) {
      $board .= '<button type="button" class="drop-tickets-kanban-quick-add" data-status="' . check_plain($status_key) . '" title="' . t('Quick add ticket') . '">+</button>';
    }
    $board .= '</div>';
    if ($over_limit) {
      $board .= '<div class="drop-tickets-kanban-limit-warning">' . icon('warning', array('attributes' => array('width' => 13, 'height' => 13))) . ' ' . t('Limit exceeded') . '</div>';
    }
    $board .= '<div class="drop-tickets-kanban-cards">';

    if (empty($col_tickets)) {
      $board .= '<div class="drop-tickets-kanban-empty">' . t('No tickets') . '</div>';
    }
    else {
      foreach ($col_tickets as $ticket) {
        $project    = isset($projects[$ticket->pid]) ? $projects[$ticket->pid] : NULL;
        $label      = drop_tickets_ticket_label($ticket, $project);
        $type_label = isset($type_options[$ticket->type]) ? $type_options[$ticket->type] : $ticket->type;
        $priority_class = 'drop-priority-' . drop_suite_priority_class($ticket->priority);
        $is_flagged = isset($flagged_tids[$ticket->tid]);

        if ($ticket->assignee_mode === 'user' && !empty($ticket->assignee_uid) && isset($accounts[$ticket->assignee_uid])) {
          $assignee_name = check_plain($accounts[$ticket->assignee_uid]->name);
        }
        elseif ($ticket->assignee_mode === 'team') {
          $assignee_name = t('Anyone');
        }
        elseif ($ticket->assignee_mode === 'on_hold') {
          $assignee_name = t('On Hold');
        }
        else {
          $assignee_name = '—';
        }

        // Compact flag chips next to the ticket id. Empty string when the
        // ticket has no flags — no whitespace, no placeholder.
        $flag_html = '';
        if (isset($kanban_flags_map[$ticket->tid])) {
          $flag_html = ' ' . drop_tickets_ticket_flags_render($kanban_flags_map[$ticket->tid], 'compact');
        }

        $parent_html = '';
        if (!empty($ticket->parent_tid) && isset($parent_titles[$ticket->parent_tid])) {
          $parent_html = '<div class="drop-tickets-kanban-parent">'
            . icon('arrow-bend-up-left', array('attributes' => array('width' => 10, 'height' => 10)))
            . ' ' . l(truncate_utf8(check_plain($parent_titles[$ticket->parent_tid]), 40, FALSE, TRUE), 'drop/tickets/' . (int) $ticket->parent_tid)
            . '</div>';
        }

        $board .= '<div class="drop-tickets-kanban-card ' . $priority_class . ($ticket->type === 'milestone' ? ' drop-tickets-kanban-card--milestone' : '') . '" draggable="true" data-tid="' . (int) $ticket->tid . '">';
        $age_badge_html = '';
        $days_active = drop_tickets_ticket_active_days($ticket);
        if ($days_active !== NULL) {
          $severity = _drop_tickets_age_severity($days_active);
          $age_badge_html = ' <span class="drop-tickets-age-badge drop-tickets-age-badge--kanban drop-tickets-age-badge--' . $severity . '"'
            . ' title="' . check_plain(drop_tickets_ticket_dates_title($ticket)) . '">'
            . icon('clock', array('attributes' => array('width' => 10, 'height' => 10)))
            . ' ' . (int) $days_active . 'd'
            . '</span>';
        }
        $board .= '<div class="drop-tickets-kanban-card-id">' . drop_tickets_milestone_marker($ticket) . '<span class="drop-tickets-ticket-id">' . check_plain($label) . '</span>' . $flag_html . $age_badge_html . _drop_tickets_overdue_flag($ticket) . '</div>';
        if ($kanban_modals) {
          $board .= '<div class="drop-tickets-kanban-card-title"><a href="' . check_plain(url('drop/tickets/' . $ticket->tid, $kanban_link_options)) . '" class="drop-tickets-modal-open" data-tid="' . (int) $ticket->tid . '">' . check_plain($ticket->title) . '</a></div>';
        }
        else {
          $board .= '<div class="drop-tickets-kanban-card-title">' . l($ticket->title, 'drop/tickets/' . $ticket->tid, $kanban_link_options) . '</div>';
        }
        $board .= $parent_html;
        $board .= '<div class="drop-tickets-kanban-card-meta">';
        $board .= drop_tickets_type_badge($ticket->type, $type_label);
        if ($ticket->type === 'milestone') {
          $board .= drop_tickets_milestone_chip(isset($kanban_milestone_progress[$ticket->tid]) ? $kanban_milestone_progress[$ticket->tid] : NULL);
        }
        $board .= '<span class="drop-tickets-kanban-assignee">' . $assignee_name . '</span>';
        $kc = isset($kanban_comment_counts[$ticket->tid]) ? (int) $kanban_comment_counts[$ticket->tid] : 0;
        if ($kc > 0) {
          $board .= '<span class="drop-tickets-kanban-comments" title="' . format_plural($kc, '1 comment', '@count comments') . '">'
            . icon('chat-circle', array('attributes' => array('width' => 12, 'height' => 12)))
            . ' ' . $kc
            . '</span>';
        }
        $board .= '</div>';
        $board .= '</div>';
      }
    }

    $board .= '</div>'; // .drop-tickets-kanban-cards
    $board .= '</div>'; // .drop-tickets-kanban-col
  }
  $board .= '</div>'; // .drop-tickets-kanban

  $output['board'] = array('#markup' => $board, '#weight' => 0);
  return $output;
}

/**
 * AJAX callback: inline status update from the ticket view page.
 *
 * Expects POST fields: status, token.
 * Returns JSON: {ok: true, status: 'new_status'} or {ok: false, message: '...'}.
 */
function drop_tickets_inline_set_status(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }

  $status = isset($_POST['status']) ? check_plain($_POST['status']) : '';
  $token  = isset($_POST['token'])  ? $_POST['token'] : '';

  if (!backdrop_valid_token($token, 'drop_tickets_inline_status')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  $is_discussion = ($ticket->type === 'discussion');
  $valid_statuses = $is_discussion
    ? array_keys(drop_tickets_discussion_status_options())
    : array_keys(drop_tickets_status_options());
  if (!in_array($status, $valid_statuses)) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid status.'));
    exit();
  }

  if ($status === 'done' && !drop_tickets_done_access($ticket)) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'You do not have permission to mark tickets as done.'));
    exit();
  }
  if ($status === 'closed' && !drop_tickets_close_access($ticket)) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Only a project manager can close tickets.'));
    exit();
  }

  $ticket->status = $status;
  $ticket->save();

  print backdrop_json_encode(array('ok' => TRUE, 'status' => $status));
  exit();
}

/**
 * AJAX callback: inline assignee update from the ticket view page.
 *
 * Expects POST fields: assignee (encoded value), token.
 * Returns JSON: {ok: true, label: '...'} or {ok: false, message: '...'}.
 */
function drop_tickets_inline_set_assignee(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }

  $token = isset($_POST['token']) ? $_POST['token'] : '';
  if (!backdrop_valid_token($token, 'drop_tickets_inline_assignee')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  $value = isset($_POST['assignee']) ? $_POST['assignee'] : '';

  if ($value === 'team') {
    $ticket->assignee_mode = 'team';
    $ticket->assignee_uid  = NULL;
  }
  elseif ($value === 'on_hold') {
    $ticket->assignee_mode = 'on_hold';
    $ticket->assignee_uid  = NULL;
  }
  elseif (is_numeric($value) && (int) $value > 0) {
    $valid_uids = array_keys(drop_tickets_assignee_options());
    if (!in_array((int) $value, $valid_uids)) {
      print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid assignee.'));
      exit();
    }
    $ticket->assignee_mode = 'user';
    $ticket->assignee_uid  = (int) $value;
  }
  elseif ($value === '' || $value === '0') {
    $ticket->assignee_mode = 'user';
    $ticket->assignee_uid  = NULL;
  }
  else {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid assignee.'));
    exit();
  }

  $ticket->save();
  print backdrop_json_encode(array('ok' => TRUE, 'label' => strip_tags(drop_tickets_assignee_label($ticket))));
  exit();
}

/**
 * Returns the drop_tags terms currently on a ticket, as tid => name.
 *
 * @param DropTicket $ticket
 *
 * @return array
 */
function _drop_tickets_ticket_tag_terms(DropTicket $ticket) {
  $items = isset($ticket->field_drop_tags[LANGUAGE_NONE]) ? $ticket->field_drop_tags[LANGUAGE_NONE] : array();
  $tids  = array_filter(array_column($items, 'tid'));
  $terms = $tids ? taxonomy_term_load_multiple($tids) : array();
  $out   = array();
  foreach ($tids as $tid) {
    if (!empty($terms[$tid])) {
      $out[(int) $tid] = $terms[$tid]->name;
    }
  }
  return $out;
}

/**
 * Renders the inline tag editor (chips with remove buttons plus an input).
 *
 * Established tags only: the input is backed by a datalist of existing
 * drop_tags terms and the endpoint never creates terms.
 *
 * @param DropTicket $ticket
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_tags_field(DropTicket $ticket) {
  $current = _drop_tickets_ticket_tag_terms($ticket);
  $html  = '<div class="drop-tickets-tags-editor"';
  $html .= ' data-endpoint="' . url('drop/tickets/' . $ticket->tid . '/inline-tags') . '"';
  $html .= ' data-token="' . backdrop_get_token('drop_tickets_inline_tags') . '">';
  $html .= '<div class="drop-tickets-tags">' . _drop_tickets_tags_chips_html($current) . '</div>';

  $options = '';
  $vocab = taxonomy_vocabulary_load('drop_tags');
  if ($vocab) {
    $names = db_select('taxonomy_term_data', 'd')
      ->fields('d', array('name'))
      ->condition('d.vocabulary', 'drop_tags')
      ->orderBy('d.name')
      ->execute()
      ->fetchCol();
    foreach ($names as $name) {
      $options .= '<option value="' . check_plain($name) . '"></option>';
    }
  }
  $list_id = 'drop-tickets-tags-list-' . (int) $ticket->tid;
  $html .= '<input type="text" class="drop-tickets-tags-input" list="' . $list_id . '"'
    . ' placeholder="' . check_plain(t('Add tag…')) . '" autocomplete="off" />';
  $html .= '<datalist id="' . $list_id . '">' . $options . '</datalist>';
  $html .= '<div class="drop-tickets-tags-message" role="alert"></div>';
  $html .= '</div>';
  return $html;
}

/**
 * Renders tag chips, each with a remove button.
 *
 * @param array $terms
 *   Array of tid => name.
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_tags_chips_html(array $terms) {
  $chips = array();
  foreach ($terms as $tid => $name) {
    $chips[] = '<span class="drop-tickets-tag drop-tickets-tag--editable" data-tid="' . (int) $tid . '">'
      . l($name, 'drop/tickets', array('query' => array('tag' => $tid)))
      . ' <button type="button" class="drop-tickets-tag-remove" aria-label="'
      . check_plain(t('Remove tag @name', array('@name' => $name))) . '">&times;</button></span>';
  }
  return implode(' ', $chips);
}

/**
 * AJAX callback: add or remove one tag from the ticket view page.
 *
 * Expects POST fields: op (add|remove), token, and either name (add, an
 * existing drop_tags term name) or tid (remove). Never creates terms.
 * Returns JSON: {ok: true, html: '<chips>'} or {ok: false, message: '...'}.
 */
function drop_tickets_inline_update_tags(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }
  $token = isset($_POST['token']) ? $_POST['token'] : '';
  if (!backdrop_valid_token($token, 'drop_tickets_inline_tags')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  $op      = isset($_POST['op']) ? $_POST['op'] : '';
  $current = _drop_tickets_ticket_tag_terms($ticket);

  if ($op === 'add') {
    $name = isset($_POST['name']) ? trim($_POST['name']) : '';
    $tid  = $name === '' ? 0 : (int) db_select('taxonomy_term_data', 'd')
      ->fields('d', array('tid'))
      ->condition('d.vocabulary', 'drop_tags')
      ->where('LOWER(d.name) = :n', array(':n' => backdrop_strtolower($name)))
      ->execute()
      ->fetchField();
    if (!$tid) {
      print backdrop_json_encode(array('ok' => FALSE, 'message' => t('"@name" is not an existing tag. New tags are created in the admin UI.', array('@name' => $name))));
      exit();
    }
    if (isset($current[$tid])) {
      print backdrop_json_encode(array('ok' => TRUE, 'html' => _drop_tickets_tags_chips_html($current)));
      exit();
    }
    $term = taxonomy_term_load($tid);
    $current[$tid] = $term->name;
  }
  elseif ($op === 'remove') {
    $tid = isset($_POST['tid']) ? (int) $_POST['tid'] : 0;
    unset($current[$tid]);
  }
  else {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid operation.'));
    exit();
  }

  $items = array();
  foreach (array_keys($current) as $tid) {
    $items[] = array('tid' => $tid);
  }
  $ticket->field_drop_tags[LANGUAGE_NONE] = $items;
  $ticket->save();

  print backdrop_json_encode(array('ok' => TRUE, 'html' => _drop_tickets_tags_chips_html($current)));
  exit();
}

/**
 * Returns the stored document links of a ticket, as url/title pairs.
 *
 * @param DropTicket $ticket
 *   The ticket.
 *
 * @return array
 *   A list of arrays with 'url' and 'title'.
 */
function _drop_tickets_ticket_documents(DropTicket $ticket) {
  $documents = array();
  $items = field_get_items('drop_ticket', $ticket, 'field_drop_documents');
  if ($items) {
    foreach ($items as $item) {
      if (!empty($item['url'])) {
        $documents[] = array('url' => $item['url'], 'title' => isset($item['title']) ? $item['title'] : '');
      }
    }
  }
  return $documents;
}

/**
 * Returns the inside of the Documents card: the list, or a hint when empty.
 *
 * @param array $documents
 *   Url/title pairs from _drop_tickets_ticket_documents().
 * @param bool $can_update
 *   Whether the person can add and remove links.
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_documents_body_html(array $documents, $can_update) {
  $list = drop_tickets_documents_list($documents, $can_update);
  if ($list) {
    return backdrop_render($list);
  }
  return '<p class="drop-tickets-documents-empty">'
    . t('No documents yet. Link a Google Doc, Sheet, Slides or Drive folder, or any web page.')
    . '</p>';
}

/**
 * Returns the Documents card for the ticket page, or '' when there is nothing
 * to show and the person can't add anything.
 *
 * The "+ Add document" form posts to drop/tickets/N/documents (see
 * drop_tickets_inline_update_documents()); drop_tickets.js does the rest.
 *
 * @param DropTicket $ticket
 *   The ticket.
 * @param array $documents
 *   The stored url/title pairs, read before field_attach_prepare_view().
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_documents_card_html(DropTicket $ticket, array $documents) {
  if (!field_info_instance('drop_ticket', 'field_drop_documents', 'drop_ticket')) {
    return '';
  }
  $can_update = drop_tickets_ticket_access('update', $ticket);
  if (!$documents && !$can_update) {
    return '';
  }

  $html = '<div class="drop-tickets-card drop-tickets-documents-card"';
  if ($can_update) {
    $html .= ' data-endpoint="' . check_plain(url('drop/tickets/' . $ticket->tid . '/documents')) . '"'
      . ' data-token="' . check_plain(backdrop_get_token('drop_tickets_inline_documents')) . '"';
  }
  $html .= '>';

  $html .= '<div class="drop-tickets-documents-header">'
    . '<h3 class="drop-tickets-documents-title">' . t('Documents')
    . ' <span class="drop-tickets-documents-count">(' . count($documents) . ')</span></h3>';
  if ($can_update) {
    $html .= '<button type="button" class="drop-section-add drop-tickets-documents-toggle" aria-expanded="false">' . t('Add document') . '</button>';
  }
  $html .= '</div>';

  $html .= '<div class="drop-tickets-documents-body">' . _drop_tickets_documents_body_html($documents, $can_update) . '</div>';

  // "Removed ... Undo" line, filled in by drop_tickets.js after a removal.
  if ($can_update) {
    $html .= '<p class="drop-tickets-documents-undo" role="status" hidden></p>';
  }

  if ($can_update) {
    $html .= '<div class="drop-tickets-documents-add" hidden>'
      . '<div class="drop-tickets-documents-fields">'
      . '<input type="url" class="drop-tickets-documents-url form-text" maxlength="' . (int) LINK_URL_MAX_LENGTH . '" placeholder="' . check_plain(t('Paste a link, e.g. https://docs.google.com/...')) . '" aria-label="' . check_plain(t('Document link')) . '" />'
      . '<input type="text" class="drop-tickets-documents-name form-text" maxlength="128" placeholder="' . check_plain(t('Title (optional)')) . '" aria-label="' . check_plain(t('Title')) . '" />'
      . '<button type="button" class="drop-tickets-documents-save button">' . t('Add') . '</button>'
      . '<button type="button" class="drop-tickets-documents-close button-secondary">' . t('Done') . '</button>'
      . '</div>'
      . '<p class="drop-tickets-documents-help">' . t("Linking doesn't share the document: people still need access to it in Google.") . '</p>'
      . '<p class="drop-tickets-documents-message" role="status"></p>'
      . '</div>';
  }

  $html .= '</div>';
  return $html;
}

/**
 * AJAX callback: add or remove a document link from the ticket page.
 *
 * Expects POST fields: op (add|remove), token, url, and for add an optional
 * title. Returns JSON: {ok: true, html: '<list>', count: N} or
 * {ok: false, message: '...'}. Access is the same as editing the ticket.
 */
function drop_tickets_inline_update_documents(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }
  $token = isset($_POST['token']) ? $_POST['token'] : '';
  if (!backdrop_valid_token($token, 'drop_tickets_inline_documents')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }
  if (!field_info_instance('drop_ticket', 'field_drop_documents', 'drop_ticket')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Documents are not set up on this site. Run the database updates.'));
    exit();
  }

  $op        = isset($_POST['op']) ? $_POST['op'] : '';
  $url       = isset($_POST['url']) ? trim($_POST['url']) : '';
  $documents = _drop_tickets_ticket_documents($ticket);

  if ($op === 'add') {
    $title = isset($_POST['title']) ? trim($_POST['title']) : '';
    if ($url !== '' && !preg_match('#^[a-z][a-z0-9+.-]*:#i', $url)) {
      // A bare address (docs.google.com/...) gets https://.
      $url = 'https://' . $url;
    }
    if ($url === '' || !preg_match('#^https?://#i', $url) || !drop_tickets_valid_document_url($url)) {
      print backdrop_json_encode(array('ok' => FALSE, 'message' => t('Enter a web address that starts with http:// or https://.')));
      exit();
    }
    if (backdrop_strlen($title) > 128) {
      print backdrop_json_encode(array('ok' => FALSE, 'message' => t('The title can be at most 128 characters.')));
      exit();
    }
    $known = FALSE;
    foreach ($documents as $document) {
      if ($document['url'] === $url) {
        $known = TRUE;
        break;
      }
    }
    if (!$known) {
      $documents[] = array('url' => $url, 'title' => $title);
    }
  }
  elseif ($op === 'remove') {
    $documents = array_values(array_filter($documents, function ($document) use ($url) {
      return $document['url'] !== $url;
    }));
  }
  else {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid operation.'));
    exit();
  }

  $items = array();
  foreach ($documents as $document) {
    $items[] = array('url' => $document['url'], 'title' => $document['title'], 'attributes' => array());
  }
  $ticket->field_drop_documents[LANGUAGE_NONE] = $items;
  $ticket->save();

  print backdrop_json_encode(array(
    'ok'    => TRUE,
    'html'  => _drop_tickets_documents_body_html($documents, TRUE),
    'count' => count($documents),
  ));
  exit();
}

/**
 * AJAX callback: inline priority update from the ticket view page.
 *
 * Expects POST fields: priority (0-4), token.
 * Returns JSON: {ok: true, priority: N} or {ok: false, message: '...'}.
 */
function drop_tickets_inline_set_priority(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }

  $priority = isset($_POST['priority']) ? (int) $_POST['priority'] : -1;
  $token    = isset($_POST['token'])  ? $_POST['token'] : '';

  if (!backdrop_valid_token($token, 'drop_tickets_inline_priority')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  $valid = array_keys(drop_suite_priority_labels());
  if (!in_array($priority, $valid)) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid priority.'));
    exit();
  }

  $ticket->priority = $priority;
  $ticket->save();

  print backdrop_json_encode(array('ok' => TRUE, 'priority' => $priority));
  exit();
}

/**
 * AJAX callback: inline ticket type update from the ticket view page.
 *
 * Expects POST fields: type, token. A ticket cannot be turned into a
 * milestone or discussion, or one of those into another type: they have their
 * own forms, and discussions their own statuses.
 * Returns JSON: {ok: true, type: '...'} or {ok: false, message: '...'}.
 */
function drop_tickets_inline_set_type(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }

  $type  = isset($_POST['type']) ? (string) $_POST['type'] : '';
  $token = isset($_POST['token']) ? $_POST['token'] : '';

  if (!backdrop_valid_token($token, 'drop_tickets_inline_type')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  if (!array_key_exists($type, drop_tickets_type_options())) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid type.'));
    exit();
  }

  $work_types = drop_tickets_work_type_options();
  if ($type !== $ticket->type && (!isset($work_types[$type]) || !isset($work_types[$ticket->type]))) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => t('Milestones and discussions cannot be changed to or from another type.')));
    exit();
  }

  if ($type !== $ticket->type) {
    $ticket->type = $type;
    $ticket->save();
  }

  print backdrop_json_encode(array('ok' => TRUE, 'type' => $type));
  exit();
}

/**
 * AJAX callback: inline due date update from the ticket view page.
 *
 * Expects POST fields: due (YYYY-MM-DD, or empty to clear), token.
 * Returns JSON: {ok: true, due: 'YYYY-MM-DD' or ''} or
 * {ok: false, message: '...'}.
 */
function drop_tickets_inline_set_due(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }

  $due   = isset($_POST['due']) ? trim((string) $_POST['due']) : '';
  $token = isset($_POST['token']) ? $_POST['token'] : '';

  if (!backdrop_valid_token($token, 'drop_tickets_inline_due')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  if ($due !== '') {
    $valid = preg_match('/^(\d{4})-(\d{2})-(\d{2})$/', $due, $parts)
      && checkdate((int) $parts[2], (int) $parts[3], (int) $parts[1]);
    if (!$valid) {
      print backdrop_json_encode(array('ok' => FALSE, 'message' => t('Due date must be in YYYY-MM-DD format.')));
      exit();
    }
  }

  // Same conversion as the edit form: midnight at the start of the day.
  $ticket->due_date = $due !== '' ? strtotime($due . ' 00:00:00') : NULL;
  $ticket->save();

  print backdrop_json_encode(array('ok' => TRUE, 'due' => $due));
  exit();
}

/**
 * Returns the inline type select for editors, or the type badge for viewers.
 *
 * Milestones and discussions keep the badge, and tickets cannot become one
 * (see drop_tickets_inline_set_type()).
 *
 * @param DropTicket $ticket
 *   The ticket.
 * @param string $type_label
 *   The label of the ticket's current type.
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_type_field(DropTicket $ticket, $type_label) {
  $options = drop_tickets_work_type_options();
  if (!isset($options[$ticket->type]) || !drop_tickets_ticket_access('update', $ticket)) {
    return drop_tickets_type_badge($ticket->type, $type_label);
  }

  $select = '<select class="drop-tickets-type-inline-select drop-tickets-type--' . check_plain($ticket->type) . '"'
    . ' data-endpoint="' . url('drop/tickets/' . $ticket->tid . '/inline-type') . '"'
    . ' data-token="' . backdrop_get_token('drop_tickets_inline_type') . '"'
    . ' data-current="' . check_plain($ticket->type) . '"'
    . ' aria-label="' . check_plain(t('Type')) . '">';
  foreach ($options as $key => $label) {
    $select .= '<option value="' . check_plain($key) . '"' . ($key === $ticket->type ? ' selected' : '') . '>' . check_plain($label) . '</option>';
  }
  $select .= '</select>';

  return $select;
}

/**
 * Returns the inline due date input for editors, or the date text for viewers.
 *
 * @param DropTicket $ticket
 *   The ticket.
 * @param string $due_label
 *   The formatted due date, or a dash when there is none.
 *
 * @return string
 *   HTML.
 */
function _drop_tickets_due_field(DropTicket $ticket, $due_label) {
  if (!drop_tickets_ticket_access('update', $ticket)) {
    return check_plain($due_label);
  }

  $value = $ticket->due_date ? format_date($ticket->due_date, 'custom', 'Y-m-d') : '';
  return '<input type="date" class="drop-tickets-due-input" value="' . check_plain($value) . '"'
    . ' data-endpoint="' . url('drop/tickets/' . $ticket->tid . '/inline-due') . '"'
    . ' data-token="' . backdrop_get_token('drop_tickets_inline_due') . '"'
    . ' data-current="' . check_plain($value) . '"'
    . ' aria-label="' . check_plain(t('Due date')) . '" />';
}

/**
 * AJAX callback: update a ticket's status from the Kanban drag-and-drop.
 *
 * Expects POST fields: status, token.
 * Returns JSON: {ok: true} or {ok: false, message: '...'}.
 */
function drop_tickets_kanban_set_status(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  $status = isset($_POST['status']) ? check_plain($_POST['status']) : '';
  $token  = isset($_POST['token'])  ? $_POST['token'] : '';

  if (!backdrop_valid_token($token, 'drop_tickets_kanban')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  // Discussions are not shown on the kanban board.
  if ($ticket->type === 'discussion') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Discussions cannot be moved on the kanban board.'));
    exit();
  }

  $valid_statuses = array_keys(drop_tickets_kanban_statuses());
  if (!in_array($status, $valid_statuses)) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid status.'));
    exit();
  }

  // Done requires done permission; closed requires close permission.
  if ($status === 'done' && !drop_tickets_done_access($ticket)) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'You do not have permission to mark tickets as done.'));
    exit();
  }
  if ($status === 'closed' && !drop_tickets_close_access($ticket)) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Only a project manager can close tickets.'));
    exit();
  }

  $ticket->status = $status;
  $ticket->save();

  print backdrop_json_encode(array('ok' => TRUE));
  exit();
}

/**
 * AJAX callback: return ticket details for the Kanban modal.
 *
 * Returns JSON with body HTML, assignee, priority, comment count, and
 * whether the current user has edit access.
 */
function drop_tickets_modal_data(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  $loaded  = !empty($ticket->pid) ? entity_load('drop_project', array($ticket->pid)) : array();
  $project = $loaded ? reset($loaded) : NULL;
  $label   = drop_tickets_ticket_label($ticket, $project);

  // Render body through the text format.
  $body_html = '';
  if (!empty($ticket->body)) {
    $body_html = check_markup($ticket->body, $ticket->body_format);
  }

  // Comment count + latest-comment info (for the modal footer popover).
  $comment_info  = _drop_tickets_bulk_comment_info(array((int) $ticket->tid));
  $comment_count = isset($comment_info[$ticket->tid]) ? (int) $comment_info[$ticket->tid]['count'] : 0;

  $last_comment_when   = '';
  $last_comment_abs    = '';
  $last_comment_body   = '';
  $last_comment_author = '';
  if ($comment_count > 0) {
    $row = $comment_info[$ticket->tid];
    $when = (int) $row['last_created'];
    $last_comment_when   = format_interval(REQUEST_TIME - $when, 1) . ' ' . t('ago');
    $last_comment_abs    = format_date($when, 'short');
    $body_html = check_markup($row['last_body'], $row['last_format']);
    $body_text = trim(preg_replace('/\s+/', ' ', strip_tags($body_html)));
    $last_comment_body   = truncate_utf8($body_text, 400, TRUE, TRUE);
    $last_comment_author = $row['last_author'];
  }

  // Assignee info.
  $assignee_value = '';
  if ($ticket->assignee_mode === 'team') {
    $assignee_value = 'team';
  }
  elseif ($ticket->assignee_mode === 'on_hold') {
    $assignee_value = 'on_hold';
  }
  elseif (!empty($ticket->assignee_uid)) {
    $assignee_value = (string) $ticket->assignee_uid;
  }

  $can_edit = drop_tickets_ticket_access('update', $ticket);

  // Status options available for this ticket — discussion vs regular, with
  // done/closed filtered out when the user lacks the capability.
  $is_discussion = ($ticket->type === 'discussion');
  if ($is_discussion) {
    $status_options = drop_tickets_discussion_status_options();
  }
  else {
    $status_options = drop_tickets_status_options();
    if (!drop_tickets_done_access($ticket)) {
      unset($status_options['done']);
    }
    if (!drop_tickets_close_access($ticket)) {
      unset($status_options['closed']);
    }
  }
  // Always include the ticket's current status so the select can show it
  // even if the user can't transition out of it.
  $all_statuses = drop_tickets_all_status_options();
  if (!isset($status_options[$ticket->status]) && isset($all_statuses[$ticket->status])) {
    $status_options[$ticket->status] = $all_statuses[$ticket->status];
  }

  // Current board assignments.
  $board_tids = db_select('field_data_field_drop_board', 'fb')
    ->fields('fb', array('field_drop_board_tid'))
    ->condition('fb.entity_type', 'drop_ticket')
    ->condition('fb.entity_id', $ticket->tid)
    ->condition('fb.deleted', 0)
    ->execute()->fetchCol();
  $boards = array_map('strval', $board_tids);

  $data = array(
    'ok'            => TRUE,
    'tid'           => (int) $ticket->tid,
    'label'         => $label,
    'title'         => $ticket->title,
    'body_html'     => $body_html,
    'body_raw'      => $ticket->body,
    'body_format'   => $ticket->body_format,
    'assignee'      => $assignee_value,
    'priority'      => (int) $ticket->priority,
    'status'        => $ticket->status,
    'status_options' => $status_options,
    'boards'        => $boards,
    'comment_count'       => $comment_count,
    'last_comment_when'   => $last_comment_when,
    'last_comment_abs'    => $last_comment_abs,
    'last_comment_body'   => $last_comment_body,
    'last_comment_author' => $last_comment_author,
    'can_edit'            => $can_edit,
    'view_url'            => url('drop/tickets/' . $ticket->tid),
  );

  print backdrop_json_encode($data);
  exit();
}

/**
 * AJAX callback: save ticket body from the Kanban modal.
 *
 * Expects POST fields: body, token.
 * Returns JSON: {ok: true} or {ok: false, message: '...'}.
 */
function drop_tickets_inline_set_body(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }

  $token = isset($_POST['token']) ? $_POST['token'] : '';
  if (!backdrop_valid_token($token, 'drop_tickets_kanban')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  $body = isset($_POST['body']) ? $_POST['body'] : '';
  $ticket->body = $body;
  $ticket->save();

  // Return re-rendered HTML so the modal can update the preview.
  $body_html = !empty($body) ? check_markup($body, $ticket->body_format) : '';

  print backdrop_json_encode(array('ok' => TRUE, 'body_html' => $body_html));
  exit();
}

/**
 * AJAX callback: save ticket board assignments from the Kanban modal.
 *
 * Expects POST fields: boards (comma-separated TIDs or empty), token.
 * Returns JSON: {ok: true, boards: [...]} or {ok: false, message: '...'}.
 */
function drop_tickets_inline_set_boards(DropTicket $ticket) {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }

  $token = isset($_POST['token']) ? $_POST['token'] : '';
  if (!backdrop_valid_token($token, 'drop_tickets_kanban')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  // Validate that the field and vocabulary exist.
  if (!field_info_field('field_drop_board') || !taxonomy_vocabulary_load('drop_boards')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Board field not available.'));
    exit();
  }

  $raw = isset($_POST['boards']) ? trim($_POST['boards']) : '';
  $tids = array();
  if ($raw !== '') {
    $tids = array_filter(array_map('intval', explode(',', $raw)));
  }

  // Validate TIDs belong to the drop_boards vocabulary.
  if (!empty($tids)) {
    $valid_tids = db_select('taxonomy_term_data', 'd')
      ->fields('d', array('tid'))
      ->condition('d.vocabulary', 'drop_boards')
      ->condition('d.tid', $tids, 'IN')
      ->execute()->fetchCol();
    $tids = array_values(array_intersect($tids, $valid_tids));
  }

  // Build the field value array.
  $field_values = array();
  foreach ($tids as $tid) {
    $field_values[] = array('tid' => $tid);
  }
  $ticket->field_drop_board = array(LANGUAGE_NONE => $field_values);
  $ticket->save();

  print backdrop_json_encode(array('ok' => TRUE, 'boards' => array_map('strval', $tids)));
  exit();
}

/**
 * AJAX callback: express ticket creation from the Kanban board.
 *
 * Expects POST fields: title, status, token, and optionally pid, type,
 * assignee, priority.
 * Returns JSON with the new ticket's data for inserting a card.
 */
function drop_tickets_kanban_quick_add() {
  backdrop_add_http_header('Content-Type', 'application/json');

  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'POST required.'));
    exit();
  }

  $token = isset($_POST['token']) ? $_POST['token'] : '';
  if (!backdrop_valid_token($token, 'drop_tickets_kanban')) {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Invalid token.'));
    exit();
  }

  $title = isset($_POST['title']) ? trim($_POST['title']) : '';
  if ($title === '') {
    print backdrop_json_encode(array('ok' => FALSE, 'message' => 'Title is required.'));
    exit();
  }

  $status = isset($_POST['status']) ? check_plain($_POST['status']) : 'open';
  $pid    = isset($_POST['pid']) ? (int) $_POST['pid'] : 0;
  $type   = isset($_POST['type']) ? check_plain($_POST['type']) : 'task';
  $priority = isset($_POST['priority']) ? (int) $_POST['priority'] : 1;

  // Validate type.
  $valid_types = array_keys(drop_tickets_work_type_options());
  if (!in_array($type, $valid_types)) {
    $type = 'task';
  }

  // Validate priority.
  if ($priority < 0 || $priority > 4) {
    $priority = 1;
  }

  // Body (optional description).
  $body = isset($_POST['body']) ? trim($_POST['body']) : '';

  // Create the ticket entity.
  global $user;
  $values = array(
    'title'    => check_plain($title),
    'body'     => $body,
    'status'   => $status,
    'type'     => $type,
    'priority' => $priority,
    'uid'      => $user->uid,
  );

  if ($pid > 0) {
    $values['pid'] = $pid;
  }

  // Assignee.
  $assignee = isset($_POST['assignee']) ? $_POST['assignee'] : '';
  if ($assignee === 'team') {
    $values['assignee_mode'] = 'team';
  }
  elseif ($assignee === 'on_hold') {
    $values['assignee_mode'] = 'on_hold';
  }
  elseif (is_numeric($assignee) && (int) $assignee > 0) {
    $values['assignee_mode'] = 'user';
    $values['assignee_uid']  = (int) $assignee;
  }

  $ticket = entity_create('drop_ticket', $values);

  // Board assignments (optional).
  $boards_raw = isset($_POST['boards']) ? trim($_POST['boards']) : '';
  if ($boards_raw !== '' && field_info_field('field_drop_board') && taxonomy_vocabulary_load('drop_boards')) {
    $board_tids = array_filter(array_map('intval', explode(',', $boards_raw)));
    if (!empty($board_tids)) {
      $valid_tids = db_select('taxonomy_term_data', 'd')
        ->fields('d', array('tid'))
        ->condition('d.vocabulary', 'drop_boards')
        ->condition('d.tid', $board_tids, 'IN')
        ->execute()->fetchCol();
      $field_values = array();
      foreach ($valid_tids as $tid) {
        $field_values[] = array('tid' => $tid);
      }
      $ticket->field_drop_board = array(LANGUAGE_NONE => $field_values);
    }
  }

  $ticket->save();

  // Build response data for the JS to create a card.
  $loaded  = !empty($ticket->pid) ? entity_load('drop_project', array($ticket->pid)) : array();
  $project = $loaded ? reset($loaded) : NULL;
  $label   = drop_tickets_ticket_label($ticket, $project);
  $type_options = drop_tickets_type_options();

  $assignee_name = '—';
  if (!empty($ticket->assignee_uid) && $ticket->assignee_mode === 'user') {
    $account = user_load($ticket->assignee_uid);
    if ($account) {
      $assignee_name = $account->name;
    }
  }
  elseif ($ticket->assignee_mode === 'team') {
    $assignee_name = t('Anyone');
  }
  elseif ($ticket->assignee_mode === 'on_hold') {
    $assignee_name = t('On Hold');
  }

  print backdrop_json_encode(array(
    'ok'            => TRUE,
    'tid'           => (int) $ticket->tid,
    'label'         => $label,
    'title'         => $ticket->title,
    'type'          => $ticket->type,
    'type_label'    => isset($type_options[$ticket->type]) ? $type_options[$ticket->type] : $ticket->type,
    'priority'      => (int) $ticket->priority,
    'assignee_name' => $assignee_name,
    'status'        => $ticket->status,
    'view_url'      => url('drop/tickets/' . $ticket->tid),
  ));
  exit();
}

// ---------------------------------------------------------------------------
// Ticket view
// ---------------------------------------------------------------------------

/**
 * Page callback: view a single ticket with comments.
 */
function drop_tickets_ticket_view(DropTicket $ticket) {
  $loaded  = !empty($ticket->pid) ? entity_load('drop_project', array($ticket->pid)) : array();
  $project = $loaded ? reset($loaded) : NULL;
  $label   = drop_tickets_ticket_label($ticket, $project);

  $title_icon = '';
  if ($ticket->type === 'milestone' && function_exists('icon')) {
    $title_icon = '<span class="drop-tickets-title-icon drop-tickets-title-icon--milestone" title="' . t('Milestone') . '">'
      . icon('flag-checkered-fill', array('attributes' => array('width' => 32, 'height' => 32)))
      . '</span> ';
    $title_icon = '<span class="drop-tickets-title-eyebrow">' . t('Milestone') . '</span>' . $title_icon;
  }
  backdrop_set_title($title_icon . $label . ': ' . check_plain($ticket->title), PASS_THROUGH);

  backdrop_set_breadcrumb(array(
    l(t('Home'), '<front>'),
    l(t('Drop Suite'), 'drop'),
    l(t('Tickets'), 'drop/tickets'),
  ));

  // Mark any unread notifications for this ticket as read.
  global $user;
  if ($user->uid) {
    drop_tickets_mark_read_for_ticket($ticket->tid, $user->uid);
  }

  // Capture the user's previous last_read timestamp before updating it.
  // Any comment with created > $last_read is considered unread.
  $last_read = 0;
  if ($user->uid) {
    $last_read = db_select('drop_tickets_comment_read', 'r')
      ->fields('r', array('last_read'))
      ->condition('r.uid', $user->uid)
      ->condition('r.tid', $ticket->tid)
      ->execute()
      ->fetchField();
    $last_read = $last_read ? (int) $last_read : 0;

    db_merge('drop_tickets_comment_read')
      ->key(array('uid' => $user->uid, 'tid' => $ticket->tid))
      ->fields(array('last_read' => REQUEST_TIME))
      ->execute();
  }

  $status_options  = drop_tickets_all_status_options();
  $type_options    = drop_tickets_type_options();
  $priority_labels = drop_suite_priority_labels();

  // Owner field hidden from UI.

  $due       = $ticket->due_date ? format_date($ticket->due_date, 'custom', 'M j, Y') : '—';
  $proj_name = $project ? l($project->name, 'drop/projects/' . $project->pid) : '—';
  $type_label   = isset($type_options[$ticket->type]) ? $type_options[$ticket->type] : $ticket->type;
  $status_label = isset($status_options[$ticket->status]) ? $status_options[$ticket->status] : $ticket->status;
  $priority_label = isset($priority_labels[$ticket->priority]) ? $priority_labels[$ticket->priority] : '—';

  // Build tag chips manually to avoid core taxonomy formatter bugs.
  $lang      = LANGUAGE_NONE;
  $tag_items = isset($ticket->field_drop_tags[$lang]) ? $ticket->field_drop_tags[$lang] : array();
  $tag_html  = '';
  if ($tag_items) {
    $tids  = array_filter(array_column($tag_items, 'tid'));
    $terms = $tids ? taxonomy_term_load_multiple($tids) : array();
    $chips = array();
    foreach ($tids as $tid) {
      if (!empty($terms[$tid])) {
        $chips[] = l(check_plain($terms[$tid]->name), 'drop/tickets', array(
          'query' => array('tag' => $tid),
          'attributes' => array('class' => array('drop-tickets-tag')),
          'html' => TRUE,
        ));
      }
    }
    if ($chips) {
      $tag_html = '<div class="drop-tickets-tags">' . implode(' ', $chips) . '</div>';
    }
  }

  // Build sidebar meta items.
  $sidebar  = '<div class="drop-tickets-view-sidebar">';

  // Actions at the top of the sidebar.
  $can_edit = drop_tickets_ticket_access('update', $ticket);
  $can_delete = drop_tickets_ticket_access('delete', $ticket);
  if ($can_edit || $can_delete) {
    $action_options = drop_tickets_ticket_report_link_options(drop_tickets_ticket_report_return());
    $sidebar .= '<div class="drop-tickets-sidebar-actions">';
    if ($can_edit) {
      // Saving returns to this ticket page (with its list), not to the list.
      $sidebar .= l(t('Edit ticket'), 'drop/tickets/' . $ticket->tid . '/edit', drop_suite_return_link_options($action_options) + array('attributes' => array('class' => array('drop-tickets-sidebar-edit'))));
      if (!empty($ticket->import_id)) {
        $sidebar .= l(t('Activate'), 'drop/tickets/' . $ticket->tid . '/activate', array('attributes' => array('class' => array('drop-tickets-sidebar-activate'))));
      }
      if (drop_tickets_ticket_merge_access($ticket)) {
        $sidebar .= l(t('Merge into another ticket'), 'drop/tickets/' . $ticket->tid . '/merge', array('attributes' => array('class' => array('drop-tickets-sidebar-merge'))));
      }
    }

    if ($can_delete) {
      $sidebar .= l(t('Delete'), 'drop/tickets/' . $ticket->tid . '/delete', $action_options + array('attributes' => array('class' => array('drop-tickets-sidebar-delete'))));
    }
    $sidebar .= '</div>';
  }

  // Flag picker — visible to anyone with the flag drop_tickets permission.
  // Each available flag type renders as a toggleable chip; clicking a chip
  // toggles that single (ticket, flag type) pair via the route handler.
  if (user_access('flag drop_tickets')) {
    $current_type_tids = drop_tickets_ticket_flags_load($ticket->tid);
    $current_set = array_flip($current_type_tids);
    $available_types = drop_tickets_flag_types_load();

    $sidebar .= '<div class="drop-tickets-sidebar-flags">';
    $sidebar .= '<div class="drop-tickets-sidebar-flags-label">' . t('Flags') . '</div>';
    if (empty($available_types)) {
      $sidebar .= '<div class="drop-tickets-sidebar-flags-empty">'
        . t('No flag types defined. <a href="!url">Add some</a>.', array(
            '!url' => url('admin/structure/taxonomy/ticket_flag_types'),
          ))
        . '</div>';
    }
    else {
      $sidebar .= '<div class="drop-tickets-sidebar-flags-list">';
      foreach ($available_types as $type) {
        $is_set = isset($current_set[$type->tid]);
        $chip_html = _drop_tickets_render_flag_chip($type, 'normal');
        $url_path = 'drop/tickets/' . $ticket->tid . '/flag/' . $type->tid;
        $sidebar .= l($chip_html, $url_path, array(
          'html'       => TRUE,
          'query'      => backdrop_get_destination(),
          'attributes' => array(
            'class' => array(
              'drop-tickets-flag-toggle',
              $is_set ? 'drop-tickets-flag-toggle--on' : 'drop-tickets-flag-toggle--off',
            ),
            'title' => $is_set
              ? t('Click to remove flag: @name', array('@name' => $type->name))
              : t('Click to add flag: @name', array('@name' => $type->name)),
          ),
        ));
      }
      $sidebar .= '</div>';
    }
    $sidebar .= '</div>';
  }

  // Build status field: inline select for editors, static badge for viewers.
  $is_discussion = ($ticket->type === 'discussion');
  if (drop_tickets_ticket_access('update', $ticket)) {
    if ($is_discussion) {
      $status_options_all = drop_tickets_discussion_status_options();
    }
    else {
      $status_options_all = drop_tickets_status_options();
      if (!drop_tickets_done_access($ticket)) {
        unset($status_options_all['done']);
      }
      if (!drop_tickets_close_access($ticket)) {
        unset($status_options_all['closed']);
      }
    }
    $status_select = '<select class="drop-tickets-status-select drop-tickets-status--' . check_plain($ticket->status) . '"'
      . ' data-tid="' . (int) $ticket->tid . '"'
      . ' data-token="' . backdrop_get_token('drop_tickets_inline_status') . '"'
      . ' data-endpoint="' . url('drop/tickets/' . $ticket->tid . '/inline-status') . '">';
    foreach ($status_options_all as $key => $label) {
      $status_select .= '<option value="' . check_plain($key) . '"' . ($key === $ticket->status ? ' selected' : '') . '>' . check_plain($label) . '</option>';
    }
    $status_select .= '</select>';
    $status_field = $status_select;
  }
  else {
    $status_field = '<span class="drop-tickets-status drop-tickets-status--' . check_plain($ticket->status) . '">' . check_plain($status_label) . '</span>';
  }

  // Age badge: days open since the ticket last entered a counting status.
  $days_active = drop_tickets_ticket_active_days($ticket);
  if ($days_active !== NULL) {
    $severity = _drop_tickets_age_severity($days_active);
    $status_field .= ' <span class="drop-tickets-age-badge drop-tickets-age-badge--' . $severity . '"'
      . ' title="' . check_plain(drop_tickets_ticket_dates_title($ticket)) . '">'
      . icon('clock', array('attributes' => array('width' => 12, 'height' => 12)))
      . ' ' . format_plural($days_active, '1 day open', '@count days open')
      . '</span>';
  }

  // Parent ticket link.
  $parent_item = '';
  if (!empty($ticket->parent_tid)) {
    $parent_load = entity_load('drop_ticket', array($ticket->parent_tid));
    $parent      = $parent_load ? reset($parent_load) : NULL;
    // A parent hidden from this person (another team's ticket) is not shown.
    if ($parent && drop_tickets_ticket_hidden($parent)) {
      $parent = NULL;
    }
    if ($parent) {
      $parent_proj_load = !empty($parent->pid) ? entity_load('drop_project', array($parent->pid)) : array();
      $parent_proj      = $parent_proj_load ? reset($parent_proj_load) : NULL;
      $parent_label = drop_tickets_ticket_label($parent, $parent_proj);
      $parent_item  = l($parent_label . ': ' . $parent->title, 'drop/tickets/' . $parent->tid);
    }
  }

  // The same words as on the milestone and discussion forms.
  $assignee_label = t('Assignee');
  $due_label = t('Due');
  if ($is_discussion) {
    $assignee_label = t('Facilitator');
    $due_label = t('Decision by');
  }
  elseif ($ticket->type === 'milestone') {
    $assignee_label = t('Owner');
    $due_label = t('Target date');
  }
  $meta_items = array(
    t('Project')    => $proj_name,
    t('Status')     => $status_field,
    $assignee_label => _drop_tickets_assignee_field($ticket),
    t('Type')       => _drop_tickets_type_field($ticket, $type_label),
    $due_label      => _drop_tickets_due_field($ticket, $due),
    t('Priority')   => _drop_tickets_priority_field($ticket),
  );
  if (drop_tickets_ticket_access('update', $ticket)) {
    $meta_items[t('Tags')] = _drop_tickets_tags_field($ticket);
  }
  elseif ($tag_html) {
    $meta_items[t('Tags')] = $tag_html;
  }
  if (module_exists('drop_strategic') && !empty($ticket->goal_id)) {
    $goal = drop_goal_strategic_load($ticket->goal_id);
    if ($goal && drop_strategic_goal_access('view', $goal)) {
      $type_label_goal = $goal->type === 'team' ? t('Organisation') : t('Personal');
      $meta_items[t('Goal')] = l('[' . $type_label_goal . '] ' . $goal->title, 'drop/strategic/' . $goal->gid);
    }
  }
  if (!empty($ticket->external_link)) {
    $host = parse_url($ticket->external_link, PHP_URL_HOST);
    if ($host) {
      $host = preg_replace('/^www\./', '', $host);
      $link_text = t('View on @host', array('@host' => $host));
    }
    else {
      $link_text = t('View link');
    }
    $meta_items[t('External link')] = l($link_text, $ticket->external_link, array(
      'attributes' => array('target' => '_blank', 'rel' => 'noopener'),
    ));
  }

  foreach ($meta_items as $meta_label => $meta_value) {
    $sidebar .= '<div class="drop-tickets-sidebar-item">';
    $sidebar .= '<div class="drop-tickets-sidebar-label">' . check_plain($meta_label) . '</div>';
    $sidebar .= '<div class="drop-tickets-sidebar-value">' . $meta_value . '</div>';
    $sidebar .= '</div>';
  }

  // Child tickets — loaded here, rendered in main content below description.
  $children = db_select('drop_ticket', 'c')
    ->addTag('drop_ticket_access')
    ->fields('c', array('tid', 'title', 'status', 'pid', 'ticket_number'))
    ->condition('c.parent_tid', $ticket->tid)
    ->orderBy('c.priority', 'DESC')
    ->orderBy('c.tid', 'ASC')
    ->execute()->fetchAll();


  // Watchers section.
  global $user;
  $watcher_uids    = array_map('intval', drop_tickets_watchers_get($ticket->tid));
  $is_watching     = in_array((int) $user->uid, $watcher_uids);
  $watch_label     = $is_watching ? t('Watching') : t('Watch');
  $watch_icon      = icon('eye' . ($is_watching ? '-slash' : ''), array('attributes' => array('width' => 13, 'height' => 13)));
  $watch_toggle    = l($watch_icon . ' ' . $watch_label, 'drop/tickets/' . $ticket->tid . '/watch', array(
    'html'       => TRUE,
    'query'      => backdrop_get_destination(),
    'attributes' => array('class' => array($is_watching ? 'drop-tickets-watch-btn is-watching' : 'drop-tickets-watch-btn')),
  ));

  // Compact watcher names list.
  $watcher_names = '';
  if (!empty($watcher_uids)) {
    $watcher_accounts = user_load_multiple($watcher_uids);
    // Flag watchers who can't see the ticket: they get no notifications.
    $hidden_uids = drop_tickets_hidden_uids($ticket->tid, $watcher_uids);
    $blind_hint = t("Can't see this ticket, so not notified");
    $names = array();
    foreach ($watcher_accounts as $wa) {
      $name = check_plain(user_format_name($wa));
      if (in_array((int) $wa->uid, $hidden_uids, TRUE)) {
        $name = '<span class="drop-tickets-watcher-blind" title="' . check_plain($blind_hint) . '">' . $name
          . icon('warning', array('attributes' => array('width' => 12, 'height' => 12, 'aria-hidden' => 'true')))
          . '<span class="element-invisible"> (' . check_plain($blind_hint) . ')</span></span>';
      }
      $names[] = $name;
    }
    $watcher_names = '<span class="drop-tickets-watcher-names">' . implode(', ', $names) . '</span>';
  }

  $sidebar .= '<div class="drop-tickets-sidebar-watchers">';
  $sidebar .= '<div class="drop-tickets-sidebar-section-label">' . t('Watchers') . '</div>';
  $sidebar .= '<div class="drop-tickets-watchers-compact">';
  $sidebar .= $watch_toggle;
  if ($watcher_names) {
    $sidebar .= $watcher_names;
  }

  // PMs get an accordion to manage the full watcher list.
  if (user_access('administer drop_tickets')) {
    module_load_include('inc', 'drop_tickets', 'drop_tickets.admin');
    $watchers_form = backdrop_get_form('drop_tickets_watchers_form', $ticket);
    $watchers_html = backdrop_render($watchers_form);
    $watcher_count = count($watcher_uids);
    $summary_label = t('Manage') . ($watcher_count ? ' (' . $watcher_count . ')' : '');
    $sidebar .= '<details class="drop-tickets-watchers-manage">'
      . '<summary>' . check_plain($summary_label) . '</summary>'
      . $watchers_html
      . '</details>';
  }

  $sidebar .= '</div>';
  $sidebar .= '</div>';

  $sidebar .= '</div>';

  // Pre-load all reactions for this ticket (ticket-level + all comments).
  $reactions_enabled  = config_get('drop_tickets.settings', 'reactions_enabled');
  $all_reactions      = array();
  $reaction_accounts  = array();
  if ($reactions_enabled) {
    $reaction_rows = db_select('drop_ticket_reaction', 'r')
      ->fields('r', array('uid', 'tcid', 'emoji'))
      ->condition('r.tid', $ticket->tid)
      ->execute()->fetchAll();
    $empty_set = array_fill_keys(array_keys(drop_tickets_reaction_emojis()), array());
    $all_reactions[0] = $empty_set;
    $reaction_uids = array();
    foreach ($reaction_rows as $rr) {
      $k = (int) $rr->tcid;
      if (!isset($all_reactions[$k])) {
        $all_reactions[$k] = $empty_set;
      }
      if (isset($all_reactions[$k][$rr->emoji])) {
        $all_reactions[$k][$rr->emoji][] = (int) $rr->uid;
        $reaction_uids[] = (int) $rr->uid;
      }
    }
    // Bulk-load reactor accounts for tooltips.
    $reaction_uids = array_unique($reaction_uids);
    if ($reaction_uids) {
      $reaction_accounts = user_load_multiple($reaction_uids);
    }
  }

  // Build main content.
  $events = drop_tickets_events_load($ticket->tid);
  $main = '<div class="drop-tickets-view-main">';
  if (!empty($ticket->merged_into_tid)) {
    $destination = drop_ticket_load($ticket->merged_into_tid);
    $main .= '<p class="drop-tickets-card">' . ($destination
      ? t('Merged into !ticket.', array('!ticket' => l(drop_tickets_ticket_label($destination) . ': ' . $destination->title, 'drop/tickets/' . $destination->tid)))
      : t('The destination of this merged ticket has been deleted.')) . '</p>';
  }
  if (!$is_discussion) {
    $reopen_count = 0;
    foreach ($events as $event) {
      if (isset($event->event_type) && $event->event_type === 'reopened') {
        $reopen_count++;
      }
    }
    $main .= '<p class="drop-tickets-ticket-history">' . t('First opened @date · reopened @count×', array(
      '@date' => format_date($ticket->created, 'custom', 'M j, Y'),
      '@count' => $reopen_count,
    )) . '</p>';
  }

  // Milestone progress, above the description: it's what people open a
  // milestone to see.
  if ($ticket->type === 'milestone') {
    $main .= _drop_tickets_milestone_panel($ticket);
  }

  // Body.
  if (!empty($ticket->body)) {
    $main .= '<div class="drop-tickets-card drop-tickets-body drop-tickets-body--collapsible drop-reactions-host">';
    $main .= '<div class="drop-tickets-section-heading drop-tickets-body-label">' . t('Description') . '</div>';
    $main .= '<div class="drop-tickets-body-inner">' . check_markup($ticket->body, $ticket->body_format) . '<div class="drop-tickets-body-fade"></div></div>';
    $main .= '<button class="drop-tickets-body-toggle" aria-expanded="false">' . t('Expand') . '</button>';
    if ($reactions_enabled) {
      $main .= drop_tickets_render_reactions($ticket->tid, 0, $all_reactions[0], $reaction_accounts);
    }
    $main .= '</div>';
  }

  // Field API fields (rendered separately and appended below).
  // field_attach_prepare_view() must be called first so taxonomy formatters
  // have $item['taxonomy_term'] populated before field_attach_view() runs.
  // field_drop_tags is removed — tags are in the sidebar.
  // field_ticket_files is removed — rendered inline below the body.
  // Read the stored document links first: the Link module's prepare_view
  // rewrites titles and addresses in place, and removing a link must match
  // the address as it is stored.
  $stored_documents = _drop_tickets_ticket_documents($ticket);
  field_attach_prepare_view('drop_ticket', array($ticket->tid => $ticket), 'full');
  $field_output = field_attach_view('drop_ticket', $ticket, 'full');
  unset($field_output['field_drop_tags']);

  // Documents (links to Google Docs and other pages) get their own card,
  // right after the body and before file attachments. People who can edit
  // the ticket always see it, so they can add the first link from here.
  unset($field_output['field_drop_documents']);
  $main .= _drop_tickets_documents_card_html($ticket, $stored_documents);

  // Render file attachments inline, right after the body card.
  if (!empty($field_output['field_ticket_files'])) {
    $attachments_html = backdrop_render($field_output['field_ticket_files']);
    unset($field_output['field_ticket_files']);

    // Append a small "Download" link for image attachments (admins only).
    // Links to the resize/download page where original download is also available.
    $resize_links = '';
    if (user_access('administer drop_tickets')) {
      $file_items = field_get_items('drop_ticket', $ticket, 'field_ticket_files');
      if ($file_items) {
        $back_param = array('query' => array('back' => current_path()));
        foreach ($file_items as $item) {
          $f = file_load($item['fid']);
          if ($f && strpos($f->filemime, 'image/') === 0) {
            $resize_links .= '<div class="drop-tickets-attachment-resize">'
              . l(t('Crop'), 'admin/files/' . $f->fid . '/crop', $back_param)
              . ' &middot; '
              . l(t('Resize'), 'admin/files/' . $f->fid . '/resize', $back_param)
              . ' — ' . check_plain($f->filename)
              . '</div>';
          }
        }
      }
    }

    $main .= '<div class="drop-tickets-card drop-tickets-attachments">'
      . $attachments_html
      . $resize_links
      . '</div>';
  }
  $has_fields = element_children($field_output);

  // Linked tickets — one card for the parent, child and related tickets.
  // Parent/child lives in parent_tid; related lives in drop_ticket_relationship.
  $done_statuses = drop_tickets_finished_statuses();
  $total_count   = count($children);
  $related       = drop_tickets_get_related($ticket->tid);
  $related_tickets = array();
  if ($related) {
    $related_tickets = entity_load('drop_ticket', array_map(function($r) { return $r->related_tid; }, $related));
  }
  $can_create = drop_tickets_ticket_access('create');
  $can_update = drop_tickets_ticket_access('update', $ticket);

  // Load every project the rows need in one go.
  $link_pids = array();
  foreach ($children as $child) {
    $link_pids[] = $child->pid;
  }
  foreach ($related_tickets as $rt) {
    $link_pids[] = $rt->pid;
  }
  if (!empty($parent) && $parent_item) {
    $link_pids[] = $parent->pid;
  }
  $link_pids     = array_unique(array_filter($link_pids));
  $link_projects = $link_pids ? entity_load('drop_project', $link_pids) : array();

  $rows = '';
  if (!empty($parent) && $parent_item) {
    $rows .= _drop_tickets_linked_ticket_row($parent, $link_projects, t('Parent'), $status_options, $done_statuses);
  }
  foreach ($children as $child) {
    $rows .= _drop_tickets_linked_ticket_row($child, $link_projects, t('Child'), $status_options, $done_statuses);
  }
  $related_count = 0;
  foreach ($related as $rel) {
    if (!isset($related_tickets[$rel->related_tid])) { continue; }
    $related_count++;
    $remove = l(t('Remove'), 'drop/tickets/' . $ticket->tid . '/unrelate/' . $rel->trid, drop_tickets_ticket_report_link_options(drop_tickets_ticket_report_return()));
    $rows .= _drop_tickets_linked_ticket_row($related_tickets[$rel->related_tid], $link_projects, $rel->rel_label, $status_options, $done_statuses, $remove);
  }

  // The shared related-list section (see the style guide, "Related lists on
  // entity pages"). The Add buttons sit in its header, so they show even when
  // the section is collapsed. A milestone is always open: adding its child
  // tickets is the point of the page.
  $linked_count = ($parent_item ? 1 : 0) + $total_count + $related_count;
  $add_links = array();
  if ($can_create) {
    $add_links[] = _drop_tickets_add_child_link($ticket);
  }
  if ($can_update) {
    $relate_options = drop_tickets_ticket_report_link_options(drop_tickets_ticket_report_return());
    $relate_options['attributes']['class'][] = 'drop-section-add';
    $add_links[] = l(t('Add related ticket'), 'drop/tickets/' . $ticket->tid . '/relate', $relate_options);
  }
  $add_html = $add_links ? '<span class="drop-section-add-group">' . implode(' ', $add_links) . '</span>' : '';
  $open = $rows || $ticket->type === 'milestone';

  $main .= '<div class="drop-tickets-card drop-tickets-linked">';
  $main .= drop_suite_section_prefix(t('Linked tickets'), $add_html, $open, $linked_count);

  if ($total_count > 0) {
    $done_count   = count(array_filter($children, function($c) use ($done_statuses) {
      return in_array($c->status, $done_statuses);
    }));
    $progress_pct = round($done_count / $total_count * 100);
    $main .= '<div class="drop-tickets-children-bar" title="' . check_plain(t('@done of @total child tickets done', array('@done' => $done_count, '@total' => $total_count))) . '"><div class="drop-tickets-children-bar-fill" style="width:' . $progress_pct . '%"></div></div>';
  }

  if ($rows) {
    $main .= '<table class="drop-tickets-related-list drop-tickets-linked-list">';
    $main .= '<thead><tr><th>' . t('Ticket') . '</th><th>' . t('Title') . '</th><th>' . t('Relationship') . '</th><th>' . t('Status') . '</th><th>' . t('Actions') . '</th></tr></thead>';
    $main .= '<tbody>' . $rows . '</tbody></table>';
  }
  else {
    $main .= '<p class="drop-tickets-empty">' . t('No linked tickets yet. A child ticket is part of the work on this one; a related ticket is linked to it in another way, such as blocking or duplicating it.') . '</p>';
  }
  $main .= drop_suite_section_suffix();
  $main .= '</div>';

  // Comments + activity events — unified timeline.
  $comment_order = config_get('drop_tickets.settings', 'comment_order') ?: 'asc';
  $comments = db_select('drop_ticket_comment', 'c')
    ->fields('c')
    ->condition('c.tid', $ticket->tid)
    ->execute()
    ->fetchAll();

  // Merge and sort by timestamp.
  $timeline = array();
  foreach ($comments as $c) {
    $timeline[] = array('type' => 'comment', 'created' => (int) $c->created, 'data' => $c);
  }
  foreach ($events as $e) {
    $timeline[] = array('type' => 'event', 'created' => (int) $e->created, 'data' => $e);
  }
  usort($timeline, function($a, $b) use ($comment_order) {
    return $comment_order === 'desc' ? $b['created'] - $a['created'] : $a['created'] - $b['created'];
  });

  // Load all actor accounts in one query.
  $all_uids = array_unique(array_filter(array_map(function($item) {
    return (int) $item['data']->uid;
  }, $timeline)));
  $all_accounts = $all_uids ? user_load_multiple($all_uids) : array();

  $comment_count = count($comments);
  $has_events    = !empty($events);

  // Pre-render the comment form so it can be embedded inline with the timeline.
  // Position: after the last comment for asc order, before the first for desc.
  $comment_form_html = '';
  if (empty($ticket->merged_into_tid) && user_access('access drop_tickets')) {
    module_load_include('inc', 'drop_tickets', 'drop_tickets.admin');
    $comment_form_renderable = backdrop_get_form('drop_tickets_comment_form', $ticket, NULL);
    $comment_form_html = '<div class="drop-tickets-reply-form">' . backdrop_render($comment_form_renderable) . '</div>';
  }

  $main .= '<div class="drop-tickets-timeline-header">';
  $main .= '<h3 class="drop-tickets-section-heading">' . t('Comments (@count)', array('@count' => $comment_count)) . '</h3>';
  if ($has_events) {
    $main .= '<button type="button" class="drop-tickets-toggle-events" data-label-show="' . t('Show activity') . '" data-label-hide="' . t('Hide activity') . '">' . t('Hide activity') . '</button>';
  }
  $main .= '</div>';

  // Newest-first: reply form appears above the first (most recent) comment.
  if ($comment_order === 'desc' && $comment_form_html) {
    $main .= $comment_form_html;
  }

  $divider_labels = array('closed' => t('Closed'), 'reopened' => t('Reopened'));
  foreach ($timeline as $item) {
    $account = isset($all_accounts[$item['data']->uid]) ? $all_accounts[$item['data']->uid] : NULL;
    $author  = $account ? check_plain($account->name) : t('Unknown');
    $author_link = $account && function_exists('drop_suite_profile_name_link') ? drop_suite_profile_name_link($account) : $author;
    $date    = format_date($item['created'], 'custom', 'M j, Y g:i A');

    if ($item['type'] === 'event') {
      $event_type = isset($item['data']->event_type) ? $item['data']->event_type : '';
      if (isset($divider_labels[$event_type])) {
        $main .= '<div class="drop-tickets-event drop-tickets-event--divider drop-tickets-event--' . $event_type . '">';
        $main .= '<div class="drop-tickets-event-rule"><strong>' . $divider_labels[$event_type] . '</strong></div>';
      }
      else {
        $main .= '<div class="drop-tickets-event">';
        $main .= '<span class="drop-tickets-event-dot"></span>';
      }
      $main .= '<span class="drop-tickets-event-text">';
      if ($item['data']->uid == 0) {
        // uid=0 means anonymous/system — the message contains full context (e.g. sender email).
        $main .= check_plain($item['data']->message);
      }
      else {
        $main .= '<strong>' . $author_link . '</strong> ' . check_plain($item['data']->message);
      }
      $main .= '</span>';
      $main .= '<span class="drop-tickets-event-date">' . $date . '</span>';
      $main .= '</div>';
    }
    else {
      $comment = $item['data'];
      $is_unread = $last_read > 0 && $item['created'] > $last_read;
      $source = isset($comment->source) ? $comment->source : 'comment';
      $comment_classes = 'drop-tickets-comment drop-reactions-host';
      if ($is_unread) {
        $comment_classes .= ' drop-tickets-comment--unread';
      }
      if ($source === 'email_out') {
        $comment_classes .= ' drop-tickets-comment--email-out';
      }
      elseif ($source === 'email_in') {
        $comment_classes .= ' drop-tickets-comment--email-in';
      }
      $avatar_letter = backdrop_strtoupper(backdrop_substr($author, 0, 1));
      $avatar_color  = (int) $comment->uid % 6;
      $main .= '<div class="' . $comment_classes . '">';
      $main .= '<div class="drop-tickets-comment-avatar drop-tickets-comment-avatar--' . $avatar_color . '">' . $avatar_letter . '</div>';
      $main .= '<div class="drop-tickets-comment-content">';
      $new_badge = $is_unread ? '<span class="drop-tickets-comment-new">' . t('New') . '</span>' : '';
      $email_badge = '';
      if ($source === 'email_out') {
        $email_badge = '<span class="drop-tickets-comment-email-badge drop-tickets-comment-email-badge--out">' . t('Email sent') . '</span>';
      }
      elseif ($source === 'email_in') {
        $email_badge = '<span class="drop-tickets-comment-email-badge drop-tickets-comment-email-badge--in">' . t('Email received') . '</span>';
      }
      $main .= '<div class="drop-tickets-comment-meta">'
        . '<strong class="drop-tickets-comment-author">' . $author_link . '</strong>'
        . '<span class="drop-tickets-comment-date">' . $date . '</span>'
        . $new_badge
        . $email_badge;
      if (drop_tickets_comment_access('update', (object) $comment)) {
        $main .= '<span class="drop-tickets-comment-actions">'
          . l(t('Edit'), 'drop/tickets/' . $ticket->tid . '/comment/' . $comment->tcid . '/edit', drop_tickets_ticket_report_link_options(drop_tickets_ticket_report_return()))
          . ' · '
          . l(t('Delete'), 'drop/tickets/' . $ticket->tid . '/comment/' . $comment->tcid . '/delete', drop_tickets_ticket_report_link_options(drop_tickets_ticket_report_return()))
          . '</span>';
      }
      $main .= '</div>';
      $main .= '<div class="drop-tickets-comment-body">' . check_markup($comment->body, $comment->body_format) . '</div>';
      if ($reactions_enabled) {
        $tcid_key = (int) $comment->tcid;
        $comment_reactions = isset($all_reactions[$tcid_key]) ? $all_reactions[$tcid_key] : array_fill_keys(array_keys(drop_tickets_reaction_emojis()), array());
        $main .= drop_tickets_render_reactions($ticket->tid, $tcid_key, $comment_reactions, $reaction_accounts);
      }
      $main .= '</div>'; // close drop-tickets-comment-content
      $main .= '</div>'; // close drop-tickets-comment
    }
  }

  // Oldest-first: reply form appears below the last (most recent) comment.
  if ($comment_order !== 'desc' && $comment_form_html) {
    $main .= $comment_form_html;
  }

  $main .= '</div>'; // close drop-tickets-view-main

  // Assemble output.
  $reactions_assets = drop_suite_reactions_attached();
  $output = array(
    '#attached' => array(
      'css' => array_merge(
        array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
        $reactions_assets['css']
      ),
      'js' => array_merge(
        array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.js'),
        $reactions_assets['js']
      ),
    ),
  );

  // Project Mode: show "Back to [Report]" bar when the user is in project mode.
  $project_mode = drop_tickets_project_mode_get($user->uid);
  if ($project_mode) {
    $back_path    = !empty($project_mode['path'])   ? $project_mode['path']   : 'drop/tickets';
    $back_label   = !empty($project_mode['label'])  ? $project_mode['label']  : t('Tickets');
    $back_filters = !empty($project_mode['filters']) ? array_filter($project_mode['filters']) : array();
    $back_url  = url($back_path, $back_filters ? array('query' => $back_filters) : array());
    $exit_url  = url($back_path, array('query' => array('exit_mode' => 1) + $back_filters));
    $output['project_mode_bar'] = array(
      '#markup' => '<div class="drop-tickets-project-mode-bar">'
        . '<a href="' . $back_url . '" class="drop-tickets-project-mode-back-link">'
        . icon('arrow-left', array('attributes' => array('width' => 14, 'height' => 14)))
        . ' ' . t('Back to @label', array('@label' => $back_label))
        . '</a>'
        . '<span class="drop-tickets-project-mode-label" title="' . t('Filters are frozen. Use the back link to return to your report, or Exit to leave Project Mode.') . '">' . t('Project Mode') . '</span>'
        . '<a href="' . $exit_url . '" class="drop-tickets-project-mode-exit">' . t('Exit') . '</a>'
        . '</div>',
      '#weight' => -10,
    );
  }

  // A line under the title that says what this ticket belongs to. A milestone
  // parent gets the flag and the indigo look; any other parent the bend arrow.
  if ($parent_item) {
    $parent_is_milestone = ($parent->type === 'milestone');
    $output['parent_line'] = array(
      '#markup' => '<p class="drop-tickets-parent-line' . ($parent_is_milestone ? ' drop-tickets-parent-line--milestone' : '') . '">'
        . icon($parent_is_milestone ? 'flag-checkered-fill' : 'arrow-bend-up-left', array('attributes' => array('width' => 14, 'height' => 14)))
        . ' ' . t('Part of') . ' ' . $parent_item
        . '</p>',
      '#weight' => -5,
    );
  }

  $output['layout'] = array(
    '#markup' => '<div class="drop-tickets-view-layout">' . $main . $sidebar . '</div>',
    '#weight' => 0,
    '#prefix' => '<div class="drop-tickets-view-page drop-tickets-view-page--' . check_plain($ticket->type) . '">',
    '#suffix' => '</div>',
  );

  // Field API fields render after the layout (they have their own markup).
  if ($has_fields) {
    $output['fields'] = $field_output;
    $output['fields']['#weight'] = 5;
  }

  // Allow other modules to append sections or actions (e.g. drop_email).
  backdrop_alter('drop_tickets_ticket_view', $output, $ticket);

  return $output;
}

// ---------------------------------------------------------------------------
// Emoji reactions
// ---------------------------------------------------------------------------

/**
 * Page callback: accept a pasted image upload from the comment textarea.
 *
 * Expects a multipart POST with a 'file' field and a CSRF token.
 * Returns JSON: { url: '...' } or { error: '...' }.
 */
function drop_tickets_comment_image_upload() {
  backdrop_add_http_header('Content-Type', 'application/json');

  if (!backdrop_valid_token(isset($_POST['token']) ? $_POST['token'] : '', 'drop_tickets_image_upload')) {
    print backdrop_json_encode(array('error' => 'Invalid token'));
    backdrop_exit();
  }

  if (empty($_FILES['file']['tmp_name']) || $_FILES['file']['error'] !== UPLOAD_ERR_OK) {
    $err = isset($_FILES['file']['error']) ? $_FILES['file']['error'] : 'missing';
    print backdrop_json_encode(array('error' => 'No file received', 'code' => $err));
    backdrop_exit();
  }

  // Validate MIME type — only allow images.
  $mime = isset($_FILES['file']['type']) ? $_FILES['file']['type'] : '';
  if (strpos($mime, 'image/') !== 0) {
    // Fallback: check with getimagesize if MIME is blank/wrong.
    if (!@getimagesize($_FILES['file']['tmp_name'])) {
      print backdrop_json_encode(array('error' => 'Not a valid image'));
      return;
    }
  }

  $destination = 'public://inline-images/';
  file_prepare_directory($destination, FILE_CREATE_DIRECTORY);

  // Build a managed file directly without using file_save_upload() which
  // requires a form context.
  $original_name = isset($_FILES['file']['name']) ? basename($_FILES['file']['name']) : 'image.png';
  $uri = file_destination($destination . $original_name, FILE_EXISTS_RENAME);

  if (!move_uploaded_file($_FILES['file']['tmp_name'], backdrop_realpath($uri))) {
    print backdrop_json_encode(array('error' => 'Move failed'));
    backdrop_exit();
  }

  // Register the file in file_managed so hook_file_presave fires (timestamp rename).
  global $user;
  $file = new File();
  $file->uid      = $user->uid;
  $file->filename = basename($uri);
  $file->uri      = $uri;
  $file->filemime = file_get_mimetype($uri);
  $file->filesize = filesize(backdrop_realpath($uri));
  $file->status   = 0; // Temporary — file usage tracking on comment save makes it permanent.
  $file->timestamp = REQUEST_TIME;
  file_save($file);

  print backdrop_json_encode(array('url' => file_create_url($file->uri)));
  backdrop_exit();
}

// ---------------------------------------------------------------------------

/**
 * Renders the reaction button bar for a ticket or comment.
 *
 * Delegates to drop_suite_render_reactions() so the chip UI is shared across
 * Drop Suite modules.
 *
 * @param int $tid
 * @param int $tcid  0 = ticket-level.
 * @param array $reactions  Pre-loaded reactions array from drop_tickets_reactions_get().
 * @return string HTML
 */
function drop_tickets_render_reactions($tid, $tcid, array $reactions, array $accounts = array()) {
  $entity_type = $tcid > 0 ? 'comment' : 'ticket';
  $entity_id   = $tcid > 0 ? $tcid : $tid;
  return drop_suite_render_reactions($reactions, $accounts, array(
    'react_url' => url('drop/tickets/react/' . $entity_type . '/' . (int) $entity_id),
    'data'      => array('tid' => (int) $tid, 'tcid' => (int) $tcid),
  ));
}

/**
 * Page callback: toggle an emoji reaction (AJAX).
 *
 * Route: drop/tickets/react/%/% (entity_type, entity_id)
 * POST: emoji
 */
function drop_tickets_react_ajax($entity_type, $entity_id) {
  if ($_SERVER['REQUEST_METHOD'] !== 'POST') {
    backdrop_json_output(array('error' => 'method not allowed'));
    return;
  }

  if (!config_get('drop_tickets.settings', 'reactions_enabled')) {
    backdrop_json_output(array('error' => 'disabled'));
    return;
  }

  global $user;
  $entity_id = (int) $entity_id;
  $emoji     = isset($_POST['emoji']) ? trim($_POST['emoji']) : '';

  if (!array_key_exists($emoji, drop_tickets_reaction_emojis())) {
    backdrop_json_output(array('error' => 'invalid emoji'));
    return;
  }

  if ($entity_type === 'ticket') {
    $tid  = $entity_id;
    $tcid = 0;
  }
  elseif ($entity_type === 'comment') {
    $comment = db_select('drop_ticket_comment', 'c')
      ->fields('c', array('tid', 'tcid', 'uid'))
      ->condition('c.tcid', $entity_id)
      ->execute()->fetchObject();
    if (!$comment) {
      backdrop_json_output(array('error' => 'not found'));
      return;
    }
    $tid  = (int) $comment->tid;
    $tcid = (int) $comment->tcid;
  }
  else {
    backdrop_json_output(array('error' => 'unknown type'));
    return;
  }

  // Check whether this reaction already exists.
  $exists = db_select('drop_ticket_reaction', 'r')
    ->condition('r.uid', $user->uid)
    ->condition('r.tid', $tid)
    ->condition('r.tcid', $tcid)
    ->condition('r.emoji', $emoji)
    ->countQuery()->execute()->fetchField();

  if ($exists) {
    // Toggle off.
    db_delete('drop_ticket_reaction')
      ->condition('uid', $user->uid)
      ->condition('tid', $tid)
      ->condition('tcid', $tcid)
      ->condition('emoji', $emoji)
      ->execute();
  }
  else {
    // Toggle on.
    db_insert('drop_ticket_reaction')
      ->fields(array(
        'tid'     => $tid,
        'tcid'    => $tcid,
        'uid'     => $user->uid,
        'emoji'   => $emoji,
        'created' => REQUEST_TIME,
      ))
      ->execute();

    // Notify the author (throttled: max one 'reacted' notification per
    // reactor per ticket per 5 minutes, regardless of how many reactions).
    $notify_uid = NULL;
    if ($entity_type === 'ticket') {
      $items  = entity_load('drop_ticket', array($tid));
      $t      = $items ? reset($items) : NULL;
      if ($t && $t->uid != $user->uid) {
        $notify_uid = (int) $t->uid;
      }
    }
    else {
      if ($comment->uid && $comment->uid != $user->uid) {
        $notify_uid = (int) $comment->uid;
      }
    }
    if ($notify_uid) {
      $recent = db_select('drop_notification', 'n')
        ->condition('n.uid', $notify_uid)
        ->condition('n.actor_uid', $user->uid)
        ->condition('n.tid', $tid)
        ->condition('n.type', 'reacted')
        ->condition('n.created', REQUEST_TIME - 300, '>=')
        ->countQuery()->execute()->fetchField();
      if (!$recent) {
        drop_tickets_notify_create($notify_uid, $tid, $tcid, 'reacted', $user->uid);
      }
    }
  }

  // Return fresh reaction counts and reactor names for tooltip updates.
  $reactions = drop_tickets_reactions_get($tid, $tcid);
  backdrop_json_output(array(
    'reactions' => drop_suite_format_reactions_response($reactions, $user->uid),
  ));
}

// ---------------------------------------------------------------------------
// Mark done
// ---------------------------------------------------------------------------

/**
 * Page callback: mark a ticket as done (for Drop Bridge).
 */
function drop_tickets_ticket_mark_done(DropTicket $ticket) {
  if (!empty($ticket->merged_into_tid)) {
    backdrop_goto('drop/tickets/' . $ticket->tid);
  }
  $ticket->status = ($ticket->type === 'discussion') ? 'disc_concluded' : 'done';
  $ticket->save();
  backdrop_set_message(t('Ticket !link marked as done.', array('!link' => l(drop_tickets_ticket_label($ticket), 'drop/tickets/' . $ticket->tid))));
  backdrop_goto('drop');
}

/**
 * Page callback: manually close a ticket.
 */
function drop_tickets_ticket_close(DropTicket $ticket) {
  if (!empty($ticket->merged_into_tid)) {
    backdrop_goto('drop/tickets/' . $ticket->tid);
  }
  $ticket->status = ($ticket->type === 'discussion') ? 'disc_concluded' : 'closed';
  $ticket->save();
  backdrop_set_message(t('Ticket !link has been closed.', array('!link' => l(drop_tickets_ticket_label($ticket), 'drop/tickets/' . $ticket->tid))));
  backdrop_goto('drop/tickets/' . $ticket->tid);
}

// ---------------------------------------------------------------------------
// Notifications page
// ---------------------------------------------------------------------------

/**
 * Page callback: list of notifications for the current user.
 */
function drop_tickets_notifications_page() {
  global $user;

  backdrop_set_title(t('Notifications'));

  $output = array(
    '#attached' => array(
      'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
    ),
  );

  $notifications = db_select('drop_notification', 'n')
    ->fields('n')
    ->condition('n.uid', $user->uid)
    ->orderBy('n.created', 'DESC')
    ->extend('PagerDefault')
    ->limit(50)
    ->execute()
    ->fetchAll();

  if (empty($notifications)) {
    $output['empty'] = array(
      '#markup' => '<p class="drop-tickets-empty">' . t('No notifications yet.') . '</p>',
    );
    return $output;
  }

  // Show "Mark all as read" link when there are unread notifications.
  $unread_count = drop_tickets_unread_count($user->uid);
  if ($unread_count > 0) {
    $token = backdrop_get_token('mark-all-read');
    $output['mark_read'] = array(
      '#markup' => l(
        t('Mark all as read'),
        'drop/notifications/mark-all-read',
        array('query' => array('token' => $token))
      ),
      '#prefix' => '<p class="drop-tickets-mark-all-read">',
      '#suffix' => '</p>',
    );
  }

  // Bulk-load tickets and actors.
  $tids = array_unique(array_column((array) $notifications, 'tid'));
  $tickets = entity_load('drop_ticket', $tids);
  // Notifications about a ticket that is now hidden from this person are
  // skipped, like those about deleted tickets.
  foreach ($tickets as $notified_tid => $notified_ticket) {
    if (drop_tickets_ticket_hidden($notified_ticket)) {
      unset($tickets[$notified_tid]);
    }
  }

  $pids = array_filter(array_unique(array_map(function($t) { return $t->pid; }, $tickets)));
  $projects = $pids ? entity_load('drop_project', $pids) : array();

  $actor_uids = array_unique(array_column((array) $notifications, 'actor_uid'));
  $actors = $actor_uids ? user_load_multiple($actor_uids) : array();

  $status_options = drop_tickets_all_status_options();
  $rows = array();
  $unread_nids = array();

  foreach ($notifications as $n) {
    if (!isset($tickets[$n->tid])) {
      continue;
    }
    $ticket  = $tickets[$n->tid];
    $project = isset($projects[$ticket->pid]) ? $projects[$ticket->pid] : NULL;
    $label   = drop_tickets_ticket_label($ticket, $project);
    $actor   = isset($actors[$n->actor_uid]) ? check_plain($actors[$n->actor_uid]->name) : t('Someone');
    $date    = format_date($n->created, 'custom', 'M j, Y g:i A');

    $type_messages = array(
      'assigned'  => t('@actor assigned this ticket to you', array('@actor' => $actor)),
      'commented' => t('@actor added a comment', array('@actor' => $actor)),
      'updated'   => t('@actor updated this ticket', array('@actor' => $actor)),
      'created'   => t('@actor created this ticket', array('@actor' => $actor)),
      'reacted'   => t('@actor reacted to a comment on this ticket', array('@actor' => $actor)),
      'mentioned' => t('@actor mentioned you in a comment', array('@actor' => $actor)),
    );
    $message = isset($type_messages[$n->type]) ? $type_messages[$n->type] : check_plain($n->type);

    $status_label = isset($status_options[$ticket->status]) ? $status_options[$ticket->status] : $ticket->status;

    $dot = !$n->is_read
      ? '<span class="drop-notif-dot" title="' . t('Unread') . '">●</span>'
      : '<span class="drop-notif-dot drop-notif-dot--read">●</span>';

    $rows[] = array(
      'data' => array(
        array('data' => $dot, 'class' => array('drop-notif-col-dot')),
        array('data' => '<span class="drop-tickets-ticket-id">' . check_plain($label) . '</span>'),
        array('data' => l($ticket->title, 'drop/tickets/' . $ticket->tid)),
        array('data' => '<span class="drop-tickets-status drop-tickets-status--' . check_plain($ticket->status) . '">' . check_plain($status_label) . '</span>'),
        array('data' => $message),
        array('data' => $date),
      ),
      'class' => array($n->is_read ? 'drop-notif-read' : 'drop-notif-unread'),
    );
  }

  $output['table'] = array(
    '#theme'      => 'table',
    '#header'     => array('', t('Ticket'), t('Title'), t('Status'), t('Activity'), t('Date')),
    '#rows'       => $rows,
    '#attributes' => array('class' => array('drop-notifications-list')),
  );

  $output['pager'] = array('#theme' => 'pager', '#weight' => 10);

  return $output;
}

// ---------------------------------------------------------------------------
// Admin notification log
// ---------------------------------------------------------------------------

/**
 * Page callback: admin view of all notifications across all users.
 */
function drop_tickets_notification_log_page() {
  backdrop_set_title(t('Notification log'));

  $output = array(
    '#attached' => array(
      'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
    ),
  );

  $total = db_select('drop_notification', 'n')->countQuery()->execute()->fetchField();
  $output['summary'] = array(
    '#markup' => '<p>' . t('@count total notification records.', array('@count' => $total)) . '</p>',
  );

  $notifications = db_select('drop_notification', 'n')
    ->fields('n')
    ->orderBy('n.created', 'DESC')
    ->extend('PagerDefault')
    ->limit(50)
    ->execute()
    ->fetchAll();

  if (empty($notifications)) {
    $output['empty'] = array(
      '#markup' => '<p class="drop-tickets-empty">' . t('No notifications in the log.') . '</p>',
    );
    return $output;
  }

  // Bulk-load related records.
  $tids = array_unique(array_column((array) $notifications, 'tid'));
  $tickets = entity_load('drop_ticket', $tids);
  // Notifications about a ticket that is now hidden from this person are
  // skipped, like those about deleted tickets.
  foreach ($tickets as $notified_tid => $notified_ticket) {
    if (drop_tickets_ticket_hidden($notified_ticket)) {
      unset($tickets[$notified_tid]);
    }
  }

  $pids = array_filter(array_unique(array_map(function($t) { return $t->pid; }, $tickets)));
  $projects = $pids ? entity_load('drop_project', $pids) : array();

  $all_uids = array_unique(array_merge(
    array_column((array) $notifications, 'uid'),
    array_column((array) $notifications, 'actor_uid')
  ));
  $accounts = $all_uids ? user_load_multiple($all_uids) : array();

  $rows = array();
  foreach ($notifications as $n) {
    $ticket    = isset($tickets[$n->tid]) ? $tickets[$n->tid] : NULL;
    $project   = ($ticket && isset($projects[$ticket->pid])) ? $projects[$ticket->pid] : NULL;
    $label     = $ticket ? drop_tickets_ticket_label($ticket, $project) : '#' . $n->tid;
    $recipient = isset($accounts[$n->uid]) ? check_plain($accounts[$n->uid]->name) : 'uid:' . $n->uid;
    $actor     = isset($accounts[$n->actor_uid]) ? check_plain($accounts[$n->actor_uid]->name) : 'uid:' . $n->actor_uid;
    $date      = format_date($n->created, 'custom', 'M j, Y g:i A');
    $ticket_link = $ticket
      ? l($label, 'drop/tickets/' . $n->tid)
      : check_plain($label);

    $rows[] = array(
      'data' => array(
        array('data' => $n->nid),
        array('data' => $ticket_link),
        array('data' => $recipient),
        array('data' => $actor),
        array('data' => check_plain($n->type)),
        array('data' => $n->is_read ? t('Read') : '<strong>' . t('Unread') . '</strong>'),
        array('data' => $date),
      ),
      'class' => array($n->is_read ? 'drop-notif-read' : 'drop-notif-unread'),
    );
  }

  $output['table'] = array(
    '#theme'      => 'table',
    '#header'     => array(t('ID'), t('Ticket'), t('Recipient'), t('Actor'), t('Type'), t('Read'), t('Date')),
    '#rows'       => $rows,
    '#attributes' => array('class' => array('drop-notifications-list')),
  );

  $output['pager'] = array('#theme' => 'pager', '#weight' => 10);

  return $output;
}

// ---------------------------------------------------------------------------
// Flagged tickets
// ---------------------------------------------------------------------------

/**
 * Page callback: toggle a ticket's flagged state and redirect back.
 */
/**
 * Page callback: toggle watch status for the current user on a ticket.
 */
function drop_tickets_watch_toggle(DropTicket $ticket) {
  global $user;
  $watching = in_array($user->uid, drop_tickets_watchers_get($ticket->tid));
  if ($watching) {
    drop_tickets_watcher_remove($ticket->tid, $user->uid);
  }
  else {
    drop_tickets_watcher_add($ticket->tid, $user->uid);
  }
  $destination = isset($_GET['destination']) ? $_GET['destination'] : 'drop/tickets/' . $ticket->tid;
  backdrop_goto($destination);
}

/**
 * Page callback: toggle a single (ticket, flag type) pair.
 *
 * @param DropTicket $ticket
 *   The ticket loaded by the menu wildcard.
 * @param string|int|null $type_tid
 *   The flag type tid to toggle. If NULL or 0, falls back to the Priority
 *   term so old "/flag" links keep working as before.
 */
function drop_tickets_ticket_flag_toggle(DropTicket $ticket, $type_tid = NULL) {
  $type_tid = (int) $type_tid;

  // Backwards-compat: no type_tid → toggle the Priority term so existing
  // bookmarks and inline links continue to work.
  if ($type_tid <= 0) {
    $priority_terms = taxonomy_term_load_multiple(array(), array(
      'name'       => 'Priority',
      'vocabulary' => 'ticket_flag_types',
    ));
    $priority = reset($priority_terms);
    if (!$priority) {
      backdrop_set_message(t('No Priority flag type is defined. Add one at @url.', array(
        '@url' => url('admin/structure/taxonomy/ticket_flag_types'),
      )), 'error');
      backdrop_goto(isset($_GET['destination']) ? $_GET['destination'] : 'drop/tickets/flagged');
    }
    $type_tid = (int) $priority->tid;
  }

  // Validate the type belongs to our vocabulary — refuses arbitrary tids
  // so a stray URL can't apply a non-flag taxonomy term.
  $types = drop_tickets_flag_types_load();
  if (!isset($types[$type_tid])) {
    backdrop_set_message(t('Unknown flag type.'), 'error');
    backdrop_goto(isset($_GET['destination']) ? $_GET['destination'] : 'drop/tickets/flagged');
  }

  $now_set = drop_tickets_ticket_flag_toggle_type((int) $ticket->tid, $type_tid);

  // Soft-limit warning fires only when adding a flag (not when removing).
  if ($now_set) {
    $types = drop_tickets_flag_types_load();
    if (isset($types[$type_tid]) && $types[$type_tid]->limit > 0) {
      $count = db_select('drop_ticket_flag', 'f')
        ->condition('type_tid', $type_tid)
        ->countQuery()
        ->execute()
        ->fetchField();
      if ($count >= $types[$type_tid]->limit) {
        backdrop_set_message(t('You now have @count "@type" flags. The soft limit is @limit.', array(
          '@count' => $count,
          '@type'  => $types[$type_tid]->name,
          '@limit' => $types[$type_tid]->limit,
        )), 'warning');
      }
    }
  }

  $destination = isset($_GET['destination']) ? $_GET['destination'] : 'drop/tickets/flagged';
  backdrop_goto($destination);
}

/**
 * Page callback: show all currently flagged tickets.
 */
// ---------------------------------------------------------------------------
// Recent activity
// ---------------------------------------------------------------------------

/**
 * Page callback: sends old Recent links to All tickets (sorted by activity).
 */
function drop_tickets_recent_page() {
  // Recent is now the default sort of All tickets. Keep old links working.
  $query = array();
  if (!empty($_GET['pid']) && is_numeric($_GET['pid'])) {
    $query['pid'] = (int) $_GET['pid'];
  }
  if (!empty($_GET['assignee'])) {
    $assignee = _drop_tickets_assignee_param($_GET['assignee']);
    if ($assignee) {
      $query['assignee'] = $assignee;
    }
  }
  if (!empty($_GET['status']) && in_array($_GET['status'], array_merge(array('all_tickets', 'imported'), array_keys(drop_tickets_status_options())))) {
    $query['status'] = $_GET['status'];
  }
  backdrop_goto('drop/tickets', array('query' => $query), 301);
}

// ---------------------------------------------------------------------------
// Flagged tickets
// ---------------------------------------------------------------------------

function drop_tickets_flagged_page() {
  global $user;
  backdrop_set_title(t('Flagged tickets'));

  _drop_tickets_handle_show_tags_toggle('drop/tickets/flagged');

  $output = array(
    '#attached' => array(
      'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
    ),
  );

  // ---- Type filter from query string ----
  $filter_tid = isset($_GET['type']) ? (int) $_GET['type'] : 0;

  // ---- Counts per flag type for the filter pills + the badge ----
  $flag_types = drop_tickets_flag_types_load();
  $counts_by_type = array();
  // Join tickets so flags left behind by deleted tickets are not counted.
  $count_query = db_query('SELECT f.type_tid, COUNT(*) AS c FROM {drop_ticket_flag} f INNER JOIN {drop_ticket} t ON t.tid = f.tid GROUP BY f.type_tid');
  foreach ($count_query as $cr) {
    $counts_by_type[(int) $cr->type_tid] = (int) $cr->c;
  }
  // "All" counts tickets, not flags: a ticket with two flags counts once.
  $total_count = drop_tickets_flagged_ticket_count();

  // ---- Filter pills ----
  $pills = array();
  $all_classes = array('drop-tickets-flag-pill');
  if ($filter_tid === 0) {
    $all_classes[] = 'drop-tickets-flag-pill--active';
  }
  $pills[] = l(
    t('All') . ' <span class="drop-tickets-flag-pill-count">' . $total_count . '</span>',
    'drop/tickets/flagged',
    array('html' => TRUE, 'attributes' => array('class' => $all_classes))
  );
  foreach ($flag_types as $type) {
    $count = isset($counts_by_type[$type->tid]) ? $counts_by_type[$type->tid] : 0;
    $classes = array('drop-tickets-flag-pill');
    if ($filter_tid === $type->tid) {
      $classes[] = 'drop-tickets-flag-pill--active';
    }
    $color = $type->color !== '' ? $type->color : '#888';
    $pills[] = l(
      '<span class="drop-tickets-flag-pill-dot" style="background-color: ' . check_plain($color) . ';"></span>'
        . check_plain($type->name)
        . ' <span class="drop-tickets-flag-pill-count">' . $count . '</span>',
      'drop/tickets/flagged',
      array(
        'html' => TRUE,
        'query' => array('type' => $type->tid),
        'attributes' => array('class' => $classes),
      )
    );
  }
  $flagged_toggle_query = array_filter(array('type' => $filter_tid ?: NULL));
  $show_tags_toggle = _drop_tickets_show_tags_toggle_html($user->uid, 'drop/tickets/flagged', $flagged_toggle_query);

  $output['pills'] = array(
    '#markup' => '<div class="drop-tickets-flag-pills">' . implode(' ', $pills) . '</div>'
      . '<div class="drop-tickets-filter-row">' . $show_tags_toggle . '</div>',
    '#weight' => -10,
  );

  // ---- Per-type soft-limit warnings ----
  $warnings = array();
  foreach ($flag_types as $type) {
    if ($type->limit > 0) {
      $type_count = isset($counts_by_type[$type->tid]) ? $counts_by_type[$type->tid] : 0;
      if ($type_count > $type->limit) {
        $warnings[] = t('You have @count "@type" flags (soft limit: @limit).', array(
          '@count' => $type_count,
          '@type'  => $type->name,
          '@limit' => $type->limit,
        ));
      }
    }
  }
  if (!empty($warnings)) {
    $output['warning'] = array(
      '#markup' => '<p class="messages warning">' . implode('<br>', $warnings) . '</p>',
    );
  }

  // ---- Load matching flag rows (filtered by type if requested) ----
  $flag_query = db_select('drop_ticket_flag', 'f')
    ->fields('f')
    ->orderBy('f.created', 'ASC');
  if ($filter_tid > 0) {
    $flag_query->condition('f.type_tid', $filter_tid);
  }
  $flag_rows = $flag_query->execute()->fetchAll();

  if (empty($flag_rows)) {
    $output['empty'] = array(
      '#markup' => '<p class="drop-tickets-empty">' . t('No tickets match this filter. Click <em>All</em> to see every flagged ticket, or apply a flag from any ticket\'s sidebar.') . '</p>',
    );
    return $output;
  }

  if (user_access('administer drop_tickets')) {
    $output['clear'] = array(
      '#markup' => '<p>' . l(t('Clear all flags'), 'drop/tickets/flags/clear') . '</p>',
      '#weight' => -5,
    );
  }

  // ---- Group flag rows by ticket so we can render the chip column ----
  $tids_in_order = array();
  $flags_by_tid = array();
  foreach ($flag_rows as $row) {
    $tid = (int) $row->tid;
    if (!isset($flags_by_tid[$tid])) {
      $tids_in_order[] = $tid;
      $flags_by_tid[$tid] = array();
    }
    $flags_by_tid[$tid][] = (int) $row->type_tid;
  }
  $tickets = entity_load('drop_ticket', $tids_in_order);
  // Leave out tickets a module hides from this person (see
  // hook_drop_tickets_ticket_hidden()).
  foreach ($tickets as $flagged_tid => $flagged_ticket) {
    if (drop_tickets_ticket_hidden($flagged_ticket)) {
      unset($tickets[$flagged_tid]);
    }
  }

  $ordered = array();
  foreach ($tids_in_order as $tid) {
    if (isset($tickets[$tid])) {
      $ordered[] = $tickets[$tid];
    }
  }

  // Sort by priority DESC (Critical → None). PHP's usort is stable, so
  // within each priority group tickets retain their original
  // flag-creation order.
  usort($ordered, function ($a, $b) {
    return (int) $b->priority - (int) $a->priority;
  });

  $pids          = array_unique(array_map(function($t) { return $t->pid; }, $ordered));
  $projects      = entity_load('drop_project', $pids);
  $assignee_uids = array_filter(array_unique(array_map(function($t) { return $t->assignee_uid; }, $ordered)));
  $owner_uids    = array_filter(array_unique(array_map(function($t) { return $t->owner_uid; }, $ordered)));
  $all_uids      = array_unique(array_merge($assignee_uids, $owner_uids));
  $accounts      = $all_uids ? user_load_multiple($all_uids) : array();

  // Bulk-load board tags per ticket for the Boards column. The All tid is
  // excluded — every ticket implicitly belongs to All, so showing it would
  // add noise with no information.
  $flagged_boards_map = array();
  if (!empty($tids_in_order)) {
    $all_board_tid_for_flagged = (int) drop_tickets_all_board_tid();
    $flagged_board_query = db_select('field_data_field_drop_board', 'fb')
      ->fields('fb', array('entity_id', 'field_drop_board_tid'))
      ->condition('fb.entity_type', 'drop_ticket')
      ->condition('fb.deleted', 0)
      ->condition('fb.entity_id', $tids_in_order, 'IN');
    $flagged_board_query->innerJoin('taxonomy_term_data', 'd', 'd.tid = fb.field_drop_board_tid');
    $flagged_board_query->fields('d', array('name', 'weight'));
    $flagged_board_query->orderBy('d.weight')->orderBy('d.name');
    foreach ($flagged_board_query->execute() as $fbr) {
      if ((int) $fbr->field_drop_board_tid === $all_board_tid_for_flagged) {
        continue;
      }
      $flagged_boards_map[(int) $fbr->entity_id][] = $fbr->name;
    }
  }

  $type_options    = drop_tickets_type_options();
  $status_options  = drop_tickets_all_status_options();
  $priority_labels = drop_suite_priority_labels();

  // Bulk-load drop_tags terms for the untagged indicator + chip strip.
  $flagged_tags_map = _drop_tickets_bulk_tags_map($tids_in_order);
  $show_list_tags   = drop_tickets_show_list_tags_get($user->uid);

  $ticket_link_options = drop_tickets_ticket_report_link_options(array(
    'path' => 'drop/tickets/flagged',
    'query' => $filter_tid > 0 ? array('type' => $filter_tid) : array(),
  ));
  $rows = array();
  $i    = 1;
  foreach ($ordered as $ticket) {
    $project   = isset($projects[$ticket->pid]) ? $projects[$ticket->pid] : NULL;
    $label     = drop_tickets_ticket_label($ticket, $project);
    $proj_name = $project ? l($project->name, 'drop/projects/' . $project->pid) : '—';
    $assignee  = drop_tickets_assignee_label($ticket, $accounts);
    $type_label     = isset($type_options[$ticket->type]) ? $type_options[$ticket->type] : $ticket->type;
    $status_label   = isset($status_options[$ticket->status]) ? $status_options[$ticket->status] : $ticket->status;
    $priority_class = 'drop-priority-' . drop_suite_priority_class($ticket->priority);
    $priority_dot   = '<span class="drop-tickets-priority-dot ' . $priority_class . '" title="' . check_plain(isset($priority_labels[$ticket->priority]) ? $priority_labels[$ticket->priority] : '') . '"></span>';

    // Render all flag chips for this ticket (not just the filter type) so
    // multi-flag tickets show their full state even on a filtered view.
    $flags_cell = drop_tickets_ticket_flags_render($flags_by_tid[$ticket->tid], 'normal');

    // Board chips cell — same pattern as /drop/tickets, All board excluded.
    $board_cell = '';
    if (!empty($flagged_boards_map[$ticket->tid])) {
      $board_pieces = array();
      foreach ($flagged_boards_map[$ticket->tid] as $board_name) {
        $board_pieces[] = '<span class="drop-tickets-board-tag">' . check_plain($board_name) . '</span>';
      }
      $board_cell = implode(' ', $board_pieces);
    }

    $flagged_tag_terms = isset($flagged_tags_map[$ticket->tid]) ? $flagged_tags_map[$ticket->tid] : array();
    $title_cell_html   = l($ticket->title, 'drop/tickets/' . $ticket->tid, $ticket_link_options)
      . _drop_tickets_untagged_indicator(!empty($flagged_tag_terms))
      . _drop_tickets_tag_chip_strip($flagged_tag_terms, $show_list_tags);

    $rows[] = array(
      'data' => array(
        array('data' => '<strong>' . $i . '</strong>', 'class' => array('drop-tickets-flag-rank')),
        array('data' => '<span class="drop-tickets-ticket-id">' . check_plain($label) . '</span>'),
        array('data' => $proj_name),
        array('data' => $title_cell_html, 'class' => array('drop-tickets-col-title')),
        array('data' => $priority_dot, 'class' => array('drop-tickets-col-priority')),
        array('data' => $flags_cell, 'class' => array('drop-tickets-col-flag')),
        array('data' => drop_tickets_type_badge($ticket->type, $type_label)),
        array('data' => drop_tickets_status_cell_markup($ticket, $status_label)),
        array('data' => $board_cell, 'class' => array('drop-tickets-col-boards')),
        array('data' => $assignee),
      ),
      'class' => array($priority_class),
    );
    $i++;
  }

  $output['table'] = array(
    '#theme'      => 'table',
    '#header'     => array(t('#'), t('ID'), t('Project'), t('Title'), t('P'), t('Flags'), t('Type'), t('Status'), t('Boards'), t('Assignee')),
    '#rows'       => $rows,
    '#attributes' => array('class' => array('drop-tickets-list', 'drop-tickets-flagged-list')),
  );

  return $output;
}

/**
 * Confirm form: clear all flags.
 */
function drop_tickets_flags_clear_form($form, &$form_state) {
  return confirm_form(
    $form,
    t('Clear all flagged tickets?'),
    'drop/tickets/flagged',
    t('This will remove all flags. No one will see any priority tickets until you flag new ones.'),
    t('Clear all flags'),
    t('Cancel')
  );
}

/**
 * Submit handler: delete all flags.
 */
function drop_tickets_flags_clear_form_submit($form, &$form_state) {
  db_delete('drop_ticket_flag')->execute();
  backdrop_set_message(t('All flags cleared.'));
  $form_state['redirect'] = 'drop/tickets/flagged';
}

// ---------------------------------------------------------------------------
// Bulk tickets tool — MOVED to drop_admin_tools module (drop_suite_lab).
// ---------------------------------------------------------------------------

// (Bulk ticket page, form, query, and tag-add/remove helpers have been
// extracted into modules/drop_suite_lab/drop_admin_tools/ so drop_tickets
// stays focused on contrib-quality ticket functionality. The route
// drop/tickets/bulk is now served by drop_admin_tools_menu().)

// (Old bulk tool function bodies removed. See drop_admin_tools module.)
// ---------------------------------------------------------------------------
// Activate imported ticket
// ---------------------------------------------------------------------------

/**
 * Page callback: clear import_id on a ticket, moving it into the normal flow.
 */
function drop_tickets_ticket_activate(DropTicket $ticket) {
  if (empty($ticket->import_id)) {
    backdrop_set_message(t('This ticket is already active.'), 'warning');
    backdrop_goto('drop/tickets/' . $ticket->tid);
  }

  $ticket->import_id = NULL;
  $ticket->save();

  backdrop_set_message(t('Ticket !link is now active and will appear in the normal ticket list.', array(
    '!link' => l(drop_tickets_ticket_label($ticket), 'drop/tickets/' . $ticket->tid),
  )));
  backdrop_goto('drop/tickets/' . $ticket->tid);
}

// ---------------------------------------------------------------------------
// Stale tickets report
// ---------------------------------------------------------------------------

/**
 * Page callback: Reports parent tab — delegates to stale report.
 */
function drop_tickets_reports_page() {
  return drop_tickets_stale_report_page();
}

/**
 * Page callback: tickets not done and not updated in N+ days, oldest first.
 */
function drop_tickets_stale_report_page() {
  global $user;

  $stale_days = (int) config_get('drop_tickets.settings', 'stale_days');
  if ($stale_days < 1) {
    $stale_days = 20;
  }

  backdrop_set_title(t('Stale tickets'));

  _drop_tickets_handle_show_tags_toggle('drop/tickets/reports/stale');

  $output = array(
    '#attached' => array(
      'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
    ),
  );

  // Filters.
  $pid_filter      = (!empty($_GET['pid'])      && is_numeric($_GET['pid']))      ? (int) $_GET['pid']      : 0;
  $assignee_filter = (!empty($_GET['assignee']) && is_numeric($_GET['assignee'])) ? (int) $_GET['assignee'] : 0;
  $valid_status_keys = array_merge(array('', 'all_tickets', 'imported'), array_keys(drop_tickets_status_options()));
  $status_filter   = (isset($_GET['status']) && in_array($_GET['status'], $valid_status_keys)) ? $_GET['status'] : '';

  // --- Project Mode ---
  $project_mode     = drop_tickets_project_mode_get($user->uid);
  $stale_mode_active = $project_mode && !empty($project_mode['report']) && $project_mode['report'] === 'stale';

  if (isset($_GET['enter_mode'])) {
    drop_tickets_project_mode_set($user->uid, 'stale', t('Stale'), 'drop/tickets/reports/stale', array(
      'pid'      => $pid_filter ?: NULL,
      'assignee' => $assignee_filter ?: NULL,
      'status'   => $status_filter ?: NULL,
    ));
    $rq = array_filter(array('pid' => $pid_filter ?: NULL, 'assignee' => $assignee_filter ?: NULL, 'status' => $status_filter ?: NULL));
    backdrop_goto('drop/tickets/reports/stale', array('query' => $rq));
    return;
  }
  if (isset($_GET['exit_mode'])) {
    drop_tickets_project_mode_clear($user->uid);
    $rq = array_filter(array('pid' => $pid_filter ?: NULL, 'assignee' => $assignee_filter ?: NULL, 'status' => $status_filter ?: NULL));
    backdrop_goto('drop/tickets/reports/stale', array('query' => $rq));
    return;
  }
  if ($stale_mode_active && !isset($_GET['pid']) && !isset($_GET['assignee']) && !isset($_GET['status'])) {
    $f               = $project_mode['filters'];
    $pid_filter      = !empty($f['pid'])      ? (int) $f['pid']         : 0;
    $assignee_filter = !empty($f['assignee']) ? (int) $f['assignee']    : 0;
    $status_filter   = !empty($f['status'])   ? (string) $f['status']   : '';
  }
  elseif ($stale_mode_active && (isset($_GET['pid']) || isset($_GET['assignee']) || isset($_GET['status']))) {
    drop_tickets_project_mode_set($user->uid, 'stale', t('Stale'), 'drop/tickets/reports/stale', array(
      'pid'      => $pid_filter ?: NULL,
      'assignee' => $assignee_filter ?: NULL,
      'status'   => $status_filter ?: NULL,
    ));
    $project_mode      = drop_tickets_project_mode_get($user->uid);
    $stale_mode_active = TRUE;
  }

  // Build project dropdown.
  $project_pids = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t', array('pid'))
    ->isNull('t.import_id')
    ->distinct()
    ->execute()->fetchCol();
  $proj_opts_html = '<option value="0"' . (!$pid_filter ? ' selected' : '') . '>' . t('— All projects —') . '</option>';
  if (!empty($project_pids)) {
    $all_projects = entity_load('drop_project', $project_pids);
    uasort($all_projects, function($a, $b) { return strcasecmp($a->name, $b->name); });
    foreach ($all_projects as $proj) {
      $proj_opts_html .= '<option value="' . (int) $proj->pid . '"' . ($pid_filter === (int) $proj->pid ? ' selected' : '') . '>' . check_plain($proj->name) . '</option>';
    }
  }

  // Build assignee dropdown.
  $assignee_uids_all = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t', array('assignee_uid'))
    ->isNotNull('t.assignee_uid')
    ->condition('t.assignee_uid', 0, '>')
    ->isNull('t.import_id')
    ->distinct()
    ->execute()->fetchCol();
  $assignee_opts_html = '<option value="0"' . (!$assignee_filter ? ' selected' : '') . '>' . t('— All assignees —') . '</option>';
  if (!empty($assignee_uids_all)) {
    $all_accounts = user_load_multiple($assignee_uids_all);
    uasort($all_accounts, function($a, $b) { return strcasecmp($a->name, $b->name); });
    foreach ($all_accounts as $acct) {
      $assignee_opts_html .= '<option value="' . (int) $acct->uid . '"' . ($assignee_filter === (int) $acct->uid ? ' selected' : '') . '>' . check_plain($acct->name) . '</option>';
    }
  }

  // Mode button.
  $stale_mode_query = array_filter(array('pid' => $pid_filter ?: NULL, 'assignee' => $assignee_filter ?: NULL, 'status' => $status_filter ?: NULL));
  if ($stale_mode_active) {
    $exit_url  = url('drop/tickets/reports/stale', array('query' => array('exit_mode' => 1) + $stale_mode_query));
    $mode_btn  = '<a href="' . $exit_url . '" class="drop-tickets-project-mode-btn drop-tickets-project-mode-btn--active" title="' . t('Project Mode is active. Current filters are frozen. Click to exit.') . '">'
      . icon('x-circle', array('attributes' => array('width' => 14, 'height' => 14))) . ' ' . t('Exit Project Mode') . '</a>';
  }
  else {
    $enter_url = url('drop/tickets/reports/stale', array('query' => array('enter_mode' => 1) + $stale_mode_query));
    $mode_btn  = '<a href="' . $enter_url . '" class="drop-tickets-project-mode-btn" title="' . t('Enter Project Mode to freeze the current filters. A persistent back link will appear on each ticket, making it easy to work through this list.') . '">'
      . icon('play-circle', array('attributes' => array('width' => 14, 'height' => 14))) . ' ' . t('Enter Project Mode') . '</a>';
  }

  // Filter form.
  $filter_form = '<form method="get" action="' . url('drop/tickets/reports/stale') . '" class="drop-tickets-filter-form">'
    . '<select name="status" class="drop-tickets-filter-select" onchange="this.form.submit()">' . _drop_tickets_status_select_html($status_filter) . '</select>'
    . '<select name="pid" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $proj_opts_html . '</select>'
    . '<select name="assignee" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $assignee_opts_html . '</select>'
    . '</form>';

  $show_tags_toggle = _drop_tickets_show_tags_toggle_html($user->uid, 'drop/tickets/reports/stale', array_filter(array(
    'pid'      => $pid_filter ?: NULL,
    'assignee' => $assignee_filter ?: NULL,
    'status'   => $status_filter ?: NULL,
  )));

  $output['filters'] = array(
    '#markup' => '<div class="drop-tickets-filter-row">' . $filter_form . $show_tags_toggle . (drop_tickets_project_mode_enabled() ? $mode_btn : '') . '</div>',
    '#weight' => -20,
  );

  $cutoff = REQUEST_TIME - ($stale_days * 86400);

  $query = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t')
    ->condition('t.changed', $cutoff, '<')
    ->orderBy('t.changed', 'ASC');

  if ($status_filter === 'imported') {
    $query->isNotNull('t.import_id');
  }
  else {
    $query->isNull('t.import_id');
  }

  if ($status_filter === 'imported' || $status_filter === 'all_tickets') {
    // No status condition — show all stale tickets regardless of status.
  }
  elseif ($status_filter) {
    $query->condition('t.status', $status_filter);
  }
  else {
    // Default: active statuses only (excludes Icebox and Closed).
    $query->condition('t.status', drop_tickets_active_statuses(), 'IN');
  }
  if ($pid_filter) {
    $query->condition('t.pid', $pid_filter);
  }
  if ($assignee_filter) {
    $query->condition('t.assignee_uid', $assignee_filter);
  }

  $tickets = $query->execute()->fetchAll();

  $count = count($tickets);
  $output['summary'] = array(
    '#markup' => '<p>' . format_plural($count,
      '1 ticket has not been updated in more than @days day.',
      '@count tickets have not been updated in more than @days days.',
      array('@days' => $stale_days)
    ) . '</p>',
  );

  if (empty($tickets)) {
    return $output;
  }

  // Bulk-load projects and users.
  $pids          = array_unique(array_column((array) $tickets, 'pid'));
  $projects      = entity_load('drop_project', $pids);
  $assignee_uids = array_filter(array_unique(array_column((array) $tickets, 'assignee_uid')));
  $accounts      = $assignee_uids ? user_load_multiple($assignee_uids) : array();

  $type_options   = drop_tickets_type_options();
  $status_options = drop_tickets_all_status_options();
  $now            = REQUEST_TIME;

  // Bulk-load drop_tags for the untagged indicator + chip strip.
  $stale_tids     = array_column((array) $tickets, 'tid');
  $stale_tags_map = _drop_tickets_bulk_tags_map($stale_tids);
  $show_list_tags = drop_tickets_show_list_tags_get($user->uid);

  $ticket_link_options = drop_tickets_ticket_report_link_options(array(
    'path' => 'drop/tickets/reports/stale',
    'query' => $stale_mode_query ?: array('status' => ''),
  ));
  $rows = array();
  foreach ($tickets as $ticket) {
    $project   = isset($projects[$ticket->pid]) ? $projects[$ticket->pid] : NULL;
    $label     = drop_tickets_ticket_label($ticket, $project);
    $proj_name = $project ? l($project->name, 'drop/projects/' . $project->pid) : '—';
    $assignee  = drop_tickets_assignee_label($ticket, $accounts);
    $type_label   = isset($type_options[$ticket->type]) ? $type_options[$ticket->type] : $ticket->type;
    $status_label = isset($status_options[$ticket->status]) ? $status_options[$ticket->status] : $ticket->status;

    $days_stale = (int) floor(($now - $ticket->changed) / 86400);
    $days_label = format_plural($days_stale, '1 day', '@count days');

    $stale_tag_terms = isset($stale_tags_map[$ticket->tid]) ? $stale_tags_map[$ticket->tid] : array();
    $title_cell_html = l($ticket->title, 'drop/tickets/' . $ticket->tid, $ticket_link_options)
      . _drop_tickets_untagged_indicator(!empty($stale_tag_terms))
      . _drop_tickets_tag_chip_strip($stale_tag_terms, $show_list_tags);

    $rows[] = array(
      'data' => array(
        array('data' => '<span class="drop-tickets-ticket-id">' . check_plain($label) . '</span>'),
        array('data' => $proj_name),
        array('data' => $title_cell_html, 'class' => array('drop-tickets-col-title')),
        array('data' => drop_tickets_type_badge($ticket->type, $type_label)),
        array('data' => drop_tickets_status_cell_markup($ticket, $status_label)),
        array('data' => $assignee),
        array('data' => $days_label),
      ),
    );
  }

  $output['table'] = array(
    '#theme'      => 'table',
    '#header'     => array(
      t('ID'), t('Project'), t('Title'), t('Type'), t('Status'),
      t('Assignee'), t('Last updated'),
    ),
    '#rows'       => $rows,
    '#attributes' => array('class' => array('drop-tickets-list')),
  );

  return $output;
}

// ---------------------------------------------------------------------------
// Review / triage
// ---------------------------------------------------------------------------

/**
 * Page callback: personal ticket review / triage queue.
 *
 * Shows all active tickets sorted unreviewed-first. Each row has an AJAX
 * toggle button the current user can click to mark a ticket as reviewed.
 * Reviewed tickets are shown below, visually dimmed, until flags are cleared.
 */
function drop_tickets_review_page() {
  global $user;

  backdrop_set_title(t('Review'));

  _drop_tickets_handle_show_tags_toggle('drop/tickets/review');

  $output = array(
    '#attached' => array(
      'css' => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css'),
      'js'  => array(backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.js'),
    ),
  );

  // --- Project Mode + filter handling for Review report ---

  $project_mode = drop_tickets_project_mode_get($user->uid);
  // Only treat as active on this report if it was entered here.
  $review_mode_active = $project_mode && !empty($project_mode['report']) && $project_mode['report'] === 'review';

  // Parse filter params from URL.
  $valid_status_keys = array_merge(array('', 'all_tickets', 'imported'), array_keys(drop_tickets_status_options()));
  $pid_filter    = (!empty($_GET['pid']) && is_numeric($_GET['pid'])) ? (int) $_GET['pid'] : 0;
  $tag_filter    = (!empty($_GET['tag']) && is_numeric($_GET['tag'])) ? (int) $_GET['tag'] : 0;
  $status_filter = (isset($_GET['status']) && in_array($_GET['status'], $valid_status_keys))
    ? $_GET['status'] : '';

  // Handle mode toggle actions (GET params trigger a state change + redirect).
  if (isset($_GET['enter_mode'])) {
    drop_tickets_project_mode_set($user->uid, 'review', t('Review'), 'drop/tickets/review', array(
      'pid'    => $pid_filter ?: NULL,
      'tag'    => $tag_filter ?: NULL,
      'status' => $status_filter ?: NULL,
    ));
    $rq = array_filter(array('pid' => $pid_filter ?: NULL, 'tag' => $tag_filter ?: NULL, 'status' => $status_filter ?: NULL));
    backdrop_goto('drop/tickets/review', array('query' => $rq));
    return;
  }
  if (isset($_GET['exit_mode'])) {
    drop_tickets_project_mode_clear($user->uid);
    $rq = array_filter(array('pid' => $pid_filter ?: NULL, 'tag' => $tag_filter ?: NULL, 'status' => $status_filter ?: NULL));
    backdrop_goto('drop/tickets/review', array('query' => $rq));
    return;
  }

  // If in project mode on this report and no URL filter params, load saved values.
  if ($review_mode_active && !isset($_GET['pid']) && !isset($_GET['tag']) && !isset($_GET['status'])) {
    $filters       = $project_mode['filters'];
    $pid_filter    = !empty($filters['pid'])    ? (int) $filters['pid']      : 0;
    $tag_filter    = !empty($filters['tag'])    ? (int) $filters['tag']      : 0;
    $status_filter = !empty($filters['status']) ? (string) $filters['status'] : '';
  }
  // If in project mode on this report and user changed filters via URL, update saved values.
  elseif ($review_mode_active && (isset($_GET['pid']) || isset($_GET['tag']) || isset($_GET['status']))) {
    drop_tickets_project_mode_set($user->uid, 'review', t('Review'), 'drop/tickets/review', array(
      'pid'    => $pid_filter ?: NULL,
      'tag'    => $tag_filter ?: NULL,
      'status' => $status_filter ?: NULL,
    ));
    $project_mode = drop_tickets_project_mode_get($user->uid);
  }

  // Build project dropdown (all projects that have tickets).
  $all_project_pids = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t', array('pid'))
    ->distinct()
    ->execute()->fetchCol();
  $proj_opts_html = '<option value="0"' . (!$pid_filter ? ' selected' : '') . '>' . t('— All projects —') . '</option>';
  if (!empty($all_project_pids)) {
    $all_projects = entity_load('drop_project', $all_project_pids);
    uasort($all_projects, function($a, $b) { return strcasecmp($a->name, $b->name); });
    foreach ($all_projects as $proj) {
      $proj_opts_html .= '<option value="' . (int) $proj->pid . '"'
        . ($pid_filter === (int) $proj->pid ? ' selected' : '') . '>'
        . check_plain($proj->name) . '</option>';
    }
  }

  // Build tag dropdown.
  $tag_opts_html = '<option value="0"' . (!$tag_filter ? ' selected' : '') . '>' . t('— All tags —') . '</option>';
  $tags_vocab = taxonomy_vocabulary_load('drop_tags');
  if ($tags_vocab) {
    $all_terms = db_select('taxonomy_term_data', 'd')
      ->fields('d', array('tid', 'name'))
      ->condition('d.vocabulary', 'drop_tags')
      ->orderBy('d.name')
      ->execute()->fetchAllKeyed();
    foreach ($all_terms as $tid => $tname) {
      $tag_opts_html .= '<option value="' . (int) $tid . '"'
        . ($tag_filter === (int) $tid ? ' selected' : '') . '>'
        . check_plain($tname) . '</option>';
    }
  }

  // Build status dropdown.
  $status_opts_html = _drop_tickets_status_select_html($status_filter);

  // Mode button — Enter or Exit.
  $mode_query = array_filter(array(
    'pid'    => $pid_filter ?: NULL,
    'tag'    => $tag_filter ?: NULL,
    'status' => $status_filter ?: NULL,
  ));
  if ($review_mode_active) {
    $exit_url = url('drop/tickets/review', array('query' => array('exit_mode' => 1) + $mode_query));
    $mode_btn = '<a href="' . $exit_url . '" class="drop-tickets-project-mode-btn drop-tickets-project-mode-btn--active" title="' . t('Project Mode is active. Current filters are frozen. Click to exit.') . '">'
      . icon('x-circle', array('attributes' => array('width' => 14, 'height' => 14)))
      . ' ' . t('Exit Project Mode') . '</a>';
  }
  else {
    $enter_url = url('drop/tickets/review', array('query' => array('enter_mode' => 1) + $mode_query));
    $mode_btn = '<a href="' . $enter_url . '" class="drop-tickets-project-mode-btn" title="' . t('Enter Project Mode to freeze the current filters. A persistent back link will appear on each ticket, making it easy to work through this list.') . '">'
      . icon('play-circle', array('attributes' => array('width' => 14, 'height' => 14)))
      . ' ' . t('Enter Project Mode') . '</a>';
  }

  // Filter form.
  $filter_form = '<form method="get" action="' . url('drop/tickets/review') . '" class="drop-tickets-filter-form">'
    . '<select name="status" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $status_opts_html . '</select>'
    . '<select name="pid" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $proj_opts_html . '</select>'
    . '<select name="tag" class="drop-tickets-filter-select" onchange="this.form.submit()">' . $tag_opts_html . '</select>'
    . '</form>';

  $show_tags_toggle = _drop_tickets_show_tags_toggle_html($user->uid, 'drop/tickets/review', array_filter(array(
    'pid'    => $pid_filter ?: NULL,
    'tag'    => $tag_filter ?: NULL,
    'status' => $status_filter ?: NULL,
  )));

  $output['filters'] = array(
    '#markup' => '<div class="drop-tickets-filter-row">' . $filter_form . $show_tags_toggle . (drop_tickets_project_mode_enabled() ? $mode_btn : '') . '</div>',
    '#weight' => -20,
  );

  // Load active tickets, applying any filters.
  $query = db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->fields('t', array('tid', 'title', 'status', 'pid', 'assignee_uid', 'priority', 'created', 'changed', 'active_since'))
    ->orderBy('t.priority', 'DESC')
    ->orderBy('t.tid', 'ASC');

  if ($status_filter === 'imported') {
    // Show only imported tickets.
    $query->isNotNull('t.import_id');
  }
  elseif ($status_filter === 'all_tickets') {
    // No status condition — show everything except imported.
    $query->isNull('t.import_id');
  }
  elseif ($status_filter) {
    $query->condition('t.status', $status_filter);
    $query->isNull('t.import_id');
  }
  else {
    $query->condition('t.status', drop_tickets_active_statuses(), 'IN');
    $query->isNull('t.import_id');
  }
  if ($pid_filter) {
    $query->condition('t.pid', $pid_filter);
  }
  if ($tag_filter) {
    $query->join('field_data_field_drop_tags', 'ftag',
      'ftag.entity_id = t.tid AND ftag.entity_type = :et AND ftag.deleted = 0',
      array(':et' => 'drop_ticket'));
    $query->condition('ftag.field_drop_tags_tid', $tag_filter);
  }

  $tickets_raw = $query->execute()->fetchAll();

  if (empty($tickets_raw)) {
    $output['empty'] = array(
      '#markup' => '<p class="drop-tickets-empty">' . t('No active tickets to review.') . '</p>',
    );
    return $output;
  }

  $reviewed_tids = drop_tickets_review_get($user->uid);
  $reviewed_set  = array_flip($reviewed_tids);
  $reviewed_count = count($reviewed_tids);

  // Controls bar.
  $clear_link = $reviewed_count
    ? l(t('Clear @count reviewed flag(s)', array('@count' => $reviewed_count)),
        'drop/tickets/review/clear',
        array('query' => array('token' => backdrop_get_token('review-clear')) + backdrop_get_destination()))
    : '';
  $output['controls'] = array(
    '#markup' => '<div class="drop-tickets-review-controls">'
      . '<span class="drop-tickets-review-summary">'
      . format_plural(count($tickets_raw), '1 ticket', '@count tickets')
      . ($reviewed_count ? ', ' . format_plural($reviewed_count, '1 reviewed', '@count reviewed') : '')
      . '</span>'
      . ($clear_link ? ' &nbsp;·&nbsp; ' . $clear_link : '')
      . '</div>',
    '#weight' => -10,
  );

  // Bulk-load related data.
  $tids = array_column($tickets_raw, 'tid');
  $pids = array_filter(array_unique(array_column($tickets_raw, 'pid')));
  $auids = array_filter(array_unique(array_column($tickets_raw, 'assignee_uid')));
  $projects = $pids  ? entity_load('drop_project', $pids)  : array();
  $accounts = $auids ? user_load_multiple($auids) : array();
  $status_options = drop_tickets_all_status_options();

  // Index tickets by tid for easy lookup.
  $tickets_by_tid = array();
  foreach ($tickets_raw as $t) {
    $tickets_by_tid[$t->tid] = $t;
  }

  // Split into unreviewed (first) and reviewed (last).
  $unreviewed = array();
  $reviewed   = array();
  foreach ($tickets_raw as $t) {
    if (isset($reviewed_set[$t->tid])) {
      $reviewed[] = $t;
    }
    else {
      $unreviewed[] = $t;
    }
  }
  $ordered = array_merge($unreviewed, $reviewed);

  // Bulk-load drop_tags for the untagged indicator + chip strip.
  $review_tags_map = _drop_tickets_bulk_tags_map($tids);
  $show_list_tags  = drop_tickets_show_list_tags_get($user->uid);

  $ticket_link_options = drop_tickets_ticket_report_link_options(array(
    'path' => 'drop/tickets/review',
    'query' => $mode_query ?: array('status' => ''),
  ));
  $token = backdrop_get_token('review-toggle');
  $rows  = array();
  foreach ($ordered as $t) {
    $is_reviewed = isset($reviewed_set[$t->tid]);
    $project     = isset($projects[$t->pid]) ? $projects[$t->pid] : NULL;
    $proj_name   = $project ? check_plain($project->name) : '—';
    $assignee    = (!empty($t->assignee_uid) && isset($accounts[$t->assignee_uid]))
      ? check_plain($accounts[$t->assignee_uid]->name) : '—';
    $status_label = isset($status_options[$t->status]) ? $status_options[$t->status] : $t->status;

    $btn_class  = 'drop-tickets-review-btn' . ($is_reviewed ? ' drop-tickets-review-btn--done' : '');
    $btn_title  = $is_reviewed ? t('Reviewed — click to unmark') : t('Mark as reviewed');
    $toggle_url = url('drop/tickets/review/toggle/' . $t->tid,
      array('query' => array('token' => $token)));
    // Both icons are always rendered; CSS toggles which one is visible.
    $icon_off = icon('circle',       array('attributes' => array('width' => 20, 'height' => 20)));
    $icon_on  = icon('check-circle', array('attributes' => array('width' => 20, 'height' => 20)));
    $btn = '<button type="button" class="' . $btn_class . '" '
      . 'data-url="' . check_plain($toggle_url) . '" '
      . 'data-tid="' . (int) $t->tid . '" '
      . 'title="' . $btn_title . '">'
      . '<span class="drop-tickets-review-icon-off">' . $icon_off . '</span>'
      . '<span class="drop-tickets-review-icon-on">' . $icon_on . '</span>'
      . '</button>';

    $review_tag_terms = isset($review_tags_map[$t->tid]) ? $review_tags_map[$t->tid] : array();
    $title_cell_html  = l($t->title, 'drop/tickets/' . $t->tid, $ticket_link_options)
      . _drop_tickets_untagged_indicator(!empty($review_tag_terms))
      . _drop_tickets_tag_chip_strip($review_tag_terms, $show_list_tags);

    $rows[] = array(
      'data' => array(
        array('data' => $btn,   'class' => array('drop-tickets-review-col-btn')),
        array('data' => $title_cell_html),
        array('data' => $proj_name),
        array('data' => $assignee),
        array('data' => drop_tickets_status_cell_markup($t, $status_label)),
      ),
      'class' => array(
        'drop-tickets-review-row',
        $is_reviewed ? 'drop-tickets-review-row--done' : '',
        drop_suite_priority_class($t->priority) ? 'drop-priority-' . drop_suite_priority_class($t->priority) : '',
      ),
      'data-tid' => (int) $t->tid,
    );
  }

  $output['table'] = array(
    '#theme'      => 'table',
    '#header'     => array('', t('Title'), t('Project'), t('Assignee'), t('Status')),
    '#rows'       => $rows,
    '#attributes' => array('class' => array('drop-tickets-review-table')),
    '#empty'      => t('No active tickets.'),
  );

  return $output;
}

/**
 * AJAX callback: toggles the review flag for a ticket.
 *
 * Returns JSON: {tid, reviewed}.
 */
function drop_tickets_review_toggle($tid) {
  global $user;

  backdrop_add_http_header('Content-Type', 'application/json');

  $token = isset($_GET['token']) ? $_GET['token'] : '';
  if (!backdrop_valid_token($token, 'review-toggle')) {
    print backdrop_json_encode(array('error' => 'invalid token'));
    exit();
  }

  $tid      = (int) $tid;
  $reviewed = drop_tickets_review_toggle_state($user->uid, $tid);
  print backdrop_json_encode(array('tid' => $tid, 'reviewed' => $reviewed));
  exit();
}

/**
 * Page callback: clears all review flags for the current user.
 */
function drop_tickets_review_clear() {
  global $user;

  if (!backdrop_valid_token($_GET['token'], 'review-clear')) {
    backdrop_access_denied();
    return;
  }

  drop_tickets_review_clear_all($user->uid);
  backdrop_set_message(t('Review flags cleared.'));
  backdrop_goto('drop/tickets/review');
}

/**
 * Builds one row of the Linked tickets table on a ticket page.
 *
 * Parent, child and related tickets all use this, so a closed ticket is
 * struck through the same way in every group.
 *
 * @param object $linked
 *   The linked ticket (needs tid, title, status, pid).
 * @param array $projects
 *   Loaded drop_project entities keyed by pid.
 * @param string $relationship
 *   Label for the Relationship column (Parent, Child, Relates to...).
 * @param array $status_options
 *   Status machine name => label.
 * @param array $done_statuses
 *   Status machine names that count as finished.
 * @param string $actions
 *   Optional HTML for the Actions column.
 *
 * @return string
 *   The table row markup.
 */
function _drop_tickets_linked_ticket_row($linked, array $projects, $relationship, array $status_options, array $done_statuses, $actions = '') {
  $project = isset($projects[$linked->pid]) ? $projects[$linked->pid] : NULL;
  $label   = drop_tickets_ticket_label($linked, $project);
  $status  = isset($status_options[$linked->status]) ? $status_options[$linked->status] : $linked->status;
  $closed  = in_array($linked->status, $done_statuses);
  return '<tr class="drop-tickets-related-item' . ($closed ? ' drop-tickets-related-item--closed' : '') . '">'
    . '<td><span class="drop-tickets-ticket-id">' . check_plain($label) . '</span></td>'
    . '<td>' . l($linked->title, 'drop/tickets/' . $linked->tid) . '</td>'
    . '<td><span class="drop-tickets-rel-type">' . check_plain($relationship) . '</span></td>'
    . '<td><span class="drop-tickets-status drop-tickets-status--' . check_plain($linked->status) . '">' . check_plain($status) . '</span></td>'
    . '<td>' . $actions . '</td>'
    . '</tr>';
}

/**
 * Page callback: @mention names for the rich comment editor.
 *
 * Wraps mentions_autocomplete(). Up to Mentions 1.x-1.0.0-beta, that prints
 * its JSON without stopping the page, so the HTML page would follow it; later
 * versions return the names instead. Both are handled. For one ticket, people
 * who can't see it (a module such as Drop Teams hides it from them) are left
 * out, so nobody is offered who wouldn't be notified.
 *
 * @param string $string
 *   The start of a name.
 * @param object|null $ticket
 *   The ticket the comment is on, or NULL for a general list.
 */
function drop_tickets_mention_names($string = '', $ticket = NULL) {
  $json = '[]';
  if (module_exists('mentions')) {
    $names = NULL;
    $settings = config_get('mentions.settings', 'mentions');
    $by_name = !empty($settings['input']['source']) && $settings['input']['source'] === 'property:name';
    if ($ticket && $string !== '' && $by_name && module_implements('drop_tickets_ticket_hidden')) {
      // Look further than Mentions' own five, since some matches are dropped.
      $found = db_select('users', 'u')
        ->fields('u', array('uid', 'name'))
        ->condition('u.status', 1)
        ->condition('u.name', db_like($string) . '%', 'LIKE')
        ->orderBy('u.name')
        ->range(0, 50)
        ->execute()
        ->fetchAllKeyed();
      $names = array();
      foreach ($found as $uid => $name) {
        $account = user_load($uid);
        if ($account && !drop_tickets_ticket_hidden($ticket, $account)) {
          $names[] = $name;
          if (count($names) >= 5) {
            break;
          }
        }
      }
      $json = backdrop_json_encode($names);
    }
    else {
      ob_start();
      $result = mentions_autocomplete($string);
      $json = ob_get_clean();
      if (is_array($result)) {
        $json = backdrop_json_encode($result);
      }
    }
  }
  backdrop_add_http_header('Content-Type', 'application/json; charset=utf-8');
  print $json;
  backdrop_exit();
}
