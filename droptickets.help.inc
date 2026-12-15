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
function _droptickets_help_items() {
  $items['droptickets.list'] = array(
    'type' => 'page',
    'title' => t('Tickets'),
    'text' => t('Open tickets for all projects, highest priority first. Use the filters to narrow the list by status, project or tag, or the search box to find a ticket by title or number. <em>My tickets</em> shows only tickets assigned to you. Finished tickets are hidden: choose <em>All tickets</em> in the status filter to see them.'),
    'paths' => array('drop/tickets', 'drop/tickets/all'),
    'guide' => 'tickets',
  );
  $items['droptickets.flagged'] = array(
    'type' => 'page',
    'title' => t('Flagged tickets'),
    'text' => t('Tickets a project manager has flagged as a priority for the whole team. Flags can also mark new tickets that need sorting into a project. Only people allowed to flag tickets can add or clear flags.'),
    'paths' => array('drop/tickets/flagged'),
    'guide' => 'tickets-reports',
  );
  $items['droptickets.kanban'] = array(
    'type' => 'page',
    'title' => t('Kanban'),
    'text' => t('Active tickets as cards in columns, one column per status. Drag a card to another column to change its status. Choose a board above the columns to see only the tickets on that board.'),
    'paths' => array('drop/tickets/kanban'),
    'guide' => 'tickets-kanban',
  );
  $items['droptickets.stale'] = array(
    'type' => 'page',
    'title' => t('Stale tickets'),
    'text' => t('Open tickets that nobody has changed or commented on for a while, oldest first. Use it to find work that has stalled: close what is no longer needed, or comment to move it along. The number of days is set in the Drop Tickets settings.'),
    'paths' => array('drop/tickets/reports/stale', 'drop/tickets/reports'),
    'guide' => 'tickets-reports',
  );
  $items['droptickets.recent'] = array(
    'type' => 'page',
    'title' => t('Recent'),
    'text' => t('Tickets with the most recent changes or comments first. A quick way to catch up on what has happened since you last looked.'),
    'paths' => array('drop/tickets/reports/recent'),
    'guide' => 'tickets-reports',
  );
  $items['droptickets.review'] = array(
    'type' => 'page',
    'title' => t('Review'),
    'text' => t('Your own checklist for going through every active ticket, for example in a weekly review. Mark each ticket as reviewed; reviewed tickets move to the bottom until you clear the list. Only you see your marks.'),
    'paths' => array('drop/tickets/review'),
    'guide' => 'tickets-reports',
  );
  $items['droptickets.settings'] = array(
    'type' => 'page',
    'title' => t('Drop Tickets settings'),
    'text' => t('Each section can be opened to change it. Most features that only some teams need, such as Review mode, Project Mode and emoji reactions, can be switched off here to keep the ticket pages simple.'),
    'paths' => array('drop/tickets/settings'),
    'permission' => 'administer droptickets',
    'guide' => 'tickets',
  );
  $items['droptickets.type'] = array(
    'type' => 'item',
    'text' => t('What kind of work this is. Choose <em>Discussion</em> for a conversation that should end in a decision rather than a task: it gets a facilitator and a "decision by" date, and is listed on the Discussions tab.'),
    'form' => array(
      'form_id' => 'droptickets_ticket_form',
      'element' => 'type',
    ),
    'guide' => 'tickets-discussions',
  );
  $items['droptickets.discussions'] = array(
    'type' => 'item',
    'text' => t('Discussions are tickets for talking something through and reaching a decision. Each one has a facilitator, who keeps it moving, and a "decision by" date. Mark it Concluded once the decision is made and written in a comment.'),
    'guide' => 'tickets-discussions',
  );
  $items['droptickets.project_mode'] = array(
    'type' => 'item',
    'text' => t('Project Mode helps one person work through a filtered list: it remembers the filters and shows a "Back to" link on each ticket. Most teams can leave it off.'),
    'form' => array(
      'form_id' => 'droptickets_settings_form',
      'element' => 'project_mode_enabled',
    ),
    'guide' => 'tickets-reports',
  );
  return $items;
}

/**
 * Returns Drop Tickets' guide pages (see hook_drop_help_guide_info()).
 *
 * @return array
 *   Guide pages keyed by id.
 */
function _droptickets_help_guide_pages() {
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
    'title' => t('Flagged, Stale, Recent and Review'),
    'body' => 'help/tickets-reports.html',
    'parent' => 'tickets',
    'weight' => 3,
  );
  return $pages;
}
