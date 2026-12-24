<?php
/**
 * @file
 * Admin forms for Drop Tickets.
 */

// ---------------------------------------------------------------------------
// Ticket form
// ---------------------------------------------------------------------------

/**
 * Returns the wording of the ticket form for one kind of ticket.
 *
 * @param string $type
 *   The ticket type. Every type but milestone and discussion is a "ticket".
 *
 * @return array
 *   Labels, keyed by where they are used.
 */
function _drop_tickets_form_labels($type) {
  switch ($type) {
    case 'milestone':
      return array(
        'title' => t('Milestone name'),
        'body' => t('What does done look like?'),
        'assignee' => t('Owner'),
        'assignee_help' => t('Who makes sure this milestone is reached.'),
        'due' => t('Target date'),
        'add' => t('Add milestone'),
        'update' => t('Update milestone'),
        'watchers' => t('These people will be added as watchers and notified when the milestone is created.'),
        'silence' => t('Uncheck to post to the shared Slack channel for this milestone.'),
        'goal' => t('Link this milestone to a strategic goal.'),
      );

    case 'discussion':
      return array(
        'title' => t('Topic'),
        'body' => t('What do we need to decide?'),
        'assignee' => t('Facilitator'),
        'assignee_help' => t('Who is facilitating this discussion.'),
        'due' => t('Decision by'),
        'add' => t('Add discussion'),
        'update' => t('Update discussion'),
        'watchers' => t('These people will be added as watchers and notified when the discussion is created.'),
        'silence' => t('Uncheck to post to the shared Slack channel for this discussion.'),
        'goal' => t('Link this discussion to a strategic goal.'),
      );
  }
  return array(
    'title' => t('Title'),
    'body' => t('Description'),
    'assignee' => t('Assignee'),
    'assignee_help' => t('Who needs to act on this right now.'),
    'due' => t('Due date'),
    'add' => t('Add ticket'),
    'update' => t('Update ticket'),
    'watchers' => t('These people will be added as watchers and notified when the ticket is created.'),
    'silence' => t('Uncheck to post to the shared Slack channel for this ticket.'),
    'goal' => t('Link this ticket to a strategic goal.'),
  );
}

/**
 * Form: add or edit a ticket, milestone or discussion.
 *
 * @param DropTicket|null $ticket
 *   The ticket to edit, or NULL to add one.
 * @param string|null $kind
 *   When adding: 'milestone' or 'discussion' for that form, else NULL.
 */
