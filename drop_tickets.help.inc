<?php
/**
 * @file
 * Help items and guide pages for Drop Tickets, for the optional Drop Help module.
 */

/**
 * Returns Drop Tickets' help items (see hook_drop_help_info()).
 *
 * @return array
 *   Help items keyed by id.
 */
function _drop_tickets_help_items() {
  // Discussions is the ticket list with ?type=discussion (or the older
  // ?status=discussions), and panels match on the path only, so pick the
  // panel for the list being shown.
  $on_discussions = current_path() === 'drop/tickets'
    && ((isset($_GET['type']) && $_GET['type'] === 'discussion') || (isset($_GET['status']) && $_GET['status'] === 'discussions'));
  $list_paths = array('drop/tickets', 'drop/tickets/all');

  $items['drop_tickets.list'] = array(
    'type' => 'page',
    'title' => t('Tickets'),
    'text' => t('Open tickets for all projects, with the most recently active first (the latest change or comment). Choose <em>Priority</em> in the sort list to see the most urgent first instead. Use the other filters to narrow the list by status, type, project or tag, or search by title or number. Finished tickets are hidden: choose <em>Any status</em> in the status filter to see them. Discussions are listed separately, under the Discussions tab or <em>Discussion</em> in the type filter; <em>All types</em> shows everything together.')
    . _drop_tickets_help_settings_link(t('Choose which features show on these pages in the Drop Tickets settings.')),
    'paths' => $on_discussions ? array() : $list_paths,
    'guide' => 'tickets',
  );
  $items['drop_tickets.flagged'] = array(
    'type' => 'page',
    'title' => t('Flagged tickets'),
    'text' => t('Tickets a project manager has flagged as a priority for everyone. Flags can also mark new tickets that need sorting into a project. Only people allowed to flag tickets can add or clear flags.')
    . _drop_tickets_help_settings_link(t('Automatic flags for new tickets are set under "Defaults for new tickets" in the Drop Tickets settings.')),
    'paths' => array('drop/tickets/flagged'),
    'guide' => 'tickets-reports',
  );
  $items['drop_tickets.kanban'] = array(
    'type' => 'page',
    'title' => t('Kanban'),
    'text' => t('Active tickets as cards in columns, one column per status. Drag a card to another column to change its status. Choose a board above the columns to see only the tickets on that board.')
    . _drop_tickets_help_settings_link(t('Choose the columns on the Manage statuses page.'), 'drop/tickets/settings/statuses'),
    'paths' => array('drop/tickets/kanban'),
    'guide' => 'tickets-kanban',
  );
  $items['drop_tickets.overview'] = array(
    'type' => 'page',
    'title' => t('Overview'),
    'text' => t('How the work is going: open milestones, open tickets, tickets finished in the last @days days and overdue work. Click a number to see those tickets. A milestone is a ticket of the type <em>Milestone</em> with the work as its child tickets; its bar counts the children marked Done or Closed. Site Architects can place both parts as blocks on other pages.', array('@days' => DROP_TICKETS_FINISHED_RECENT_DAYS)),
    'paths' => array('drop/tickets/overview'),
  );
  $items['drop_tickets.stale'] = array(
    'type' => 'page',
    'title' => t('Stale tickets'),
    'text' => t('Open tickets that nobody has changed or commented on for a while, oldest first. Use it to find work that has stalled: close what is no longer needed, or comment to move it along.')
    . _drop_tickets_help_settings_link(t('Set the number of days under "Automation" in the Drop Tickets settings.')),
    'paths' => array('drop/tickets/reports/stale', 'drop/tickets/reports'),
    'guide' => 'tickets-reports',
  );
  $items['drop_tickets.review'] = array(
    'type' => 'page',
    'title' => t('Review'),
    'text' => t('Your own checklist for going through every active ticket, for example in a weekly review. Mark each ticket as reviewed; reviewed tickets move to the bottom until you clear the list. Only you see your marks.')
    . _drop_tickets_help_settings_link(t('Review can be switched off under "Review mode" in the Drop Tickets settings.')),
    'paths' => array('drop/tickets/review'),
    'guide' => 'tickets-reports',
  );
  $items['drop_tickets.settings'] = array(
    'type' => 'page',
    'title' => t('Drop Tickets settings'),
    'text' => t('Open a section to change it. Features that only some sites need, such as Review mode, Project Mode, emoji reactions and Kanban card pop-ups, can be switched off here to keep the ticket pages simple.'),
    'paths' => array('drop/tickets/settings'),
    'permission' => 'administer drop_tickets',
    'guide' => 'tickets',
  );
  $items['drop_tickets.type'] = array(
    'type' => 'item',
    'text' => t('What kind of work this is. For a goal with several tickets, add a <em>Milestone</em> instead. For a conversation that should end in a decision, add a <em>Discussion</em>. Both are in the Add menu.'),
    'form' => array(
      'form_id' => 'drop_tickets_ticket_form',
      'element' => 'type',
    ),
    'guide' => 'tickets-discussions',
  );
  $items['drop_tickets.discussions'] = array(
    'type' => 'page',
    'title' => t('Discussions'),
    'text' => t('Tickets for talking something through and reaching a decision, rather than for doing a piece of work. Each discussion has a facilitator, who keeps it moving, and a "decision by" date. When the decision is made, write it in a comment and set the status to Concluded. To start one, choose <em>Discussion</em> in the Add menu or behind the arrow of the "Add ticket" button.'),
    'paths' => $on_discussions ? $list_paths : array(),
    'guide' => 'tickets-discussions',
  );
  $items['drop_tickets.project_mode'] = array(
    'type' => 'item',
    'text' => t('Project Mode helps one person work through a filtered list: it remembers the filters and shows a "Back to" link on each ticket. Most sites can leave it off.'),
    'form' => array(
      'form_id' => 'drop_tickets_settings_form',
      'element' => 'project_mode_enabled',
    ),
    'guide' => 'tickets-reports',
  );
  return $items;
}

/**
 * Returns a sentence linking to a settings page, for people who can use it.
 *
 * Help text is shown to everyone who can see the page, but only ticket
 * administrators can change the settings, so others get nothing.
 *
 * @param string $sentence
 *   The translated sentence, which becomes the link text.
 * @param string $path
 *   The settings page.
 *
 * @return string
 */
function _drop_tickets_help_settings_link($sentence, $path = 'drop/tickets/settings') {
  if (!user_access('administer drop_tickets')) {
    return '';
  }
  return ' ' . l($sentence, $path);
}

/**
 * Returns Drop Tickets' guide pages (see hook_drop_help_guide_info()).
 *
 * @return array
 *   Guide pages keyed by id.
 */
function _drop_tickets_help_guide_pages() {
  $pages['tickets'] = array(
    'title' => t('Drop Tickets'),
    'body' => 'help/tickets.html',
    'weight' => 20,
  );
  $pages['tickets-kanban'] = array(
    'title' => t('The Kanban board'),
    'body' => 'help/tickets-kanban.html',
    'parent' => 'tickets',
    'weight' => 1,
  );
  $pages['tickets-discussions'] = array(
    'title' => t('Discussions'),
    'body' => 'help/tickets-discussions.html',
    'parent' => 'tickets',
    'weight' => 2,
  );
  $pages['tickets-reports'] = array(
    'title' => t('Sorting, Flagged, Stale and Review'),
    'body' => 'help/tickets-reports.html',
    'parent' => 'tickets',
    'weight' => 3,
  );
  return $pages;
}
