# Drop Tickets

Lightweight ticket tracking for small organizations. Per-project ticket numbering,
kanban board, watcher notifications, and Slack integration.

## Features

### Tickets

- **Per-project numbering** — tickets get labels like `PROJ-42` based on
  project prefix
- **Types**: bug, feature, task, improvement, discussion
- **Statuses**: icebox, open, to_do, in_progress, in_review, blocked, done, closed
- **5-level priority** with colored dot indicators
- **Owner** (long-term responsibility) + **Assignee** with three modes:
  - `user` — a specific person
  - `team` — "Anyone" (green badge; the stored value stays `team`)
  - `on_hold` — "On Hold" (orange badge)
- **Due dates** with overdue/due-soon highlighting
- **File attachments** (private files, multi-value, with descriptions)
- **Tags** via shared `drop_tags` vocabulary
- **Collapsible body** with expand/collapse toggle
- **Emoji reactions** on tickets and comments
- **Image lightbox** — click any image in ticket/comment body for fullscreen
  view with zoom

### Views and reports

- **Ticket list** with status tabs, search, project filter, tag filter pills
- **Kanban board** (`drop/tickets/kanban`) — 5-lane drag-free board with
  project filter
- **Per-member page** (`drop/tickets/member/{uid}`) — owned and assigned tickets
- **Stale tickets report** — configurable staleness threshold
- **Flagged tickets** — PM-set priority flags visible to everyone
- **Discussion tickets** — separate tab for discussions

### Notifications

- **Watchers** — per-ticket subscriber list
- **Bell icon** with unread count badge
- **Notification page** listing tickets with unread activity
- **Auto-purge** via cron with configurable lifetime
- **Email** (off by default; Drop Tickets settings, Notifications) — notifications are also emailed: assignments, @mentions and activity on watched tickets. Each person chooses on their account page: every notification (the default), one digest a day, or none. Notifications already read in the bell and reactions are not emailed. Every-notification emails go out at the end of the request (after the page is sent); cron sends leftovers and the daily digests, so the site needs cron running at least daily. Code: `drop_tickets.email.inc`.

### Slack integration

- New ticket notifications with project and assignee info
- Reassignment notifications on ticket update
- Silence checkbox on create form (when webhook is configured)
- Emoji reaction notifications (throttled: 1 per actor per ticket per 5 min)

### Project Mode

Context-preserving navigation — when viewing tickets from a report page,
"Back to [report]" links maintain the filter context.

## Requirements

Drop Tickets needs these modules. Link, Number and Taxonomy are part of Backdrop core:

- [Drop Suite](https://github.com/backdrop-contrib/drop_suite): projects, navigation, priority labels, reactions and the Drop page layout
- [Entity Plus](https://github.com/backdrop-contrib/entity_plus)
- [Color Field](https://github.com/backdrop-contrib/colorfield): colors for flag types
- Link, Number and Taxonomy

Set up a private files folder before using attachments. Without one, the ticket form leaves file uploads out and the Status report shows a warning.

## Installation

1. Install Drop Suite and the other modules listed above.
2. Install Drop Tickets using the [official Backdrop CMS instructions](https://docs.backdropcms.org/documentation/extend-with-modules).
3. Give the ticket permissions to the right roles at *Admin > People > Permissions*.
4. Change the settings at `drop/tickets/settings`.

## Upgrading from the old `droptickets` module

Drop Tickets used to be called `droptickets` and was part of Drop Suite Lab. Existing sites upgrade in place. Tickets, comments, attachments and web addresses don't change. Settings, permissions, dashboard blocks and saved state move to the new name.

1. Back up the database and the configuration files, and turn on maintenance mode.
2. Delete the old `droptickets` folder. Add this project and versions of Drop Suite and any Lab modules that expect `drop_tickets`, all in the same deployment. Don't enable or uninstall anything.
3. Run database updates. Until they finish, tickets are unavailable, but nothing is lost. A site that is several versions behind catches up in the same run.
4. If the site keeps configuration in version control, export it now, before the next configuration import. Importing the old files would undo the move.

After upgrading, change these yourself if the site has them:

- Settings in `settings.php` that start with `droptickets.` now start with `drop_tickets.`.
- Custom CSS: classes that started with `droptickets-` now start with `drop-tickets-`.
- Custom code: functions and hooks now start with `drop_tickets_`, for example `hook_drop_tickets_ticket_hidden()`.

The hidden module in `modules/droptickets` runs this upgrade. Leave it in place, and don't enable it.

## Permissions

- `access drop_tickets` — view and create tickets
- `administer drop_tickets` — full access to all tickets
- `flag drop_tickets` — flag/unflag tickets as priority (project_manager role)
- `close drop_tickets` — mark tickets as done (project_manager role)
- `delete drop_tickets` — delete tickets (project_manager role)

## Roles

- `team_member` (labelled Colleague) — basic ticket access; appears in assignee dropdowns
- `project_manager` — administrative ticket access (flag, close, delete)

## Configuration

- `drop/tickets/settings` — notification lifetime, stale days, flag limits,
  default watchers, emoji reactions toggle, Slack webhook URL

## Experimental features (via Drop Labs)

Some features are gated on Drop Labs and off by default. Install the
`drop_labs` module to expose the toggle UI at `drop/settings/labs`.

- **CSV import (JIRA format)** — adds `drop/tickets/import` for importing
  JIRA CSV exports. Maps only Summary → title and Description → body; does
  not import status, priority, assignee, dates, comments, or attachments.
  All rows land as open tasks at priority 3.

## Issues

Bugs and feature requests can be reported in the project's issue queue on GitHub.

## Current maintainers

- [Tim Erickson](https://github.com/stpaultim)

## License

This project is GPL v2 software. See the LICENSE.txt file in this directory for the complete text.