function drop_tickets_ticket_form($form, &$form_state, $ticket = NULL, $kind = NULL) {
  global $user;

  $is_edit = !empty($ticket);

  // Store the entity on the form for use in validate/submit.
  if (!$is_edit) {
    $ticket = entity_create('drop_ticket', array());
  }
  $form['#ticket'] = $ticket;

  // Milestones and discussions have a fixed type and their own wording. The
  // fields that don't apply to them are hidden with #access, not left out, so
  // saving keeps any value an existing one has.
  $form_type = $is_edit ? $ticket->type : $kind;
  $is_milestone = $form_type === 'milestone';
  $is_discussion = $form_type === 'discussion';
  $is_work = !$is_milestone && !$is_discussion;
  $labels = _drop_tickets_form_labels($form_type);

  // Keep the return location through form rebuilds, including file uploads.
  if ($is_edit && !array_key_exists('ticket_report', $form_state)) {
    $form_state['ticket_report'] = drop_tickets_ticket_report_return();
  }
  $ticket_link_options = drop_tickets_ticket_report_link_options($form_state['ticket_report'] ?? NULL);

  $form['#attached']['css'][] = backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.css';

  if ($is_edit) {
    backdrop_set_breadcrumb(array(
      l(t('Home'), '<front>'),
      l(t('Drop Suite'), 'drop'),
      l(t('Tickets'), 'drop/tickets'),
      l(drop_tickets_ticket_label($ticket) . ': ' . check_plain($ticket->title), 'drop/tickets/' . $ticket->tid, $ticket_link_options),
    ));
  }
  else {
    backdrop_set_breadcrumb(array(
      l(t('Home'), '<front>'),
      l(t('Drop Suite'), 'drop'),
      l(t('Tickets'), 'drop/tickets'),
    ));
  }

  // Per-user last-used project (persists across devices via state API).
  $last_pid = state_get('drop_tickets_last_pid_' . $user->uid, NULL);

  // Two-column layout: main (left) and sidebar (right).
  $form['layout'] = array(
    '#type' => 'container',
    '#attributes' => array('class' => array('drop-form-layout', 'drop-tickets-form-layout')),
    '#weight' => -20,
  );
  $form['layout']['main'] = array(
    '#type' => 'container',
    '#attributes' => array('class' => array('drop-form-main', 'drop-tickets-form-main')),
  );
  $form['layout']['sidebar'] = array(
    '#type' => 'container',
    '#attributes' => array('class' => array('drop-form-sidebar', 'drop-tickets-form-sidebar')),
  );

  $form['layout']['main']['title'] = array(
    '#type'          => 'textfield',
    '#title'         => $labels['title'],
    '#default_value' => $is_edit ? $ticket->title : '',
    '#required'      => TRUE,
    '#maxlength'     => 255,
    '#weight'        => -20,
  );

  // With the rich text trial on, new tickets (and tickets already saved in the
  // rich format) use the same editor as comments: TinyMCE with @mention list
  // and screenshot paste. The old @mention script can't attach to CKEditor.
  $rich_body = drop_tickets_rich_comments_enabled()
    && (!$is_edit || $ticket->body_format === 'drop_comment_rich')
    && ($rich_format = filter_format_load('drop_comment_rich'))
    && filter_access($rich_format);

  $form['layout']['main']['body'] = array(
    '#type'          => 'text_format',
    '#title'         => $labels['body'],
    '#default_value' => $is_edit ? $ticket->body : '',
    '#format'        => $rich_body ? 'drop_comment_rich' : ($is_edit ? $ticket->body_format : NULL),
    '#rows'          => 10,
    '#weight'        => -19,
    '#description'   => module_exists('mentions') ? t('Type @username to mention a colleague.') : '',
    '#after_build'   => array('_drop_tickets_ticket_body_tag_textarea'),
  );
  if ($rich_body) {
    $form['layout']['main']['body']['#allowed_formats'] = array('drop_comment_rich');
    $form['layout']['main']['body']['#after_build'] = array('_drop_tickets_comment_hide_format_options');
  }

  // Attach our mentions JS to the ticket form (plain and CKEditor boxes only;
  // the rich editor has its own @mention plugin). We can't rely on contrib's
  // mentions_process_text_format() auto-attach because it only fires when
  // the text_format's format selector has #options containing a
  // filter_mentions format — a condition that doesn't hold on every render
  // path of this form.
  if (!$rich_body && module_exists('mentions')) {
    $mentions_path = backdrop_get_path('module', 'mentions');
    $form['#attached']['css'][] = $mentions_path . '/textcomplete/dist/jquery.textcomplete.css';
    $form['#attached']['js'][]  = $mentions_path . '/textcomplete/dist/jquery.textcomplete.min.js';
    $form['#attached']['js'][]  = backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.mentions.js';
  }

  if ($is_work) {
    $type_options = drop_tickets_work_type_options();
    $default_type = config_get('drop_tickets.settings', 'default_type');
    if (!isset($type_options[$default_type])) {
      $default_type = 'task';
    }
    $form['layout']['sidebar']['type'] = array(
      '#type'          => 'select',
      '#title'         => t('Type'),
      '#options'       => $type_options,
      '#default_value' => $is_edit ? $ticket->type : $default_type,
      '#required'      => TRUE,
      '#weight'        => -18,
      '#attributes'    => array('class' => array('drop-tickets-type-select')),
    );
  }
  else {
    $form['layout']['sidebar']['type'] = array(
      '#type'  => 'value',
      '#value' => $form_type,
    );
  }

  // Active projects, as one flat alphabetical list: the standard Drop Suite
  // project list (see the style guide, "Project lists").
  $pid_options = drop_suite_project_options();

  // Determine default pid: explicit edit value, URL param, or last used.
  if ($is_edit) {
    $default_pid = $ticket->pid ?: NULL;
  }
  elseif (!empty($_GET['pid'])) {
    $default_pid = (int) $_GET['pid'];
  }
  else {
    // Many discussions are not about one project, so none is filled in.
    $default_pid = $is_discussion ? NULL : $last_pid;
  }

  $form['layout']['sidebar']['pid'] = array(
    '#type'          => 'select',
    '#title'         => t('Project'),
    '#options'       => $pid_options,
    '#empty_option'  => t('— Select project —'),
    '#required'      => FALSE,
    '#default_value' => $default_pid,
    '#weight'        => -17,
    '#attributes'    => array('class' => array('drop-tickets-project-select')),
    // Searchable dropdown from the Select2 module, if enabled. Without it
    // this property is ignored and the native select is used. A search box
    // always shows, however few projects there are.
    '#select2'       => function_exists('drop_suite_select2') ? drop_suite_select2('wide') : array('minimumResultsForSearch' => 0),
  );

  $form['layout']['sidebar']['priority'] = array(
    '#type'          => 'select',
    '#title'         => t('Priority'),
    '#options'       => array_reverse(drop_suite_priority_labels(), TRUE),
    '#default_value' => $is_edit ? $ticket->priority : 2,
    '#weight'        => -16,
    '#access'        => $is_work,
  );

  if ($is_discussion) {
    $status_options = drop_tickets_discussion_status_options();
    $status_default = $is_edit ? $ticket->status : 'disc_open';
  }
  else {
    $status_options = drop_tickets_status_options();
    if (!drop_tickets_done_access($ticket)) {
      unset($status_options['done']);
    }
    if (!drop_tickets_close_access($ticket)) {
      unset($status_options['closed']);
    }
    if ($is_edit) {
      $status_default = $ticket->status;
    }
    else {
      $status_default = config_get('drop_tickets.settings', 'default_status') ?: 'open';
      // Defensive: configured default may have been removed from the
      // status list. Fall back to 'open' if so.
      if (!isset($status_options[$status_default])) {
        $status_default = isset($status_options['open']) ? 'open' : key($status_options);
      }
    }
  }
  $form['layout']['sidebar']['status'] = array(
    '#type'          => 'select',
    '#title'         => t('Status'),
    '#options'       => $status_options,
    '#default_value' => $status_default,
    '#weight'        => -15,
    // A new milestone or discussion has just started.
    '#access'        => $is_work || $is_edit,
  );

  $team_options = drop_tickets_assignee_options();

  // Owner field hidden from UI.

  // Assignee options: special modes first (Anyone, On Hold), then people.
  $assignee_options = array(
    'team'    => t('— Anyone —'),
    'on_hold' => t('— On Hold —'),
  ) + $team_options;

  // Determine current assignee select value.
  if ($is_edit) {
    if ($ticket->assignee_mode === 'team') {
      $default_assignee = 'team';
    }
    elseif ($ticket->assignee_mode === 'on_hold') {
      $default_assignee = 'on_hold';
    }
    else {
      $default_assignee = $ticket->assignee_uid;
    }
  }
  else {
    $default_assignee = (string) config_get('drop_tickets.settings', 'default_assignee');
    // Defensive: if a stored uid no longer maps to a current team member,
    // fall back to Unassigned rather than leave an out-of-range selection.
    if ($default_assignee !== '' && $default_assignee !== 'team' && $default_assignee !== 'on_hold'
        && !isset($assignee_options[$default_assignee])) {
      $default_assignee = '';
    }
  }

  $form['layout']['sidebar']['assignee_uid'] = array(
    '#type'          => 'select',
    '#title'         => $labels['assignee'],
    '#description'   => $labels['assignee_help'],
    '#options'       => $assignee_options,
    '#empty_option'  => t('— Unassigned —'),
    '#default_value' => $default_assignee,
    '#weight'        => -14,
  );

  if ($is_edit) {
    $due_timestamp = $ticket->due_date;
  }
  else {
    // A week to decide, unless the person changes or clears it.
    $due_timestamp = $is_discussion ? strtotime('+7 days 00:00:00') : NULL;
  }
  $form['layout']['sidebar']['due_date'] = array(
    '#type'          => 'textfield',
    '#title'         => $labels['due'],
    '#default_value' => $due_timestamp ? format_date($due_timestamp, 'custom', 'Y-m-d') : '',
    '#size'          => 12,
    '#maxlength'     => 10,
    '#description'   => t('YYYY-MM-DD format, optional.'),
    '#attributes'    => array('class' => array('drop-tickets-datepicker')),
    '#weight'        => -13,
  );

  // Parent ticket autocomplete.
  $parent_default = '';
  if (!$is_edit && !empty($_GET['parent_tid']) && is_numeric($_GET['parent_tid'])) {
    $pre_parent = entity_load('drop_ticket', array((int) $_GET['parent_tid']));
    $pre_parent = $pre_parent ? reset($pre_parent) : NULL;
    if ($pre_parent && !drop_tickets_ticket_hidden($pre_parent)) {
      $pre_proj_load = !empty($pre_parent->pid) ? entity_load('drop_project', array($pre_parent->pid)) : array();
      $pre_proj      = $pre_proj_load ? reset($pre_proj_load) : NULL;
      $pre_label  = drop_tickets_ticket_label($pre_parent, $pre_proj);
      $parent_default = $pre_label . ': ' . $pre_parent->title . ' [' . $pre_parent->tid . ']';
    }
  }
  if ($is_edit && !empty($ticket->parent_tid)) {
    $parent_load = entity_load('drop_ticket', array($ticket->parent_tid));
    $parent      = $parent_load ? reset($parent_load) : NULL;
    if ($parent && drop_tickets_ticket_hidden($parent)) {
      // Keep the link, but don't show the title of a ticket this person can't
      // see. Saving without changing the field keeps the parent.
      $parent_default = t('A ticket you cannot see') . ' [' . $parent->tid . ']';
    }
    elseif ($parent) {
      $parent_proj_load = !empty($parent->pid) ? entity_load('drop_project', array($parent->pid)) : array();
      $parent_project   = $parent_proj_load ? reset($parent_proj_load) : NULL;
      $parent_label   = drop_tickets_ticket_label($parent, $parent_project);
      $parent_default = $parent_label . ': ' . $parent->title . ' [' . $parent->tid . ']';
    }
  }
  $form['layout']['sidebar']['parent_tid'] = array(
    '#type'              => 'textfield',
    '#title'             => t('Parent ticket'),
    '#default_value'     => $parent_default,
    '#description'       => t('Optional. Makes this a sub-ticket. Type a ticket ID or title to search.'),
    // When editing, leave this ticket and its own subtasks out of the
    // suggestions: neither can be its parent.
    '#autocomplete_path' => $is_edit ? 'drop/tickets/' . $ticket->tid . '/parent-autocomplete' : 'drop/tickets/autocomplete',
    '#maxlength'         => 300,
    '#weight'            => -12,
    '#access'            => !$is_milestone,
  );

  // Goal link — only shown when drop_strategic is enabled.
  if (module_exists('drop_strategic')) {
    $goal_options = array(0 => t('— No goal —'));
    // Other people's personal goals are left out (drop_strategic's query tag).
    $goals = db_select('drop_strategic_goal', 'g')
      ->fields('g', array('gid', 'title', 'type'))
      ->condition('g.status', 'active')
      ->addTag('drop_strategic_goal_access')
      ->orderBy('g.type')
      ->orderBy('g.title')
      ->execute()->fetchAll();
    foreach ($goals as $g) {
      $type_label = $g->type === 'team' ? t('Organisation') : t('Personal');
      $goal_options[$g->gid] = '[' . $type_label . '] ' . $g->title;
    }
    // Keep a link the person can't see, so saving the ticket doesn't drop it,
    // without showing the goal's title.
    if ($is_edit && !empty($ticket->goal_id) && !isset($goal_options[$ticket->goal_id])) {
      $goal_options[$ticket->goal_id] = t("[Personal] Someone else's goal");
    }
    $form['layout']['sidebar']['goal_id'] = array(
      '#type'          => 'select',
      '#title'         => t('Goal'),
      '#options'       => $goal_options,
      '#default_value' => ($is_edit && !empty($ticket->goal_id)) ? $ticket->goal_id : 0,
      '#description'   => $labels['goal'],
      '#weight'        => -11,
    );
  }

  $form['layout']['sidebar']['external_link'] = array(
    '#type'          => 'textfield',
    '#title'         => t('External link'),
    '#default_value' => ($is_edit && !empty($ticket->external_link)) ? $ticket->external_link : '',
    '#maxlength'     => 512,
    '#description'   => t('Optional URL, e.g. a link to the original issue in another tracker.'),
    '#weight'        => -10,
    '#access'        => $is_work,
  );

  $form['#attached']['js'][] = 'core/misc/ui/jquery.ui.datepicker.min.js';
  $form['#attached']['css'][] = 'core/misc/ui/jquery.ui.core.css';
  $form['#attached']['css'][] = 'core/misc/ui/jquery.ui.theme.css';
  $form['#attached']['js'][]  = backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.js';

  if ($is_edit) {
    $form['tid'] = array('#type' => 'hidden', '#value' => $ticket->tid);
  }

  // On create, show Slack silence option if a webhook is configured.
  // Default is driven by a site setting (slack_silence_default_on_create)
  // so admins can decide whether new tickets default-to-quiet or
  // default-to-noisy. Most teams want quiet — the queue exists to track
  // work, not to ping Slack for every new row.
  if (!$is_edit && config_get('drop_tickets.settings', 'slack_webhook_url')) {
    $silence_default = config_get('drop_tickets.settings', 'slack_silence_default_on_create');
    // Treat unset as 1 (quiet by default) — matches the desired first-run
    // behaviour on new sites.
    if ($silence_default === NULL) {
      $silence_default = 1;
    }
    $form['layout']['main']['silence_slack'] = array(
      '#type'          => 'checkbox',
      '#title'         => t('Silence Slack notification'),
      '#default_value' => (int) $silence_default,
      '#weight'        => 24,
      '#description'   => $labels['silence'],
    );
  }

  // On create, show watcher checkboxes pre-populated from config.
  if (!$is_edit) {
    $team            = drop_tickets_assignee_options();
    $saved_defaults  = config_get('drop_tickets.settings', 'default_watchers');
    $default_uids    = ($saved_defaults !== NULL) ? $saved_defaults : array_keys($team);
    $form['layout']['main']['watchers'] = array(
      '#type'        => 'fieldset',
      '#title'       => t('Notify'),
      '#description' => $labels['watchers'],
      '#collapsible' => FALSE,
      '#weight'      => 25,
    );
    $form['layout']['main']['watchers']['watcher_uids'] = array(
      '#type'          => 'checkboxes',
      '#options'       => $team,
      '#default_value' => $default_uids,
    );
  }

  // Attach any Field API fields defined for this entity.
  field_attach_form('drop_ticket', $ticket, $form, $form_state);

  // Discussions are kept off the boards.
  if ($is_discussion && isset($form['field_drop_board'])) {
    $form['field_drop_board']['#access'] = FALSE;
  }

  // Move non-AJAX Field API fields into the main column directly.
  // Note: field_ticket_files uses an AJAX upload widget whose callback
  // resolves the element by its original #array_parents. Moving it in an
  // after_build breaks that resolution, so we leave it at the top level and
  // use #weight to position it visually within the layout.
  $move_fields = array('field_drop_tags', 'field_drop_board');
  foreach ($move_fields as $field_name) {
    if (isset($form[$field_name])) {
      $form['layout']['main'][$field_name] = $form[$field_name];
      unset($form[$field_name]);
    }
  }
  // Documents (links) come first below the layout, then file attachments.
  // Like the file field, this multi-value field adds items by AJAX, so it
  // stays at form root and is positioned with #weight only.
  if (isset($form['field_drop_documents'])) {
    $form['field_drop_documents']['#weight'] = -19;
  }

  // The file field stays at form root for AJAX compatibility but is weighted
  // to render after the main layout.
  if (isset($form['field_ticket_files'])) {
    $form['field_ticket_files']['#weight'] = -18;
    // Attachments are private files. Without a private files folder the
    // upload widget only produces PHP warnings, so leave it out (saved
    // attachments are kept) and tell administrators how to turn it on.
    if (!drop_tickets_private_files_available()) {
      unset($form['field_ticket_files']);
      if (user_access('administer site configuration')) {
        $form['files_unavailable'] = array(
          '#markup' => '<p class="drop-tickets-files-unavailable">' . t('File attachments are off because this site has no private files folder. Set one on the <a href="@url">File system</a> page.', array('@url' => url('admin/config/media/file-system'))) . '</p>',
          '#weight' => -18,
        );
      }
    }
  }

  $form['actions'] = array('#type' => 'actions', '#weight' => 99);
  $form['actions']['submit'] = array(
    '#type'  => 'submit',
    '#value' => $is_edit ? $labels['update'] : $labels['add'],
  );
  // Back to where the person started (?destination=), else the ticket (with
  // its list) or the ticket list.
  $form['actions']['cancel'] = drop_suite_cancel_link(
    $is_edit ? 'drop/tickets/' . $ticket->tid : 'drop/tickets',
    isset($ticket_link_options['query']) ? $ticket_link_options['query'] : array()
  );

  return $form;
}

/**
 * After-build callback (legacy, no longer registered).
 *
 * Field API fields are now moved directly after field_attach_form() in the
 * form builder, except for field_ticket_files which stays at form root for
 * AJAX upload compatibility.
 */

/**
 * #after_build callback: tag the text_format inner textarea with the
 * drop-tickets-comment-body class so drop_tickets.mentions.js picks it up.
 * Class goes on #attributes of the inner textarea, not the wrapper, which
 * is why we need a late hook instead of a direct #attributes set.
 */
function _drop_tickets_ticket_body_tag_textarea($element, &$form_state) {
  if (isset($element['value']) && isset($element['value']['#attributes']['class'])) {
    $element['value']['#attributes']['class'][] = 'drop-tickets-comment-body';
  }
  elseif (isset($element['value'])) {
    $element['value']['#attributes']['class'] = array('drop-tickets-comment-body');
  }
  return $element;
}

/**
 * Validation handler for drop_tickets_ticket_form().
 */
function drop_tickets_ticket_form_validate($form, &$form_state) {
  $due = trim($form_state['values']['due_date']);
  if ($due && !preg_match('/^\d{4}-\d{2}-\d{2}$/', $due)) {
    form_set_error('due_date', t('!name must be in YYYY-MM-DD format.', array('!name' => $form['layout']['sidebar']['due_date']['#title'])));
  }

  // Validate and resolve the parent ticket autocomplete value.
  $parent_raw = trim($form_state['values']['parent_tid']);
  if ($parent_raw !== '') {
    $parent_tid = 0;
    if (preg_match('/\[(\d+)\]$/', $parent_raw, $m)) {
      $parent_tid = (int) $m[1];
    }
    $parent_check = $parent_tid ? entity_load('drop_ticket', array($parent_tid)) : array();
    // A ticket hidden from this person can't be chosen, typed in or not. The
    // one they already have as parent stays, so saving doesn't drop it.
    if ($parent_check && drop_tickets_ticket_hidden(reset($parent_check))) {
      $current_parent = 0;
      if (!empty($form_state['values']['tid'])) {
        $edited = entity_load('drop_ticket', array((int) $form_state['values']['tid']));
        $edited = $edited ? reset($edited) : NULL;
        $current_parent = $edited ? (int) $edited->parent_tid : 0;
      }
      if ($parent_tid !== $current_parent) {
        $parent_check = array();
      }
    }
    if (!$parent_tid || !$parent_check) {
      form_set_error('parent_tid', t('Parent ticket not found. Select a suggestion from the list.'));
    }
    elseif (!empty($form_state['values']['tid']) && $parent_tid === (int) $form_state['values']['tid']) {
      form_set_error('parent_tid', t('A ticket cannot be its own parent. Choose a different ticket, or leave Parent ticket empty.'));
    }
    elseif (!empty($form_state['values']['tid']) && in_array($parent_tid, drop_tickets_descendant_tids((int) $form_state['values']['tid']), TRUE)) {
      $parent_ticket = reset($parent_check);
      form_set_error('parent_tid', t('%ticket is a subtask of this ticket, so it cannot also be its parent. Choose a different ticket, or leave Parent ticket empty.', array('%ticket' => drop_tickets_ticket_label($parent_ticket) . ': ' . $parent_ticket->title)));
    }
    else {
      // Store resolved tid for the submit handler.
      $form_state['values']['parent_tid_resolved'] = $parent_tid;
    }
  }
  else {
    $form_state['values']['parent_tid_resolved'] = 0;
  }

  field_attach_form_validate('drop_ticket', $form['#ticket'], $form, $form_state);
}

