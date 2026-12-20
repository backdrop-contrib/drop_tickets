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
function droptickets_overview_page() {
  backdrop_set_title(t('Overview'));
  return array(
    'summary'    => droptickets_overview_summary(),
    'milestones_heading' => array(
      '#markup' => '<h2 class="droptickets-overview-heading">' . t('Milestone progress') . '</h2>',
    ),
    'milestones' => droptickets_overview_milestones(),
  );
}

/**
 * Builds a ticket count query with the filters every overview count shares.
 *
 * @return SelectQuery
 *   Tickets the viewer can see, not imported, not discussions.
 */
function _droptickets_overview_query() {
  return db_select('drop_ticket', 't')
    ->addTag('drop_ticket_access')
    ->isNull('t.import_id')
    ->condition('t.type', 'discussion', '!=');
}

/**
 * Counts the tickets matching a query.
 *
 * @param SelectQuery $query
 *   A query from _droptickets_overview_query().
 *
 * @return int
 */
function _droptickets_overview_count($query) {
  return (int) $query->countQuery()->execute()->fetchField();
}

/**
 * Returns the counts shown in the summary block.
 *
 * @return array
 *   Keys: milestones, open, unassigned, finished, overdue.
 */
function droptickets_overview_counts() {
  $open     = droptickets_open_statuses();
  $finished = droptickets_finished_statuses();
  $counts = array_fill_keys(array('milestones', 'open', 'unassigned', 'finished', 'overdue'), 0);

  if ($open) {
    $counts['milestones'] = _droptickets_overview_count(_droptickets_overview_query()
      ->condition('t.type', 'milestone')
      ->condition('t.status', $open, 'IN'));

    $counts['open'] = _droptickets_overview_count(_droptickets_overview_query()
      ->condition('t.type', 'milestone', '!=')
      ->condition('t.status', $open, 'IN'));

    $counts['unassigned'] = _droptickets_overview_count(_droptickets_overview_query()
      ->condition('t.type', 'milestone', '!=')
      ->condition('t.status', $open, 'IN')
      ->condition('t.assignee_mode', 'user')
      ->condition(db_or()->isNull('t.assignee_uid')->condition('t.assignee_uid', 0)));

    $counts['overdue'] = _droptickets_overview_count(_droptickets_overview_query()
      ->condition('t.status', $open, 'IN')
      ->condition('t.due_date', 0, '>')
      ->condition('t.due_date', droptickets_today_start(), '<'));
  }
  if ($finished) {
    // The last edit stands in for the date a ticket was finished.
    $counts['finished'] = _droptickets_overview_count(_droptickets_overview_query()
      ->condition('t.type', 'milestone', '!=')
      ->condition('t.status', $finished, 'IN')
      ->condition('t.changed', REQUEST_TIME - DROPTICKETS_FINISHED_RECENT_DAYS * 86400, '>='));
  }
  return $counts;
}

/**
 * Builds the summary block: four counts, each linking to its list.
 *
 * @return array
 *   Render array.
 */
function droptickets_overview_summary() {
  $counts = droptickets_overview_counts();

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
      'note'  => t('last @days days', array('@days' => DROPTICKETS_FINISHED_RECENT_DAYS)),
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

  $html = '<div class="droptickets-overview-tiles">';
  foreach ($tiles as $key => $tile) {
    $classes = array('droptickets-tile', 'droptickets-tile--' . $key);
    if ($key === 'overdue' && $tile['count']) {
      $classes[] = 'droptickets-tile--alert';
    }
    $inner = '<span class="droptickets-tile-label">'
      . icon($tile['icon'], array('attributes' => array('width' => 16, 'height' => 16, 'aria-hidden' => 'true')))
      . ' ' . check_plain($tile['label']) . '</span>'
      . '<span class="droptickets-tile-count">' . (int) $tile['count'] . '</span>'
      . ($tile['note'] !== '' ? '<span class="droptickets-tile-note">' . check_plain($tile['note']) . '</span>' : '');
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
      'css' => array(backdrop_get_path('module', 'droptickets') . '/droptickets.css'),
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
function droptickets_overview_milestones($limit = 0) {
  $open = droptickets_open_statuses();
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
    'css' => array(backdrop_get_path('module', 'droptickets') . '/droptickets.css'),
  );
  if (!$milestones) {
    return array(
      '#markup' => '<p class="droptickets-empty">' . t('No open milestones. A milestone is a ticket of the type Milestone, with the work as its child tickets and a due date for the goal.') . '</p>',
      '#attached' => $attached,
    );
  }

  $tids     = array_map('intval', array_column($milestones, 'tid'));
  $progress = droptickets_milestone_progress($tids);
  $pids     = array_unique(array_filter(array_column($milestones, 'pid')));
  $projects = $pids ? entity_load('drop_project', $pids) : array();

  $rows = array();
  foreach ($milestones as $milestone) {
    $project  = isset($projects[$milestone->pid]) ? $projects[$milestone->pid] : NULL;
    $overdue  = droptickets_ticket_is_overdue($milestone);
    $total    = isset($progress[$milestone->tid]) ? $progress[$milestone->tid]['total'] : 0;
    $finished = isset($progress[$milestone->tid]) ? $progress[$milestone->tid]['finished'] : 0;

    $due = $milestone->due_date ? format_date($milestone->due_date, 'custom', 'M j, Y') : '—';
    if ($overdue) {
      $due = '<span class="droptickets-milestone-due--overdue" title="' . check_plain(t('Overdue')) . '">'
        . icon('warning-circle', array('attributes' => array('width' => 12, 'height' => 12, 'aria-hidden' => 'true')))
        . ' ' . $due . '</span>';
    }

    $rows[] = array(
      'data' => array(
        array(
          'data' => l($milestone->title, 'drop/tickets/' . $milestone->tid)
            . '<span class="droptickets-overview-project">' . ($project ? check_plain($project->name) : '') . '</span>',
          'class' => array('droptickets-overview-col-title'),
        ),
        array('data' => droptickets_progress_bar($finished, $total, $overdue), 'class' => array('droptickets-overview-col-progress')),
        array('data' => $due, 'class' => array('droptickets-overview-col-due')),
      ),
      'class' => $overdue ? array('drop-row-overdue') : array(),
    );
  }

  $build = array(
    '#attached' => $attached,
    'table' => array(
      '#theme' => 'table',
      '#header' => array(t('Milestone'), t('Progress'), t('Due')),
      '#rows' => $rows,
      '#attributes' => array('class' => array('droptickets-overview-milestones')),
    ),
  );
  if ($limit && count($milestones) >= $limit) {
    $build['more'] = array(
      '#markup' => '<p class="droptickets-overview-more">' . l(t('All open milestones'), 'drop/tickets', array('query' => array('status' => 'milestones', 'pid' => 'all'))) . '</p>',
    );
  }
  return $build;
}
