# Drop Tickets

Drop Tickets is an extension of [Drop Suite](https://github.com/backdrop-contrib/drop_suite) for [Backdrop CMS](https://backdropcms.org). It adds lightweight ticket tracking for small organizations: per-project ticket numbering, a kanban board, watcher notifications and Slack integration.

**There is no release yet, but I hope to have one soon.** Feedback is welcome and appreciated, especially in the [Discussions section](https://github.com/backdrop-contrib/drop_tickets/discussions) on GitHub. To my knowledge, I'm the only one using Drop Tickets with real data right now. If you want to make real use of it before there is a release, please let me know there. That will speed things along.

## Features

### Tickets

- **Per-project numbering** — tickets get labels like `PROJ-42` based on
  project prefix
- **Types**: bug, feature, task, improvement, discussion, milestone
- **Statuses**: icebox, open, todo, in_progress, in_review, blocked, done, closed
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
- **Kanban board** (`drop/tickets/kanban`) — drag cards between columns to change
  their status, with a project filter
- **Per-member page** (`drop/tickets/member/{uid}`) — owned and assigned tickets
- **Stale tickets report** — configurable staleness threshold
- **Flagged tickets** — PM-set priority flags visible to everyone
- **Discussion tickets** — separate tab for discussions

### Notifications

- **Watchers** — per-ticket subscriber list
- **Bell icon** with unread count badge
- **Emoji reactions** notify the author in the bell, at most once per person per ticket every 5 minutes
- **Notification page** listing tickets with unread activity
- **Auto-purge** via cron with configurable lifetime
- **Email** (off by default; Drop Tickets settings, Notifications) — notifications are also emailed: assignments, @mentions and activity on watched tickets. Each person chooses on their account page: every notification (the default), one digest a day, or none. Notifications already read in the bell and reactions are not emailed. Every-notification emails go out at the end of the request (after the page is sent); cron sends leftovers and the daily digests, so the site needs cron running at least daily. Code: `drop_tickets.email.inc`.

### Slack integration

Built in and optional. It is off until you add a Slack webhook URL in `drop/tickets/settings`.

- New ticket notifications with project and assignee info
- Reassignment notifications on ticket update
- Silence checkbox on create form (when webhook is configured)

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

## Getting started

1. **Add a project** at `drop/projects/add`. Give it a short ticket prefix, such as `WEB`, and its tickets are numbered WEB-1, WEB-2 and so on.
2. **Give people access.** Add the *Colleague* role to the account of everyone who will work on tickets, or *Project Manager* for people who also flag, close and delete tickets. Tickets can then be assigned to them.
3. **Add a ticket** at `drop/tickets/add`. Only the title is required.
4. **Follow the work** in the ticket list at `drop/tickets` or on the board at `drop/tickets/kanban`. Drag a card to another column to change its status.
5. **Adjust it later.** The default statuses are fine to start with. Statuses, email notifications and Slack are all in `drop/tickets/settings`.

Just want to look around? On a test site, enable Drop Start (included with Drop Suite) and go to `drop/start`. It walks you through setup and can fill the site with sample projects and tickets.

## Permissions

- `access drop_tickets` — view and create tickets
- `done drop_tickets` — mark tickets as done
- `flag drop_tickets` — flag and unflag tickets as priority
- `close drop_tickets` — close tickets, the last step after done
- `delete drop_tickets` — delete tickets
- `administer drop_tickets` — full access to all tickets, and the settings

## Roles

Drop Suite adds these roles on a new site, and installing Drop Tickets gives them their ticket permissions:

- **Colleague** (`team_member`) — view and create tickets, and mark them as done
- **Project Manager** (`project_manager`) — also flag, close and delete tickets

You can change these or use your own roles: anyone with a role that has `access drop_tickets` can be assigned tickets. If a site has no Project Manager role, give those permissions to whichever role manages the projects.

## Configuration

- `drop/tickets/settings` — notification lifetime, stale days, flag limits,
  default watchers, emoji reactions toggle, Slack webhook URL

## Experimental features

These features work but are limited, and may change or be removed. They are off by default and have no switch in the settings pages yet.

- **CSV import (JIRA format)**: adds a page at `drop/tickets/import` that creates one ticket per row of a JIRA CSV export. Only the title (Summary) and description are imported, not status, priority, assignee, dates, comments or attachments. Every row becomes an open task at priority 3. To turn it on, add this line to `settings.php` and clear the caches:

  ```php
  $config['drop_tickets.settings']['import_enabled'] = TRUE;
  ```

## Upgrading from the old `droptickets` module

This section is only for sites that already use the older `droptickets` module. On a new site, skip it. Existing sites upgrade in place. Tickets, comments, attachments and web addresses don't change. Settings, permissions, dashboard blocks and saved state move to the new name.

1. Back up the database and the configuration files, and turn on maintenance mode.
2. Delete the old `droptickets` folder. Add this project, and versions of Drop Suite and any other Drop modules on the site that expect `drop_tickets`, all in the same deployment. Don't enable or uninstall anything.
3. Run database updates. Until they finish, tickets are unavailable, but nothing is lost. A site that is several versions behind catches up in the same run.
4. If the site keeps configuration in version control, export it now, before the next configuration import. Importing the old files would undo the move.

After upgrading, change these yourself if the site has them:

- Settings in `settings.php` that start with `droptickets.` now start with `drop_tickets.`.
- Custom CSS: classes that started with `droptickets-` now start with `drop-tickets-`.
- Custom code: functions and hooks now start with `drop_tickets_`, for example `hook_drop_tickets_ticket_hidden()`.

The hidden module in `modules/droptickets` runs this upgrade. Leave it in place, and don't enable it.

## Issues and feedback

- Report bugs and request features in the [issue queue](https://github.com/backdrop-contrib/drop_tickets/issues).
- Share feedback, questions and ideas in [Discussions](https://github.com/backdrop-contrib/drop_tickets/discussions).

## Current maintainers

- [Tim Erickson](https://github.com/stpaultim)

## Credits

Development supported by Simplo (by Triplo) - https://simplo.site

## License

This project is GPL v2 software. See the LICENSE.txt file in this directory for the complete text.