/**
 * Submit handler for drop_tickets_ticket_form().
 */
function drop_tickets_ticket_form_submit($form, &$form_state) {
  $values = $form_state['values'];

  if (!empty($values['tid'])) {
    $tickets = entity_load('drop_ticket', array($values['tid']));
    $ticket  = $tickets ? reset($tickets) : new DropTicket();
  }
  else {
    $ticket = new DropTicket();
  }

  $old_pid = isset($ticket->pid) ? (int) $ticket->pid : 0;
  $ticket->pid = (int) $values['pid'];

  // Remember last-used project per user (across devices).
  if ($ticket->pid && $values['type'] !== 'discussion') {
    global $user;
    state_set('drop_tickets_last_pid_' . $user->uid, $ticket->pid);
  }
  $ticket->title       = trim($values['title']);
  $ticket->body        = $values['body']['value'];
  $ticket->body_format = $values['body']['format'];
  $ticket->type        = $values['type'];
  $ticket->priority    = (int) $values['priority'];
  $ticket->owner_uid   = !empty($values['owner_uid']) ? (int) $values['owner_uid'] : NULL;

  // Parse combined assignee select: 'team', 'on_hold', or a numeric UID.
  $assignee_val = $values['assignee_uid'];
  if ($assignee_val === 'team') {
    $ticket->assignee_uid  = NULL;
    $ticket->assignee_mode = 'team';
  }
  elseif ($assignee_val === 'on_hold') {
    $ticket->assignee_uid  = NULL;
    $ticket->assignee_mode = 'on_hold';
  }
  else {
    $ticket->assignee_uid  = !empty($assignee_val) ? (int) $assignee_val : NULL;
    $ticket->assignee_mode = 'user';
  }

  $due = trim($values['due_date']);
  $ticket->due_date = $due ? strtotime($due . ' 00:00:00') : NULL;

  $external_link = trim($values['external_link']);
  $ticket->external_link = $external_link !== '' ? $external_link : NULL;

  $ticket->parent_tid = isset($values['parent_tid_resolved']) ? (int) $values['parent_tid_resolved'] : 0;
  $ticket->goal_id    = isset($values['goal_id']) ? (int) $values['goal_id'] : 0;

  if (isset($values['status'])) {
    $ticket->status = $values['status'];
  }

  $is_new = empty($values['tid']);

  field_attach_submit('drop_ticket', $ticket, $form, $form_state);

  // Store the silence flag so hook_entity_insert() can read it.
  $silence = &backdrop_static('drop_tickets_silence_slack', FALSE);
  $silence = !empty($values['silence_slack']);

  $ticket->save();

  // On create: save watchers and notify them.
  if ($is_new && isset($values['watcher_uids'])) {
    global $user;
    $selected = array_keys(array_filter($values['watcher_uids']));
    foreach ($selected as $uid) {
      db_merge('drop_ticket_watcher')
        ->key(array('tid' => $ticket->tid, 'uid' => (int) $uid))
        ->fields(array('tid' => $ticket->tid, 'uid' => (int) $uid))
        ->execute();
      if ($uid != $user->uid) {
        drop_tickets_notify_create((int) $uid, $ticket->tid, NULL, 'created', $user->uid);
      }
    }
  }

  // On create: notify any @mentioned team members and add them as watchers.
  // Mirrors the comment submit handler. Edit-time mentions are intentionally
  // out of scope: mentions are sent when a ticket is created.
  if ($is_new && !empty($ticket->body)) {
    global $user;
    drop_tickets_notify_report($ticket->body, $ticket->tid, NULL, $user->uid);
  }

  // Say so when the assignee (or, after a move, a watcher) can't see it.
  drop_tickets_warn_blind_people($ticket, !$is_new && $old_pid !== (int) $ticket->pid);

  $report = $form_state['ticket_report'] ?? NULL;
  $ticket_path = 'drop/tickets/' . $ticket->tid;
  $ticket_link = l(drop_tickets_ticket_label($ticket), $ticket_path, drop_tickets_ticket_report_link_options($report));
  if ($ticket->type === 'milestone') {
    backdrop_set_message(t('Milestone !link saved.', array('!link' => $ticket_link)));
  }
  elseif ($ticket->type === 'discussion') {
    // The default ticket list leaves discussions out, so say where to find a
    // new one.
    if ($is_new) {
      backdrop_set_message(t('Discussion !link saved. Find it with the other discussions under !discussions.', array(
        '!link' => $ticket_link,
        '!discussions' => l(t('Discussions'), 'drop/tickets', array('query' => array('type' => 'discussion'))),
      )));
    }
    else {
      backdrop_set_message(t('Discussion !link saved.', array('!link' => $ticket_link)));
    }
  }
  else {
    backdrop_set_message(t('Ticket !link saved.', array('!link' => $ticket_link)));
  }
  $form_state['redirect'] = $report ? array($report['path'], array('query' => $report['query'])) : $ticket_path;
}

// ---------------------------------------------------------------------------
// Ticket delete form
// ---------------------------------------------------------------------------

/**
 * Form: confirm deletion of a ticket.
 */
function drop_tickets_ticket_delete_form($form, &$form_state, DropTicket $ticket) {
  $form['#ticket'] = $ticket;
  $form_state['ticket_report'] = drop_tickets_ticket_report_return();
  $cancel = array('path' => 'drop/tickets/' . $ticket->tid) + drop_tickets_ticket_report_link_options($form_state['ticket_report']);
  return confirm_form(
    $form,
    t('Delete ticket %label?', array('%label' => drop_tickets_ticket_label($ticket))),
    $cancel,
    t('All comments on this ticket will also be deleted. This action cannot be undone.'),
    t('Delete'),
    t('Cancel')
  );
}

/**
 * Submit handler for drop_tickets_ticket_delete_form().
 */
function drop_tickets_ticket_delete_form_submit($form, &$form_state) {
  $ticket = $form['#ticket'];

  $transaction = db_transaction();
  try {
    // Serialize deletion with a merge before identifying comments to delete.
    $exists = db_select('drop_ticket', 't')->fields('t', array('tid'))
      ->condition('tid', $ticket->tid)->forUpdate()->execute()->fetchField();
    if (!$exists) {
      $form_state['redirect'] = 'drop/tickets';
      return;
    }
    $tcids = db_select('drop_ticket_comment', 'c')->fields('c', array('tcid'))
      ->condition('c.tid', $ticket->tid)->execute()->fetchCol();
    if ($tcids) {
      entity_delete_multiple('drop_ticket_comment', $tcids);
    }
    db_delete('drop_ticket_relationship')
      ->condition(db_or()->condition('tid_a', $ticket->tid)->condition('tid_b', $ticket->tid))
      ->execute();
    $ticket->delete();
  }
  catch (Throwable $e) {
    $transaction->rollback();
    throw $e;
  }
  unset($transaction);
  backdrop_set_message(t('Ticket deleted.'));
  $report = $form_state['ticket_report'] ?? NULL;
  $form_state['redirect'] = $report ? array($report['path'], array('query' => $report['query'])) : 'drop/tickets';
}

// ---------------------------------------------------------------------------
// Relate / unrelate forms
// ---------------------------------------------------------------------------

/**
 * Selects the destination and confirms the contents of a ticket merge.
 */
function drop_tickets_ticket_merge_form($form, &$form_state, DropTicket $ticket) {
  $form['#ticket'] = $ticket;
  $cancel = 'drop/tickets/' . $ticket->tid;
  if (!empty($form_state['storage']['merge_destination'])) {
    $destination = drop_ticket_load($form_state['storage']['merge_destination']);
    if ($destination && drop_tickets_ticket_access('update', $destination)) {
      $comment_count = db_select('drop_ticket_comment', 'c')
        ->condition('tid', $ticket->tid)
        ->countQuery()->execute()->fetchField();
      $form = confirm_form(
        $form,
        t('Merge %source into %destination?', array('%source' => $ticket->title, '%destination' => $destination->title)),
        $cancel,
        format_plural($comment_count, '1 existing comment will move with its author and date.', '@count existing comments will move separately with their authors and dates.')
          . ' ' . t('The original description will become a separate comment if it has text. Attachments will be copied. The destination keeps its settings. The original ticket will be marked as merged and will link to the destination. An administrator or project manager can delete it later.'),
        t('Merge tickets')
      );
      $form['#submit'][] = 'drop_tickets_ticket_merge_form_submit';
      return $form;
    }
    unset($form_state['storage']['merge_destination']);
    backdrop_set_message(t('The destination ticket is no longer available. Choose another ticket.'), 'warning');
  }

  $form['ticket_ref'] = array(
    '#type' => 'textfield',
    '#title' => t('Destination ticket'),
    '#description' => t('Start typing a ticket number or title.'),
    '#autocomplete_path' => 'drop/tickets/' . $ticket->tid . '/autocomplete',
    // The selected value includes the ticket number, 255-character title, and ID.
    '#maxlength' => 300,
    '#required' => TRUE,
  );
  $form['actions'] = array('#type' => 'actions');
  $form['actions']['submit'] = array('#type' => 'submit', '#value' => t('Review merge'));
  $form['actions']['cancel'] = drop_suite_cancel_link($cancel, drop_tickets_ticket_report_link_options(drop_tickets_ticket_report_return())['query'] ?? array());
  $form['#validate'][] = 'drop_tickets_ticket_merge_destination_validate';
  $form['#submit'][] = 'drop_tickets_ticket_merge_review_submit';
  return $form;
}

/**
 * Validates the autocomplete value before displaying the confirmation.
 */
function drop_tickets_ticket_merge_destination_validate($form, &$form_state) {
  $reference = trim($form_state['values']['ticket_ref']);
  $destination = preg_match('/\[(\d+)\]$/D', $reference, $match) ? drop_ticket_load((int) $match[1]) : FALSE;
  if (!$destination || $destination->tid == $form['#ticket']->tid || !drop_tickets_ticket_access('update', $destination)) {
    form_set_error('ticket_ref', t('Select another ticket that is available for merging.'));
    return;
  }
  $form_state['values']['merge_destination'] = (int) $destination->tid;
}

/**
 * Rebuilds the form with the merge confirmation.
 */
function drop_tickets_ticket_merge_review_submit($form, &$form_state) {
  $form_state['storage']['merge_destination'] = $form_state['values']['merge_destination'];
  $form_state['rebuild'] = TRUE;
}

/**
 * Applies the merge once both tickets have been reviewed.
 */
