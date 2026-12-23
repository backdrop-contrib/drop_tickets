<?php
/**
 * @file
 * Hooks provided by Drop Tickets.
 */

/**
 * @addtogroup hooks
 * @{
 */

/**
 * Hides a ticket from a person.
 *
 * Asked by drop_tickets_ticket_hidden(), which drop_tickets_ticket_access()
 * (view, update, delete), drop_tickets_comment_access(), the close and done
 * access callbacks and the ticket paths that only check a permission all
 * use. A ticket that any module hides is closed to that person whatever
 * their permissions, "administer drop_tickets" included.
 *
 * Lists are separate: they run queries, so also hide the ticket there with
 * hook_query_drop_ticket_access_alter() (every user-facing ticket query is
 * tagged 'drop_ticket_access'; Views on tickets get the tag from Entity
 * Plus). The two must give the same answer.
 *
 * The same answer is used for what is sent out. No bell notification is
 * created for a person the ticket is hidden from (drop_tickets_notify_create()),
 * an @mention of them is not delivered and the author is warned
 * (drop_tickets_notify_mentions()), the comment box's name list leaves them
 * out, and a ticket hidden from an anonymous visitor is not posted to the
 * shared Slack channel (drop_tickets_ticket_is_private()).
 *
 * @param DropTicket $ticket
 *   The saved ticket.
 * @param object $account
 *   The person asking.
 *
 * @return bool
 *   TRUE to hide the ticket from this person. Anything else leaves the
 *   decision to the permissions.
 */
function hook_drop_tickets_ticket_hidden($ticket, $account) {
  return mymodule_ticket_is_secret($ticket) && !mymodule_may_see_secrets($account);
}

/**
 * @} End of "addtogroup hooks".
 */