function drop_tickets_ticket_merge_form_submit($form, &$form_state) {
  $source_tid = (int) $form['#ticket']->tid;
  $destination_tid = (int) $form_state['storage']['merge_destination'];
  $form_state['redirect'] = 'drop/tickets/' . $source_tid;
  if (drop_tickets_ticket_merge($source_tid, $destination_tid)) {
    $form_state['redirect'] = 'drop/tickets/' . $destination_tid;
    backdrop_set_message(t('Ticket merged into !ticket.', array(
      '!ticket' => l(drop_tickets_ticket_label(drop_ticket_load($destination_tid)), $form_state['redirect']),
    )));
  }
  else {
    backdrop_set_message(t('The tickets are no longer available for merging.'), 'warning');
  }
}

/**
 * Moves a duplicate's conversation into another ticket and keeps its record.
 */
function drop_tickets_ticket_merge($source_tid, $destination_tid) {
  global $user;
  if ($source_tid === $destination_tid || !db_field_exists('drop_ticket', 'merged_into_tid')) {
    return FALSE;
  }

  $transaction = db_transaction();
  try {
    // Lock both records in a consistent order before rechecking eligibility.
    $locked = db_select('drop_ticket', 't')
      ->fields('t', array('tid'))
      ->condition('tid', array($source_tid, $destination_tid), 'IN')
      ->orderBy('tid')
      ->forUpdate()
      ->execute()->fetchCol();
    if (count($locked) !== 2) {
      return FALSE;
    }
    $source = entity_load_unchanged('drop_ticket', $source_tid);
    $destination = entity_load_unchanged('drop_ticket', $destination_tid);
    if (!$source || !$destination || !drop_tickets_ticket_merge_access($source) || !drop_tickets_ticket_access('update', $destination)) {
      return FALSE;
    }

    if (trim($source->body) !== '') {
      // Keep the original reporter, including user 0 for an inbound email.
      $description = array(
        'tid' => $destination_tid,
        'body' => $source->body,
        'body_format' => $source->body_format,
        'uid' => $source->uid,
        'created' => $source->created,
        'changed' => $source->created,
        'source' => empty($source->inbound_email) ? 'comment' : 'email_in',
      );
      $description['tcid'] = db_insert('drop_ticket_comment')->fields($description)->execute();
      drop_tickets_track_comment_inline_images((object) $description);
    }

    // Reparent the actual comments so their IDs, authors and dates survive.
    db_update('drop_ticket_comment')->fields(array('tid' => $destination_tid))
      ->condition('tid', $source_tid)->execute();
    foreach (array('drop_ticket_reaction', 'drop_notification') as $table) {
      db_update($table)->fields(array('tid' => $destination_tid))
        ->condition('tid', $source_tid)->condition('tcid', 0, '>')->execute();
    }

    // Save file references through Field API so deleting the source later
    // leaves the destination's copies available.
    $files = field_get_items('drop_ticket', $source, 'field_ticket_files');
    if ($files) {
      $language = field_language('drop_ticket', $destination, 'field_ticket_files');
      $destination_files = field_get_items('drop_ticket', $destination, 'field_ticket_files') ?: array();
      $existing_fids = array_fill_keys(array_column($destination_files, 'fid'), TRUE);
      foreach ($files as $file) {
        if (!isset($existing_fids[$file['fid']])) {
          $destination_files[] = $file;
          $existing_fids[$file['fid']] = TRUE;
        }
      }
      $destination->original = clone $destination;
      $destination->field_ticket_files[$language] = $destination_files;
      field_attach_update('drop_ticket', $destination);
    }

    // Document links move over too, skipping any the destination already has.
    $docs = field_get_items('drop_ticket', $source, 'field_drop_documents');
    if ($docs) {
      $language = field_language('drop_ticket', $destination, 'field_drop_documents');
      $destination_docs = field_get_items('drop_ticket', $destination, 'field_drop_documents') ?: array();
      $existing_urls = array_fill_keys(array_column($destination_docs, 'url'), TRUE);
      foreach ($docs as $doc) {
        if (!isset($existing_urls[$doc['url']])) {
          $destination_docs[] = $doc;
          $existing_urls[$doc['url']] = TRUE;
        }
      }
      $destination->original = clone $destination;
      $destination->field_drop_documents[$language] = $destination_docs;
      field_attach_update('drop_ticket', $destination);
    }

    db_update('drop_ticket')->fields(array(
      'merged_into_tid' => $destination_tid,
      'status' => $source->type === 'discussion' ? 'disc_concluded' : 'closed',
      'changed' => REQUEST_TIME,
    ))->condition('tid', $source_tid)->execute();
    db_update('drop_ticket')->fields(array('merged_into_tid' => $destination_tid))
      ->condition('merged_into_tid', $source_tid)->execute();
    db_update('drop_ticket')->fields(array('changed' => REQUEST_TIME))
      ->condition('tid', $destination_tid)->execute();
    if ($new_flag = drop_tickets_new_flag_tid()) {
      drop_tickets_ticket_flag_unset($source_tid, $new_flag);
    }
    drop_tickets_event_write($source_tid, $user->uid, t('merged this ticket into @destination', array('@destination' => drop_tickets_ticket_label($destination))));
    drop_tickets_event_write($destination_tid, $user->uid, t('merged @source into this ticket', array('@source' => drop_tickets_ticket_label($source))));
    entity_get_controller('drop_ticket')->resetCache();
    entity_get_controller('drop_ticket_comment')->resetCache();
    return TRUE;
  }
  catch (Throwable $e) {
    $transaction->rollback();
    throw $e;
  }
}

/**
 * Form: add a relationship between two tickets.
 */
function drop_tickets_relate_form($form, &$form_state, DropTicket $ticket) {
  $form['#ticket'] = $ticket;

  $form['ticket_ref'] = array(
    '#type'              => 'textfield',
    '#title'             => t('Ticket'),
    '#autocomplete_path' => 'drop/tickets/' . $ticket->tid . '/autocomplete',
    '#required'          => TRUE,
    '#description'       => t('Search by ticket title or number (for example, 673 or #673), then select a ticket.'),
    '#size'              => 50,
    '#maxlength'         => 300,
  );

  $form['type'] = array(
    '#type'          => 'select',
    '#title'         => t('Relationship'),
    '#options'       => drop_tickets_relationship_type_options(),
    '#default_value' => 'relates_to',
    '#required'      => TRUE,
  );

  $form['actions'] = array('#type' => 'actions');
  $form['actions']['submit'] = array(
    '#type'  => 'submit',
    '#value' => t('Add relation'),
  );
  $form['actions']['cancel'] = drop_suite_cancel_link('drop/tickets/' . $ticket->tid, drop_tickets_ticket_report_link_options(drop_tickets_ticket_report_return())['query'] ?? array());

  return $form;
}

/**
 * Validation handler for drop_tickets_relate_form().
 */
function drop_tickets_relate_form_validate($form, &$form_state) {
  $ticket = $form['#ticket'];
  $ref    = trim($form_state['values']['ticket_ref']);

  // Parse tid from "PREFIX-N: Title [tid]" format.
  if (!preg_match('/\[(\d+)\]$/', $ref, $m)) {
    form_set_error('ticket_ref', t('Please select a ticket from the autocomplete list.'));
    return;
  }

  $tid_b = (int) $m[1];

  if ($tid_b === (int) $ticket->tid) {
    form_set_error('ticket_ref', t('A ticket cannot be related to itself.'));
    return;
  }

  // Check the related ticket exists.
  $related = entity_load('drop_ticket', array($tid_b));
  if (!$related || drop_tickets_ticket_hidden(reset($related))) {
    form_set_error('ticket_ref', t('Ticket not found.'));
    return;
  }

  // Check the relationship doesn't already exist in either direction.
  $exists = db_select('drop_ticket_relationship', 'r')
    ->fields('r', array('trid'))
    ->condition(
      db_or()
        ->condition(db_and()
          ->condition('r.tid_a', $ticket->tid)
          ->condition('r.tid_b', $tid_b))
        ->condition(db_and()
          ->condition('r.tid_a', $tid_b)
          ->condition('r.tid_b', $ticket->tid))
    )
    ->execute()
    ->fetchField();

  if ($exists) {
    form_set_error('ticket_ref', t('These tickets are already related.'));
    return;
  }

  $form_state['values']['tid_b'] = $tid_b;
}

/**
 * Submit handler for drop_tickets_relate_form().
 */
function drop_tickets_relate_form_submit($form, &$form_state) {
  $ticket = $form['#ticket'];
  $tid_b  = (int) $form_state['values']['tid_b'];
  $type   = $form_state['values']['type'];

  db_insert('drop_ticket_relationship')
    ->fields(array(
      'tid_a' => $ticket->tid,
      'tid_b' => $tid_b,
      'type'  => $type,
    ))
    ->execute();

  backdrop_set_message(t('Relation added.'));
  $form_state['redirect'] = drop_tickets_ticket_page_redirect($ticket->tid);
}

/**
 * Form: confirm removal of a ticket relationship.
 */
function drop_tickets_unrelate_confirm_form($form, &$form_state, DropTicket $ticket, $trid) {
  $trid = (int) $trid;
  $row  = db_select('drop_ticket_relationship', 'r')
    ->fields('r')
    ->condition('r.trid', $trid)
    ->execute()
    ->fetchObject();

  if (!$row || ($row->tid_a != $ticket->tid && $row->tid_b != $ticket->tid)) {
    backdrop_set_message(t('Relationship not found.'), 'error');
    backdrop_goto('drop/tickets/' . $ticket->tid);
  }

  $form['#ticket'] = $ticket;
  $form['#trid']   = $trid;

  return confirm_form(
    $form,
    t('Remove this relationship?'),
    'drop/tickets/' . $ticket->tid,
    t('This action cannot be undone.'),
    t('Remove'),
    t('Cancel')
  );
}

/**
 * Submit handler for drop_tickets_unrelate_confirm_form().
 */
function drop_tickets_unrelate_confirm_form_submit($form, &$form_state) {
  $ticket = $form['#ticket'];
  db_delete('drop_ticket_relationship')
    ->condition('trid', $form['#trid'])
    ->execute();
  backdrop_set_message(t('Relationship removed.'));
  $form_state['redirect'] = drop_tickets_ticket_page_redirect($ticket->tid);
}

// ---------------------------------------------------------------------------
// Comment form
// ---------------------------------------------------------------------------

/**
 * Form: add or edit a comment.
 */
function drop_tickets_comment_form($form, &$form_state, DropTicket $ticket, $comment = NULL) {
  if ($comment && (int) $comment->tid !== (int) $ticket->tid) {
    backdrop_goto('drop/tickets/' . $comment->tid . '/comment/' . $comment->tcid . '/edit');
  }
  if (!empty($ticket->merged_into_tid)) {
    backdrop_goto('drop/tickets/' . $ticket->tid);
  }
  $is_edit = !empty($comment);

  $form['#ticket'] = $ticket;

  // Rich text (TinyMCE) when turned on in the settings. Comments written
  // before that stay plain: their line breaks only survive in the plain box.
  $rich = drop_tickets_rich_comments_enabled()
    && (!$is_edit || $comment->body_format === 'drop_comment_rich');

  if ($rich) {
    $form['body'] = array(
      '#type'            => 'text_format',
      '#title'           => $is_edit ? t('Edit comment') : t('Add comment'),
      '#default_value'   => $is_edit ? $comment->body : '',
      '#format'          => 'drop_comment_rich',
      '#allowed_formats' => array('drop_comment_rich'),
      '#required'        => TRUE,
      '#description'     => module_exists('mentions') ? t('Type @username to mention a colleague.') : '',
      '#after_build'     => array('_drop_tickets_comment_hide_format_options'),
    );
  }
  else {
    // Plain textarea so jquery.textcomplete @mention autocomplete works.
    // Format is locked to drop_comment (mentions filter, URL linking).
    $form['body'] = array(
      '#type'          => 'textarea',
      '#title'         => $is_edit ? t('Edit comment') : t('Add comment'),
      '#default_value' => $is_edit ? $comment->body : '',
      '#rows'          => 6,
      '#required'      => TRUE,
      '#attributes'    => array('class' => array('drop-tickets-comment-body')),
      '#description'   => t('Type @username to mention a colleague.'),
    );
    $form['body_format'] = array('#type' => 'hidden', '#value' => 'drop_comment');
  }

  // Attach mentions autocomplete library and behaviour (plain box only: the
  // rich editor has its own @mention plugin).
  if (!$rich && module_exists('mentions')) {
    $mentions_path = backdrop_get_path('module', 'mentions');
    $form['#attached']['css'][] = $mentions_path . '/textcomplete/dist/jquery.textcomplete.css';
    $form['#attached']['js'][]  = $mentions_path . '/textcomplete/dist/jquery.textcomplete.min.js';
    $form['#attached']['js'][]  = backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.mentions.js';
  }

  // Attach image paste handler (plain box only, as above).
  if (!$rich) {
    $form['#attached']['js'][] = backdrop_get_path('module', 'drop_tickets') . '/drop_tickets.comment-paste.js';
  }
  $form['#attached']['js'][] = array(
    'data' => array('drop_tickets' => array(
      'uploadUrl'   => url('drop/tickets/upload-image'),
      'uploadToken' => backdrop_get_token('drop_tickets_image_upload'),
    )),
    'type' => 'setting',
  );

  if ($is_edit) {
    $form['tcid'] = array('#type' => 'hidden', '#value' => $comment->tcid);
  }
  $form['tid'] = array('#type' => 'hidden', '#value' => $ticket->tid);

  // Who will hear about this comment, so people can trust watching instead of
  // @mentioning everyone.
  $form['notify_preview'] = array(
    '#markup' => drop_tickets_comment_notify_preview($ticket),
  );

  $form['actions'] = array('#type' => 'actions');
  $form['actions']['submit'] = array(
    '#type'  => 'submit',
    '#value' => $is_edit ? t('Update comment') : t('Post comment'),
  );
  $form['actions']['cancel'] = drop_suite_cancel_link('drop/tickets/' . $ticket->tid, drop_tickets_ticket_report_link_options(drop_tickets_ticket_report_return())['query'] ?? array());

  return $form;
}

/**
 * Builds the line under the comment box that says who will be notified.
 *
 * @param DropTicket $ticket
 *   The ticket being commented on.
 *
 * @return string
 *   HTML.
 */
function drop_tickets_comment_notify_preview(DropTicket $ticket) {
  global $user;
  $uids = array_diff(array_map('intval', drop_tickets_watchers_get($ticket->tid)), array((int) $user->uid));
  $hidden = drop_tickets_hidden_uids($ticket->tid, $uids);
  $notified = array();
  $blind = array();
  foreach (user_load_multiple($uids) as $account) {
    if (in_array((int) $account->uid, $hidden, TRUE)) {
      $blind[] = check_plain(user_format_name($account));
    }
    else {
      $notified[] = check_plain(user_format_name($account));
    }
  }

  if ($notified) {
    $text = t('Watchers who will be notified: !names.', array('!names' => implode(', ', $notified)));
  }
  else {
    $text = $blind ? t('No watcher will be notified.') : t('No one else is watching this ticket.');
    if (module_exists('mentions')) {
      $text .= ' ' . t('@mention someone to notify them.');
    }
  }
  $output = '<div class="drop-tickets-notify-preview">' . $text;
  if ($blind) {
    $output .= ' <span class="drop-tickets-notify-preview-blind">' . format_plural(count($blind),
      '!names is watching but can\'t see this ticket, so will not be notified.',
      '!names are watching but can\'t see this ticket, so will not be notified.',
      array('!names' => implode(', ', $blind))) . '</span>';
  }
  return $output . '</div>';
}

/**
 * #after_build callback: the comment box has one format, so hide the
 * "Formatting options" picker.
 */
function _drop_tickets_comment_hide_format_options($element, &$form_state) {
  // Keep the (hidden) format field: Backdrop only attaches the editor when it
  // finds it. Hide the visible parts only.
  if (isset($element['format'])) {
    $element['format']['#attributes']['class'][] = 'drop-tickets-format-hidden';
    foreach (array('guidelines', 'help') as $key) {
      if (isset($element['format'][$key])) {
        $element['format'][$key]['#access'] = FALSE;
      }
    }
  }
  return $element;
}

/**
 * Submit handler for drop_tickets_comment_form().
 */
function drop_tickets_comment_form_submit($form, &$form_state) {
  $values = $form_state['values'];

  if (!empty($values['tcid'])) {
    $comments = entity_load('drop_ticket_comment', array($values['tcid']));
    $comment  = $comments ? reset($comments) : new DropTicketComment();
  }
  else {
    $comment = new DropTicketComment();
  }

  $ticket = drop_ticket_load($values['tid']);
  if (!$ticket || !drop_tickets_ticket_access('update', $ticket) || (!empty($comment->tcid) && $comment->tid != $ticket->tid)) {
    backdrop_set_message(t('This ticket or comment has moved. Open the current ticket to continue.'), 'warning');
    $form_state['redirect'] = 'drop/tickets/' . (!empty($comment->tcid) ? $comment->tid : $values['tid']);
    return;
  }
  $comment->tid         = (int) $values['tid'];
  if (is_array($values['body'])) {
    // text_format: the text and the format it was written in.
    $comment->body        = $values['body']['value'];
    $comment->body_format = $values['body']['format'];
  }
  else {
    $comment->body        = $values['body'];
    $comment->body_format = $values['body_format'];
  }
  $comment->save();

  global $user;

  // Notify watchers of the new comment, then any @mentioned team members
  // (who become watchers), and tell the author who heard about it.
  $watchers = array();
  drop_tickets_notify_watchers($comment->tid, 'commented', $user->uid, $comment->tcid, $watchers);
  drop_tickets_notify_report($comment->body, $comment->tid, $comment->tcid, $user->uid, $watchers);

  backdrop_set_message(t('Comment saved.'));
  $form_state['redirect'] = drop_tickets_ticket_page_redirect($values['tid']);
}

// ---------------------------------------------------------------------------
// Comment delete form
// ---------------------------------------------------------------------------

/**
 * Form: confirm deletion of a comment.
 */
function drop_tickets_comment_delete_form($form, &$form_state, DropTicketComment $comment) {
  $form['#comment'] = $comment;
  return confirm_form(
    $form,
    t('Delete this comment?'),
    'drop/tickets/' . $comment->tid,
    t('This action cannot be undone.'),
    t('Delete'),
    t('Cancel')
  );
}

/**
 * Submit handler for drop_tickets_comment_delete_form().
 */
function drop_tickets_comment_delete_form_submit($form, &$form_state) {
  $comment = $form['#comment'];
  $tid     = $comment->tid;
  $comment->delete();
  backdrop_set_message(t('Comment deleted.'));
  $form_state['redirect'] = drop_tickets_ticket_page_redirect($tid);
}

// ---------------------------------------------------------------------------
// Watchers form
// ---------------------------------------------------------------------------

/**
 * Form: manage ticket watchers.
 */
function drop_tickets_watchers_form($form, &$form_state, DropTicket $ticket) {
  $form_state['ticket'] = $ticket;

  $team    = drop_tickets_assignee_options();
  $current = array_map('intval', drop_tickets_watchers_get($ticket->tid));

  // Offer only people who can see the ticket. Current watchers who can't
  // stay listed and marked, so they are not dropped on Update unnoticed.
  foreach (drop_tickets_hidden_uids($ticket->tid, array_keys($team)) as $uid) {
    if (in_array($uid, $current, TRUE)) {
      $team[$uid] .= ' ' . t("(can't see this ticket)");
    }
    else {
      unset($team[$uid]);
    }
  }

  $form['watcher_uids'] = array(
    '#type'          => 'checkboxes',
    '#options'       => $team,
    '#default_value' => $current,
  );

  $form['submit'] = array(
    '#type'  => 'submit',
    '#value' => t('Update'),
  );

  return $form;
}

/**
 * Submit: save watcher list.
 */
function drop_tickets_watchers_form_submit($form, &$form_state) {
  $ticket   = $form_state['ticket'];
  $selected = array_keys(array_filter($form_state['values']['watcher_uids']));

  db_delete('drop_ticket_watcher')
    ->condition('tid', $ticket->tid)
    ->execute();

  foreach ($selected as $uid) {
    db_insert('drop_ticket_watcher')
      ->fields(array('tid' => $ticket->tid, 'uid' => (int) $uid))
      ->execute();
  }

  $form_state['redirect'] = drop_tickets_ticket_page_redirect($ticket->tid);
}

// ---------------------------------------------------------------------------
// Settings form
// ---------------------------------------------------------------------------

/**
 * Form: Drop Tickets settings.
 */
function drop_tickets_settings_form($form, &$form_state) {
  $config = config('drop_tickets.settings');

  $form['#config'] = 'drop_tickets.settings';

  $form['statuses_link'] = array(
    '#markup' => '<p>' . l(t('Manage statuses and Kanban lanes'), 'drop/tickets/settings/statuses') . '</p>',
    '#weight' => -100,
  );

  // --- Defaults for new tickets ---
  $form['defaults'] = array(
    '#type'        => 'fieldset',
    '#title'       => t('Defaults for new tickets'),
    '#description' => t('These selections pre-fill the new-ticket form. Authors can still change them per ticket.'),
    '#collapsible' => TRUE,
    '#collapsed'   => TRUE,
  );
  $form['defaults']['default_type'] = array(
    '#type'          => 'select',
    '#title'         => t('Default ticket type'),
    '#options'       => drop_tickets_work_type_options(),
    '#default_value' => isset(drop_tickets_work_type_options()[$config->get('default_type')]) ? $config->get('default_type') : 'task',
  );
  $form['defaults']['default_status'] = array(
    '#type'          => 'select',
    '#title'         => t('Default status'),
    '#description'   => t('Discussion-type tickets always start at "Open" regardless of this setting.'),
    '#options'       => drop_tickets_status_options(),
    '#default_value' => $config->get('default_status') ?: 'open',
  );
  $assignee_default_options = array(
    ''        => t('— Unassigned —'),
    'team'    => t('— Anyone —'),
    'on_hold' => t('— On Hold —'),
  ) + drop_tickets_assignee_options();
  $form['defaults']['default_assignee'] = array(
    '#type'          => 'select',
    '#title'         => t('Default assignee'),
    '#description'   => t('"Anyone" leaves the ticket to whoever picks it up (anyone with the right permission); "On Hold" parks a ticket until someone picks it up.'),
    '#options'       => $assignee_default_options,
    '#default_value' => (string) $config->get('default_assignee'),
  );
  $new_flag_options = array(0 => t('— None —'));
  foreach (drop_tickets_flag_types_load() as $flag_type) {
    $new_flag_options[$flag_type->tid] = $flag_type->name;
  }
  $form['defaults']['new_flag_tid'] = array(
    '#type'          => 'select',
    '#title'         => t('Flag for new tickets that need triage'),
    '#description'   => t('New tickets with no project, or in the triage project below (including tickets from email), get this flag, so they show on the Flagged report. The flag comes off when the ticket is moved to another project.'),
    '#options'       => $new_flag_options,
    '#default_value' => (int) $config->get('new_flag_tid'),
  );
  $triage_project_options = array(0 => t('— None (only tickets with no project) —'))
    + db_select('drop_project', 'p')
      ->fields('p', array('pid', 'name'))
      ->orderBy('p.name')
      ->execute()
      ->fetchAllKeyed();
  $form['defaults']['triage_pid'] = array(
    '#type'          => 'select',
    '#title'         => t('Triage project'),
    '#description'   => t('The holding project for tickets nobody has sorted yet, such as "Unassigned". Usually the default project for inbound email.'),
    '#options'       => $triage_project_options,
    '#default_value' => (int) $config->get('triage_pid'),
  );

  // --- Notifications ---
  $form['notifications'] = array(
    '#type' => 'fieldset',
    '#title' => t('Notifications'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
  );
  $form['notifications']['notification_lifetime'] = array(
    '#type'          => 'select',
    '#title'         => t('Delete notifications after'),
    '#description'   => t('Choose "Never" to keep all notifications indefinitely.'),
    '#options'       => array(
      0   => t('Never'),
      7   => t('7 days'),
      30  => t('30 days'),
      60  => t('60 days'),
      90  => t('90 days'),
      365 => t('365 days'),
    ),
    '#default_value' => $config->get('notification_lifetime'),
  );
  $form['notifications']['email_notifications'] = array(
    '#type'          => 'checkbox',
    '#title'         => t('Email notifications'),
    '#description'   => t('Also email people their notifications: tickets assigned to them, @mentions, and activity on tickets they watch. Each person chooses every notification, a daily digest or none on their account page. Needs working site email. Reactions stay in the bell only.'),
    '#default_value' => (int) $config->get('email_notifications'),
  );
  $form['notifications']['slack_webhook_url'] = array(
    '#type'          => 'textfield',
    '#title'         => t('Slack webhook URL'),
    '#description'   => t('Posts to Slack when a new ticket is created. Leave blank to disable.'),
    '#default_value' => $config->get('slack_webhook_url'),
    '#maxlength'     => 512,
    '#placeholder'   => 'https://hooks.slack.com/services/…',
  );
  $silence_default = $config->get('slack_silence_default_on_create');
  if ($silence_default === NULL) {
    $silence_default = 1;
  }
  $form['notifications']['slack_silence_default_on_create'] = array(
    '#type'          => 'checkbox',
    '#title'         => t('Silence Slack notification by default on new tickets'),
    '#description'   => t('When checked, the "Silence Slack notification" box on the ticket add form starts pre-checked. Authors can still uncheck it to broadcast a specific ticket. Most sites want this on — the queue is for tracking work, not narrating it.'),
    '#default_value' => (int) $silence_default,
  );
  $form['notifications']['reactions_enabled'] = array(
    '#type'          => 'checkbox',
    '#title'         => t('Enable emoji reactions'),
    '#description'   => t('Reactions notify the ticket author.'),
    '#default_value' => $config->get('reactions_enabled'),
  );

  // --- Automation ---
  $form['automation'] = array(
    '#type' => 'fieldset',
    '#title' => t('Automation'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
  );

  // Build status options from config for auto-close source/target.
  $all_statuses = drop_tickets_status_options();

  $form['automation']['auto_close_from'] = array(
    '#type'          => 'select',
    '#title'         => t('Auto-close: source status'),
    '#description'   => t('Tickets in this status will be auto-closed after the period below.'),
    '#options'       => array('' => t('— Disabled —')) + $all_statuses,
    '#default_value' => $config->get('auto_close_from') ?: 'done',
  );
  $form['automation']['auto_close_to'] = array(
    '#type'          => 'select',
    '#title'         => t('Auto-close: target status'),
    '#description'   => t('Status to move tickets to when auto-closed.'),
    '#options'       => $all_statuses,
    '#default_value' => $config->get('auto_close_to') ?: 'closed',
  );
  $form['automation']['auto_close_days'] = array(
    '#type'          => 'select',
    '#title'         => t('Auto-close after'),
    '#options'       => array(
      0   => t('Never'),
      7   => t('7 days'),
      14  => t('14 days'),
      30  => t('30 days'),
      60  => t('60 days'),
      90  => t('90 days'),
      180 => t('180 days'),
    ),
    '#default_value' => $config->get('auto_close_days') ?: 0,
  );
  $form['automation']['stale_days'] = array(
    '#type'          => 'select',
    '#title'         => t('Stale ticket threshold'),
    '#description'   => t('Tickets not updated within this many days appear in the Stale report.'),
    '#options'       => array(
      1  => t('1 day'),
      3  => t('3 days'),
      7  => t('7 days'),
      14 => t('14 days'),
      20 => t('20 days'),
      30 => t('30 days'),
      60 => t('60 days'),
      90 => t('90 days'),
    ),
    '#default_value' => $config->get('stale_days'),
  );

  // --- Display ---
  $form['display'] = array(
    '#type' => 'fieldset',
    '#title' => t('Display'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
  );
  $form['display']['comment_order'] = array(
    '#type'          => 'radios',
    '#title'         => t('Comment order'),
    '#options'       => array(
      'asc'  => t('Oldest first'),
      'desc' => t('Newest first'),
    ),
    '#default_value' => $config->get('comment_order') ?: 'asc',
  );
  $form['display']['kanban_modals'] = array(
    '#type'          => 'checkbox',
    '#title'         => t('Enable Kanban card modals'),
    '#description'   => t('Click a Kanban card to open a quick-view modal with description, assignee, and priority editing. Also adds an express "Add ticket" button to each column.'),
    '#default_value' => $config->get('kanban_modals'),
  );
  $form['display']['project_mode_enabled'] = array(
    '#type'          => 'checkbox',
    '#title'         => t('Show Project Mode'),
    '#description'   => t('Adds an "Enter Project Mode" button to ticket lists (All tickets, Stale, Review). It saves the current filters and shows a back link on each ticket, for working through one list. When off, the button and back link are hidden.'),
    '#default_value' => $config->get('project_mode_enabled'),
  );
  // Default kanban board. Pulled from the drop_boards vocabulary. The "All"
  // board is always an option; additional terms appear as you add them.
  $board_options = array();
  if (taxonomy_vocabulary_load('drop_boards')) {
    $board_terms = db_select('taxonomy_term_data', 'd')
      ->fields('d', array('tid', 'name'))
      ->condition('d.vocabulary', 'drop_boards')
      ->orderBy('d.weight')
      ->orderBy('d.name')
      ->execute()->fetchAllKeyed();
    foreach ($board_terms as $tid => $name) {
      $board_options[(int) $tid] = $name;
    }
  }
  $form['display']['default_board_tid'] = array(
    '#type'          => 'select',
    '#title'         => t('Default Kanban board'),
    '#description'   => t('Which board loads when someone clicks "Kanban" without selecting one. Manage boards at <a href="@url">taxonomy admin</a>.', array(
      '@url' => url('admin/structure/taxonomy/drop_boards'),
    )),
    '#options'       => $board_options,
    '#default_value' => (int) ($config->get('default_board_tid') ?: drop_tickets_all_board_tid()),
    '#empty_option'  => t('— None —'),
  );
  $form['display']['rich_comments'] = array(
    '#type'          => 'checkbox',
    '#title'         => t('Rich text comments (trial)'),
    '#description'   => module_exists('tinymce')
      ? t('Comments get a small editor (bold, italic, lists, links), @mentions and screenshot paste. Existing comments are not changed.')
      : t('Needs the TinyMCE module enabled.'),
    '#default_value' => (bool) $config->get('rich_comments'),
    '#disabled'      => !module_exists('tinymce'),
  );
  // --- Default watchers ---
  $form['default_watchers_fieldset'] = array(
    '#type' => 'fieldset',
    '#title' => t('Default watchers'),
    '#description' => t('These people are pre-selected as watchers when anyone creates a new ticket.'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
  );
  $team = drop_tickets_assignee_options();
  $saved_defaults = $config->get('default_watchers');
  $default_watcher_uids = ($saved_defaults !== NULL) ? $saved_defaults : array_keys($team);
  $form['default_watchers_fieldset']['default_watchers'] = array(
    '#type'          => 'checkboxes',
    '#title'         => t('Default watchers'),
    '#title_display' => 'invisible',
    '#options'       => $team,
    '#default_value' => $default_watcher_uids,
  );

  // --- JIRA import --- (gated on Labs-managed import_enabled flag)
  if (_drop_tickets_import_enabled()) {
    $form['import'] = array(
      '#type'        => 'fieldset',
      '#title'       => t('JIRA import'),
      '#description' => t('Settings for the JIRA CSV importer at <a href="@url">@url</a>.', array(
        '@url' => url('drop/tickets/import'),
      )),
      '#collapsible' => TRUE,
      '#collapsed'   => TRUE,
    );
    $form['import']['jira_base_url'] = array(
      '#type'          => 'textfield',
      '#title'         => t('JIRA base URL'),
      '#description'   => t('Your organisation\'s JIRA site — e.g. <code>https://yourteam.atlassian.net</code>. When imported CSV rows include an <em>Issue key</em> column, this URL is prepended to build a link back to the original JIRA issue (stored in the ticket\'s External link field).'),
      '#default_value' => $config->get('jira_base_url'),
      '#maxlength'     => 255,
    );
  }

  // --- Review mode ---
  $form['review'] = array(
    '#type' => 'fieldset',
    '#title' => t('Review mode'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
  );
  $form['review']['review_enabled'] = array(
    '#type'          => 'checkbox',
    '#title'         => t('Enable review mode'),
    '#description'   => t('Adds a Review tab for working through tickets with a temporary checklist.'),
    '#default_value' => $config->get('review_enabled'),
  );

  $form = system_settings_form($form);
  $form['#submit'][] = 'drop_tickets_settings_form_normalize_watchers';
  return $form;
}

/**
 * Submit handler: normalize default_watchers checkboxes to a plain array.
 *
 * system_settings_form saves checkboxes as ['uid' => 'uid', 'uid2' => 0].
 * We store a plain indexed array of selected UIDs instead.
 */
function drop_tickets_settings_form_normalize_watchers($form, &$form_state) {
  if (isset($form_state['values']['default_watchers'])) {
    $form_state['values']['default_watchers'] = array_values(
      array_keys(array_filter($form_state['values']['default_watchers']))
    );
  }
}

/**
 * Legacy submit handler — kanban limits are now managed on the statuses page.
 */
function drop_tickets_settings_form_save_kanban_limits($form, &$form_state) {
  // No-op. Kanban limits are now stored in drop_tickets.statuses config.
}

// ---------------------------------------------------------------------------
// JIRA CSV import
// ---------------------------------------------------------------------------

/**
 * Form: import tickets from a JIRA CSV export.
 *
 * Also shows a history of past imports with delete links.
 */
function drop_tickets_import_form($form, &$form_state) {
  $all_projects = drop_suite_project_options();

  $form['pid'] = array(
    '#type'          => 'select',
    '#title'         => t('Import into project'),
    '#options'       => $all_projects,
    '#empty_option'  => t('— Select a project —'),
    '#required'      => TRUE,
    '#description'   => t('All imported tickets will be added to this project.'),
  );

  $form['csv_file'] = array(
    '#type'        => 'file',
    '#title'       => t('JIRA CSV file'),
    '#description' => t('Export from JIRA using <em>Export Excel CSV (all fields)</em>. The file must contain at minimum a <em>Summary</em> column. A <em>Description</em> column is optional.'),
  );

  $form['#attributes']['enctype'] = 'multipart/form-data';

  $form['submit'] = array(
    '#type'  => 'submit',
    '#value' => t('Import tickets'),
  );

  // Import history.
  $imports = db_select('drop_ticket_import', 'i')
    ->fields('i')
    ->orderBy('i.created', 'DESC')
    ->execute()
    ->fetchAll();

  if (!empty($imports)) {
    $pids     = array_unique(array_column((array) $imports, 'pid'));
    $projects = entity_load('drop_project', $pids);
    $uids     = array_unique(array_column((array) $imports, 'uid'));
    $accounts = $uids ? user_load_multiple($uids) : array();

    $rows = array();
    foreach ($imports as $imp) {
      $proj_name = isset($projects[$imp->pid]) ? check_plain($projects[$imp->pid]->name) : '—';
      $importer  = isset($accounts[$imp->uid]) ? check_plain($accounts[$imp->uid]->name) : '—';
      $date      = format_date($imp->created, 'custom', 'M j, Y g:i A');
      $delete    = l(t('Delete'), 'drop/tickets/import/' . $imp->import_id . '/delete');
      $rows[] = array($proj_name, $imp->ticket_count, $importer, $date, $delete);
    }

    $history = theme('table', array(
      'header' => array(t('Project'), t('Tickets'), t('Imported by'), t('Date'), t('Actions')),
      'rows'   => $rows,
    ));

    $form['history'] = array(
      '#markup' => '<h3>' . t('Import history') . '</h3>' . $history,
      '#weight' => 10,
    );
  }

  return $form;
}

/**
 * Validate handler: save the uploaded file and store it for the submit handler.
 */
function drop_tickets_import_form_validate($form, &$form_state) {
  $file = file_save_upload('csv_file', array(
    'file_validate_extensions' => array('csv'),
  ));
  if (!$file) {
    form_set_error('csv_file', t('Please select a CSV file to upload.'));
  }
  else {
    $form_state['storage']['import_file'] = $file;
  }
}

/**
 * Submit handler: parse CSV and create tickets with a batch import ID.
 */
function drop_tickets_import_form_submit($form, &$form_state) {
  global $user;

  $pid  = (int) $form_state['values']['pid'];
  $file = $form_state['storage']['import_file'];

  $path = backdrop_realpath($file->uri);
  $handle = fopen($path, 'r');
  if (!$handle) {
    backdrop_set_message(t('Could not open the uploaded file.'), 'error');
    return;
  }

  // Read header row and find column positions.
  $header = fgetcsv($handle, 0, ',', '"', '\\');
  if (empty($header)) {
    fclose($handle);
    backdrop_set_message(t('The CSV file appears to be empty.'), 'error');
    return;
  }

  // Normalize header names (trim whitespace, handle UTF-8 BOM).
  $header = array_map(function($col) {
    return trim(str_replace("\xEF\xBB\xBF", '', $col));
  }, $header);

  // Use case-insensitive column matching to handle JIRA export variations.
  $header_lower    = array_map('strtolower', $header);
  $col_summary     = array_search('summary', $header_lower);
  $col_description = array_search('description', $header_lower);
  // JIRA exports 'Issue key' or 'Issue Key' depending on version.
  $col_issue_key = array_search('issue key', $header_lower);
  if ($col_issue_key === FALSE) {
    $col_issue_key = array_search('issue id', $header_lower);
  }

  if ($col_summary === FALSE) {
    fclose($handle);
    backdrop_set_message(t('Could not find a <em>Summary</em> column in the CSV. Make sure you exported from JIRA with "all fields" or with Summary visible. Columns found: @cols', array(
      '@cols' => implode(', ', $header),
    )), 'error');
    return;
  }

  // Build JIRA links from the Issue key column if a base URL is configured.
  $jira_base_url = rtrim((string) config_get('drop_tickets.settings', 'jira_base_url'), '/');

  // Generate a unique batch ID for this import.
  $import_id = 'jira_' . REQUEST_TIME . '_' . substr(md5(uniqid('', TRUE)), 0, 6);

  $imported = 0;
  $skipped  = 0;

  while (($row = fgetcsv($handle, 0, ',', '"', '\\')) !== FALSE) {
    $title = isset($row[$col_summary]) ? trim($row[$col_summary]) : '';
    if ($title === '') {
      $skipped++;
      continue;
    }

    $body = ($col_description !== FALSE && isset($row[$col_description]))
      ? trim($row[$col_description])
      : '';

    // Build external link from Issue key + base URL.
    // Validate the key looks like a real JIRA key (e.g. PROJ-123) before using it.
    $external_link = NULL;
    if ($col_issue_key !== FALSE && !empty($row[$col_issue_key]) && $jira_base_url !== '') {
      $issue_key = trim($row[$col_issue_key]);
      if (preg_match('/^[A-Z][A-Z0-9]+-\d+$/', $issue_key)) {
        $external_link = $jira_base_url . '/browse/' . $issue_key;
      }
    }

    $ticket = entity_create('drop_ticket', array(
      'pid'           => $pid,
      'title'         => $title,
      'body'          => $body,
      'body_format'   => 'plain_text',
      'type'          => 'task',
      'status'        => 'open',
      'priority'      => 3,
      'uid'           => $user->uid,
      'import_id'     => $import_id,
      'external_link' => $external_link,
    ));
    $ticket->save();
    $imported++;
  }

  fclose($handle);

  if ($imported > 0) {
    // Record the import batch.
    db_insert('drop_ticket_import')
      ->fields(array(
        'import_id'    => $import_id,
        'pid'          => $pid,
        'uid'          => $user->uid,
        'ticket_count' => $imported,
        'created'      => REQUEST_TIME,
      ))
      ->execute();

    backdrop_set_message(format_plural($imported,
      'Imported 1 ticket successfully. You can manage imports on the <a href="@url">Import from JIRA</a> tab.',
      'Imported @count tickets successfully. You can manage imports on the <a href="@url">Import from JIRA</a> tab.',
      array('@url' => url('drop/tickets/import'))
    ));

    $form_state['redirect'] = 'drop/tickets';
  }
  if ($skipped > 0) {
    backdrop_set_message(format_plural($skipped,
      'Skipped 1 row with an empty title.',
      'Skipped @count rows with empty titles.'
    ), 'warning');
  }
}

/**
 * Form: confirm deletion of an import batch.
 */
function drop_tickets_import_delete_form($form, &$form_state, $import_id) {
  $import = db_select('drop_ticket_import', 'i')
    ->fields('i')
    ->condition('i.import_id', $import_id)
    ->execute()
    ->fetchObject();

  if (!$import) {
    backdrop_set_message(t('Import batch not found.'), 'error');
    backdrop_goto('drop/tickets/import');
  }

  $loaded  = entity_load('drop_project', array($import->pid));
  $project = $loaded ? reset($loaded) : NULL;
  $proj_name = $project ? check_plain($project->name) : t('unknown project');
  $date      = format_date($import->created, 'custom', 'M j, Y g:i A');

  $form['import_id'] = array('#type' => 'value', '#value' => $import_id);

  return confirm_form(
    $form,
    t('Delete @count imported tickets?', array('@count' => $import->ticket_count)),
    'drop/tickets/import',
    t('This will permanently delete the @count tickets imported into %project on @date. This cannot be undone.', array(
      '@count'   => $import->ticket_count,
      '%project' => $proj_name,
      '@date'    => $date,
    )),
    t('Delete all @count tickets', array('@count' => $import->ticket_count)),
    t('Cancel')
  );
}

/**
 * Submit handler: delete all tickets from an import batch.
 */
function drop_tickets_import_delete_form_submit($form, &$form_state) {
  $import_id = $form_state['values']['import_id'];

  // Load ticket IDs to delete (entity delete handles watchers/notifications cleanup).
  $tids = db_select('drop_ticket', 't')
    ->fields('t', array('tid'))
    ->condition('t.import_id', $import_id)
    ->execute()
    ->fetchCol();

  if (!empty($tids)) {
    entity_delete_multiple('drop_ticket', $tids);
  }

  db_delete('drop_ticket_import')
    ->condition('import_id', $import_id)
    ->execute();

  backdrop_set_message(format_plural(count($tids),
    'Deleted 1 imported ticket.',
    'Deleted @count imported tickets.'
  ));

  $form_state['redirect'] = 'drop/tickets/import';
}

// -------------------------------------------------------------------------
// Status management.
// -------------------------------------------------------------------------

/**
 * Form for managing ticket statuses and kanban lanes.
 */
function drop_tickets_statuses_form($form, &$form_state) {
  $form['#theme'] = 'drop_tickets_statuses_form';

  $config = config('drop_tickets.statuses');
  $statuses = _drop_tickets_load_statuses();

  // Sort by weight for display.
  uasort($statuses, function($a, $b) {
    return (isset($a['weight']) ? $a['weight'] : 0) - (isset($b['weight']) ? $b['weight'] : 0);
  });

  $form['#tree'] = TRUE;

  $group_options = array(
    'active' => t('Active'),
    'inactive' => t('Inactive'),
  );

  // Age-badge settings. Lives alongside statuses since the fields
  // reference specific status machine names.
  $status_options_for_badge = array();
  foreach ($statuses as $key => $info) {
    $status_options_for_badge[$key] = (isset($info['label']) ? $info['label'] : $key) . ' (' . $key . ')';
  }
  $form['age_badge'] = array(
    '#type' => 'fieldset',
    '#title' => t('Age badge'),
    '#description' => t('Show a "days open" badge on ticket lists, kanban cards and the ticket page once a ticket has been open longer than the threshold. The clock restarts when a ticket moves out of the status chosen under "Hide badge starting at status" (typically Closed) back to an open status.'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
    '#weight' => 30,
  );
  $form['age_badge']['age_badge_active_start'] = array(
    '#type' => 'select',
    '#title' => t('Start counting at status'),
    '#description' => t('The clock starts when a ticket enters this status (or any status weighted after it). Typically the first status after the backlog — e.g. "To Do".'),
    '#options' => array('' => t('- Feature disabled -')) + $status_options_for_badge,
    '#default_value' => $config->get('age_badge_active_start'),
  );
  $form['age_badge']['age_badge_done_cutoff'] = array(
    '#type' => 'select',
    '#title' => t('Hide badge starting at status'),
    '#description' => t('Tickets in this status (or any status weighted after it) never show the badge. Typically "Closed", so tickets marked Done keep aging until the person who closes tickets signs them off.'),
    '#options' => array('' => t('- Feature disabled -')) + $status_options_for_badge,
    '#default_value' => $config->get('age_badge_done_cutoff'),
  );
  $form['age_badge']['age_badge_threshold_days'] = array(
    '#type' => 'number',
    '#title' => t('Threshold (days)'),
    '#description' => t('Badge stays hidden until the ticket has been active for at least this many days.'),
    '#default_value' => $config->get('age_badge_threshold_days') ?: 3,
    '#min' => 1,
    '#max' => 365,
    '#size' => 5,
  );

  $form['statuses'] = array(
    '#type' => 'fieldset',
    '#title' => t('Statuses'),
    '#description' => t('Configure ticket statuses and which ones appear as Kanban board lanes. Statuses with the "Active" group appear in the default ticket list. "Inactive" statuses (Icebox, Closed) are hidden from default views.'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
    '#weight' => -10,
  );

  // Count tickets per status for delete warnings.
  $ticket_counts = db_select('drop_ticket', 't')
    ->fields('t', array('status'))
    ->groupBy('t.status')
    ->execute()
    ->fetchAllKeyed(0, 0);
  $ticket_counts_real = array();
  $result = db_query('SELECT status, COUNT(*) AS cnt FROM {drop_ticket} GROUP BY status');
  foreach ($result as $row) {
    $ticket_counts_real[$row->status] = (int) $row->cnt;
  }

  $weight = 0;
  foreach ($statuses as $key => $info) {
    $count = isset($ticket_counts_real[$key]) ? $ticket_counts_real[$key] : 0;
    $form['statuses'][$key] = array(
      '#type' => 'container',
    );
    $form['statuses'][$key]['key'] = array(
      '#markup' => '<code>' . check_plain($key) . '</code>',
    );
    $form['statuses'][$key]['delete'] = array(
      '#markup' => l(t('delete'), 'drop/tickets/settings/statuses/' . $key . '/delete',
        array('attributes' => array('class' => array('drop-tickets-status-delete')))),
    );
    $form['statuses'][$key]['label'] = array(
      '#type' => 'textfield',
      '#default_value' => isset($info['label']) ? $info['label'] : $key,
      '#size' => 20,
      '#maxlength' => 64,
      '#required' => TRUE,
    );
    $form['statuses'][$key]['group'] = array(
      '#type' => 'select',
      '#options' => $group_options,
      '#default_value' => isset($info['group']) ? $info['group'] : 'active',
    );
    $form['statuses'][$key]['kanban'] = array(
      '#type' => 'checkbox',
      '#default_value' => !empty($info['kanban']),
    );
    $form['statuses'][$key]['kanban_limit'] = array(
      '#type' => 'number',
      '#default_value' => isset($info['kanban_limit']) ? $info['kanban_limit'] : 0,
      '#size' => 4,
      '#min' => 0,
      '#max' => 100,
    );
    $form['statuses'][$key]['weight'] = array(
      '#type' => 'number',
      '#default_value' => isset($info['weight']) ? $info['weight'] : $weight,
      '#size' => 4,
      '#min' => -50,
      '#max' => 50,
    );
    $weight++;
  }

  // New status fields — rendered inline.
  $form['new_status'] = array(
    '#type' => 'fieldset',
    '#title' => t('Add new status'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
    '#weight' => 20,
    '#attributes' => array('class' => array('drop-tickets-new-status')),
  );
  $form['new_status']['key'] = array(
    '#type' => 'textfield',
    '#title' => t('Machine name'),
    '#required' => FALSE,
    '#size' => 15,
    '#maxlength' => 32,
    '#attributes' => array('placeholder' => t('e.g. waiting_on_client')),
    '#element_validate' => array('_drop_tickets_validate_status_key'),
  );
  $form['new_status']['label'] = array(
    '#type' => 'textfield',
    '#title' => t('Label'),
    '#size' => 15,
    '#maxlength' => 64,
  );
  $form['new_status']['group'] = array(
    '#type' => 'select',
    '#title' => t('Group'),
    '#options' => $group_options,
    '#default_value' => 'active',
  );
  $form['new_status']['kanban'] = array(
    '#type' => 'checkbox',
    '#title' => t('Kanban'),
  );
  $form['new_status']['kanban_limit'] = array(
    '#type' => 'number',
    '#title' => t('Limit'),
    '#default_value' => 0,
    '#min' => 0,
    '#max' => 100,
    '#size' => 3,
  );
  $form['new_status']['weight'] = array(
    '#type' => 'number',
    '#title' => t('Weight'),
    '#default_value' => count($statuses),
    '#size' => 3,
  );

  $form['actions'] = array('#type' => 'actions', '#weight' => 99);
  $form['actions']['submit'] = array(
    '#type' => 'submit',
    '#value' => t('Save statuses'),
  );

  return $form;
}

/**
 * Element validate callback for status machine name.
 */
function _drop_tickets_validate_status_key($element, &$form_state) {
  $value = $element['#value'];
  if (empty($value)) {
    return;
  }
  if (!preg_match('/^[a-z][a-z0-9_]*$/', $value)) {
    form_error($element, t('Machine name must start with a lowercase letter and contain only lowercase letters, numbers, and underscores.'));
    return;
  }
  $config = config('drop_tickets.statuses');
  $statuses = $config->get('statuses');
  if (isset($statuses[$value])) {
    form_error($element, t('A status with the machine name %key already exists.', array('%key' => $value)));
  }
}

/**
 * Submit handler for statuses form.
 */
function drop_tickets_statuses_form_submit($form, &$form_state) {
  $config = config('drop_tickets.statuses');
  $values = $form_state['values'];

  // Update existing statuses.
  $statuses = array();
  if (!empty($values['statuses'])) {
    foreach ($values['statuses'] as $key => $data) {
      $statuses[$key] = array(
        'label' => $data['label'],
        'group' => $data['group'],
        'kanban' => (bool) $data['kanban'],
        'kanban_limit' => (int) $data['kanban_limit'],
        'weight' => (int) $data['weight'],
      );
    }
  }

  // Add new status if provided.
  if (!empty($values['new_status']['key']) && !empty($values['new_status']['label'])) {
    $new_key = $values['new_status']['key'];
    $statuses[$new_key] = array(
      'label' => $values['new_status']['label'],
      'group' => $values['new_status']['group'],
      'kanban' => (bool) $values['new_status']['kanban'],
      'kanban_limit' => (int) $values['new_status']['kanban_limit'],
      'weight' => (int) $values['new_status']['weight'],
    );
  }

  $config->set('statuses', $statuses);

  // Age-badge settings. Form has #tree = TRUE so fieldset nests.
  $ab = isset($values['age_badge']) ? $values['age_badge'] : array();
  if (isset($ab['age_badge_active_start'])) {
    $config->set('age_badge_active_start', $ab['age_badge_active_start'] ?: NULL);
  }
  if (isset($ab['age_badge_done_cutoff'])) {
    $config->set('age_badge_done_cutoff', $ab['age_badge_done_cutoff'] ?: NULL);
  }
  if (isset($ab['age_badge_threshold_days'])) {
    $config->set('age_badge_threshold_days', (int) $ab['age_badge_threshold_days']);
  }

  $config->save();

  // Clear the static cache.
  backdrop_static_reset('_drop_tickets_load_statuses');

  // Give tickets that are now inside the counting range a start date, so a
  // wider range doesn't leave them without an age.
  $backfilled = drop_tickets_age_backfill_active_since();

  backdrop_set_message(t('Statuses saved.'));
  if ($backfilled) {
    backdrop_set_message(format_plural($backfilled, 'Started the age clock on 1 ticket that had none, using its created date.', 'Started the age clock on @count tickets that had none, using their created date.'));
  }
}

// -------------------------------------------------------------------------
// Status delete with reassignment.
// -------------------------------------------------------------------------

/**
 * Confirmation form for deleting a status.
 *
 * If tickets exist with this status, requires reassignment to another status
 * before deletion.
 */
function drop_tickets_status_delete_form($form, &$form_state, $status_key) {
  $config = config('drop_tickets.statuses');
  $statuses = $config->get('statuses');

  if (!isset($statuses[$status_key])) {
    backdrop_set_message(t('Status %key does not exist.', array('%key' => $status_key)), 'error');
    backdrop_goto('drop/tickets/settings/statuses');
    return;
  }

  $info = $statuses[$status_key];
  $form['#status_key'] = $status_key;

  // Count tickets using this status.
  $ticket_count = (int) db_select('drop_ticket', 't')
    ->condition('status', $status_key)
    ->countQuery()
    ->execute()
    ->fetchField();

  $form['info'] = array(
    '#markup' => '<p>' . t('You are about to delete the status %label (<code>@key</code>).', array(
      '%label' => $info['label'],
      '@key' => $status_key,
    )) . '</p>',
  );

  if ($ticket_count > 0) {
    $form['warning'] = array(
      '#markup' => '<p class="messages warning">' . t('@count ticket(s) currently use this status. Choose a new status to reassign them to before deleting.', array(
        '@count' => $ticket_count,
      )) . '</p>',
    );

    // Build options from remaining statuses.
    $options = array();
    foreach ($statuses as $key => $s) {
      if ($key !== $status_key) {
        $options[$key] = $s['label'];
      }
    }

    $form['reassign_to'] = array(
      '#type' => 'select',
      '#title' => t('Reassign tickets to'),
      '#options' => $options,
      '#required' => TRUE,
    );
  }

  $form['ticket_count'] = array(
    '#type' => 'value',
    '#value' => $ticket_count,
  );

  $confirm_button = $ticket_count > 0 ? t('Reassign and delete') : t('Delete');
  $confirm_description = $ticket_count === 0
    ? t('No tickets use this status. It will be removed immediately.')
    : '';

  return confirm_form(
    $form,
    t('Delete status %label?', array('%label' => $info['label'])),
    'drop/tickets/settings/statuses',
    $confirm_description,
    $confirm_button,
    t('Cancel')
  );
}

/**
 * Submit handler for status delete form.
 */
function drop_tickets_status_delete_form_submit($form, &$form_state) {
  $status_key = $form['#status_key'];
  $config = config('drop_tickets.statuses');
  $statuses = $config->get('statuses');
  $label = isset($statuses[$status_key]) ? $statuses[$status_key]['label'] : $status_key;

  // Reassign tickets if needed.
  $ticket_count = $form_state['values']['ticket_count'];
  if ($ticket_count > 0 && !empty($form_state['values']['reassign_to'])) {
    $new_status = $form_state['values']['reassign_to'];
    $updated = db_update('drop_ticket')
      ->fields(array('status' => $new_status))
      ->condition('status', $status_key)
      ->execute();

    $new_label = isset($statuses[$new_status]) ? $statuses[$new_status]['label'] : $new_status;
    backdrop_set_message(t('Reassigned @count ticket(s) from %old to %new.', array(
      '@count' => $updated,
      '%old' => $label,
      '%new' => $new_label,
    )));

    watchdog('drop_tickets', 'Reassigned @count tickets from status @old to @new during status deletion.', array(
      '@count' => $updated,
      '@old' => $status_key,
      '@new' => $new_status,
    ), WATCHDOG_INFO);
  }

  // Remove the status from config.
  unset($statuses[$status_key]);
  $config->set('statuses', $statuses);
  $config->save();

  backdrop_static_reset('_drop_tickets_load_statuses');

  backdrop_set_message(t('Status %label deleted.', array('%label' => $label)));
  watchdog('drop_tickets', 'Deleted ticket status @key (%label).', array(
    '@key' => $status_key,
    '%label' => $label,
  ), WATCHDOG_INFO);

  $form_state['redirect'] = 'drop/tickets/settings/statuses';
}

/**
 * Theme function for the statuses form — renders as a table.
 */
function theme_drop_tickets_statuses_form($variables) {
  $form = $variables['form'];

  backdrop_add_css('
    .drop-tickets-statuses-table td,
    .drop-tickets-statuses-table th { padding: 4px 8px; vertical-align: middle; }
    .drop-tickets-statuses-table input[type="text"],
    .drop-tickets-statuses-table input[type="number"] { margin: 0; padding: 4px 6px; }
    .drop-tickets-statuses-table select { margin: 0; padding: 2px 4px; }
    .drop-tickets-statuses-table input[type="checkbox"] { margin: 0; }
    .drop-tickets-statuses-table .form-item { margin: 0; }
    .drop-tickets-new-status .fieldset-wrapper { display: flex; flex-wrap: wrap; gap: 0.75rem; align-items: flex-end; }
    .drop-tickets-new-status .form-item { margin: 0; }
    .drop-tickets-new-status .form-item-new-status-kanban { align-self: center; padding-top: 1.2em; }
  ', 'inline');

  $header = array(
    t('Label'),
    t('Group'),
    t('Kanban'),
    t('Limit'),
    t('Weight'),
    '',
  );

  $rows = array();
  if (isset($form['statuses'])) {
    foreach (element_children($form['statuses']) as $key) {
      $form['statuses'][$key]['weight']['#attributes']['class'][] = 'status-weight';

      $rows[] = array(
        'data' => array(
          backdrop_render($form['statuses'][$key]['label']),
          backdrop_render($form['statuses'][$key]['group']),
          backdrop_render($form['statuses'][$key]['kanban']),
          backdrop_render($form['statuses'][$key]['kanban_limit']),
          backdrop_render($form['statuses'][$key]['weight']),
          backdrop_render($form['statuses'][$key]['delete']),
        ),
        'class' => array('draggable'),
      );

      // Remove the row's children so they don't double-render inside the
      // fieldset. Their output is already captured in $rows above.
      unset($form['statuses'][$key]);
    }
  }

  $table_html = theme('table', array(
    'header' => $header,
    'rows' => $rows,
    'empty' => t('No statuses configured.'),
    'attributes' => array('id' => 'drop-tickets-statuses-table', 'class' => array('drop-tickets-statuses-table')),
  ));

  backdrop_add_tabledrag('drop-tickets-statuses-table', 'order', 'sibling', 'status-weight');

  // Inject the rendered table as the fieldset's body. #children is what
  // theme_fieldset() wraps inside the fieldset markup.
  $form['statuses']['#children'] = $table_html;

  return backdrop_render_children($form);
}

