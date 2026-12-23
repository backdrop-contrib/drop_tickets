/**
 * @file
 * Drop Tickets — datepicker, body toggle, inline status, activity log.
 * Emoji reactions are handled by the shared drop_suite.reactions.js behavior.
 */

(function ($) {
  Backdrop.behaviors.dropTicketsDatpicker = {
    attach: function (context, settings) {
      if (!$.fn.datepicker) { return; }
      $('.drop-tickets-datepicker', context).once('drop-tickets-datepicker').datepicker({
        dateFormat: 'yy-mm-dd',
        changeMonth: true,
        changeYear: true
      });
    }
  };
}(jQuery));

(function ($) {
  Backdrop.behaviors.dropticketBodyToggle = {
    attach: function (context, settings) {
      $('.drop-tickets-body--collapsible', context).once('body-toggle').each(function () {
        var $card  = $(this);
        var $inner = $card.find('.drop-tickets-body-inner');
        var $btn   = $card.find('.drop-tickets-body-toggle');

        // If content is short enough, hide the toggle and fade entirely.
        if ($inner[0].scrollHeight <= 400) {
          $btn.hide();
          $card.find('.drop-tickets-body-fade').hide();
          $inner.css('max-height', 'none');
          return;
        }

        $btn.on('click', function () {
          var expanded = $card.hasClass('is-expanded');
          $card.toggleClass('is-expanded', !expanded);
          $btn.attr('aria-expanded', String(!expanded));
          $btn.text(!expanded ? Backdrop.t('Collapse') : Backdrop.t('Expand'));
        });
      });
    }
  };
}(jQuery));

(function ($) {
  /**
   * Inline status select on the ticket view page.
   *
   * On change, POSTs the new status to the inline-status endpoint.
   * Updates the select's color class on success; reverts on failure.
   */
  Backdrop.behaviors.dropTicketsInlineStatus = {
    attach: function (context, settings) {
      $('.drop-tickets-status-select', context).once('drop-tickets-inline-status').on('change', function () {
        var $select   = $(this);
        var newStatus = $select.val();
        var oldStatus = $select.data('current-status') || $select.find('option[selected]').val();
        var endpoint  = $select.data('endpoint');
        var token     = $select.data('token');

        // Track the previous value for revert.
        if (!$select.data('current-status')) {
          $select.data('current-status', $select.find('option:selected').val());
        }
        var prevStatus = $select.data('current-status');

        $select.prop('disabled', true).addClass('drop-tickets-status-saving');

        $.ajax({
          url:  endpoint,
          type: 'POST',
          data: { status: newStatus, token: token },
          dataType: 'json',
          success: function (resp) {
            if (resp.ok) {
              // Update color class to match new status.
              $select.removeClass(function (i, cls) {
                return (cls.match(/drop-tickets-status--\S+/) || []).join(' ');
              });
              $select.addClass('drop-tickets-status--' + newStatus);
              $select.data('current-status', newStatus);
            }
            else {
              // Revert to previous value.
              $select.val(prevStatus);
              if (resp.message) {
                alert(resp.message);
              }
            }
          },
          error: function () {
            $select.val(prevStatus);
          },
          complete: function () {
            $select.prop('disabled', false).removeClass('drop-tickets-status-saving');
          }
        });
      });
    }
  };

  /**
   * Inline assignee select on the ticket view page.
   *
   * On change, POSTs the new assignee value to the inline-assignee endpoint.
   * Reverts on failure.
   */
  Backdrop.behaviors.dropTicketsInlineAssignee = {
    attach: function (context, settings) {
      $('.drop-tickets-assignee-select', context).once('drop-tickets-inline-assignee').on('change', function () {
        var $select  = $(this);
        var newVal   = $select.val();
        var prevVal  = $select.data('current');
        var endpoint = $select.data('endpoint');
        var token    = $select.data('token');

        $select.prop('disabled', true).addClass('drop-tickets-saving');

        $.ajax({
          url:      endpoint,
          type:     'POST',
          data:     { assignee: newVal, token: token },
          dataType: 'json',
          success: function (resp) {
            if (resp.ok) {
              $select.data('current', newVal);
            }
            else {
              $select.val(prevVal);
              if (resp.message) { alert(resp.message); }
            }
          },
          error: function () {
            $select.val(prevVal);
          },
          complete: function () {
            $select.prop('disabled', false).removeClass('drop-tickets-saving');
          }
        });
      });
    }
  };

  /**
   * Inline priority select on the ticket view page.
   *
   * On change, POSTs the new priority to the inline-priority endpoint.
   * Updates the color class on success; reverts on failure.
   */
  Backdrop.behaviors.dropTicketsInlinePriority = {
    attach: function (context, settings) {
      $('.drop-tickets-priority-select', context).once('drop-tickets-inline-priority').on('change', function () {
        var $select  = $(this);
        var newVal   = $select.val();
        var prevVal  = $select.data('current');
        var endpoint = $select.data('endpoint');
        var token    = $select.data('token');

        $select.prop('disabled', true).addClass('drop-tickets-saving');

        $.ajax({
          url:      endpoint,
          type:     'POST',
          data:     { priority: newVal, token: token },
          dataType: 'json',
          success: function (resp) {
            if (resp.ok) {
              $select.data('current', newVal);
              // Update priority color class.
              $select.removeClass(function (i, cls) {
                return (cls.match(/drop-priority-\S+/) || []).join(' ');
              });
              var classMap = {0: 'none', 1: 'low', 2: 'normal', 3: 'high', 4: 'critical'};
              if (classMap[newVal]) {
                $select.addClass('drop-priority-' + classMap[newVal]);
              }
            }
            else {
              $select.val(prevVal);
              if (resp.message) { alert(resp.message); }
            }
          },
          error: function () {
            $select.val(prevVal);
          },
          complete: function () {
            $select.prop('disabled', false).removeClass('drop-tickets-saving');
          }
        });
      });
    }
  };

  /**
   * Inline tag editor on the ticket view page.
   *
   * Picking an existing tag (datalist) and pressing Enter or leaving the
   * field adds it; the x on a chip removes it. Established tags only.
   */
  Backdrop.behaviors.dropTicketsInlineTags = {
    attach: function (context, settings) {
      $('.drop-tickets-tags-editor', context).once('drop-tickets-inline-tags').each(function () {
        var $editor = $(this);
        var $chips  = $editor.find('.drop-tickets-tags');
        var $input  = $editor.find('.drop-tickets-tags-input');
        var $msg    = $editor.find('.drop-tickets-tags-message');

        function send(data) {
          $editor.addClass('drop-tickets-saving');
          $msg.text('');
          data.token = $editor.data('token');
          $.ajax({
            url:      $editor.data('endpoint'),
            type:     'POST',
            data:     data,
            dataType: 'json',
            success: function (resp) {
              if (resp.ok) {
                $chips.html(resp.html);
                $input.val('');
              }
              else {
                $msg.text(resp.message || Backdrop.t('Could not save the tags.'));
              }
            },
            error: function () {
              $msg.text(Backdrop.t('Could not save the tags. Reload the page and try again.'));
            },
            complete: function () {
              $editor.removeClass('drop-tickets-saving');
            }
          });
        }

        function addFromInput() {
          var name = $.trim($input.val());
          if (name) {
            send({op: 'add', name: name});
          }
        }

        $input.on('keydown', function (e) {
          if (e.which === 13) {
            e.preventDefault();
            addFromInput();
          }
        });
        // Fires when a datalist option is picked or the field loses focus.
        $input.on('change', addFromInput);

        $chips.on('click', '.drop-tickets-tag-remove', function (e) {
          e.preventDefault();
          send({op: 'remove', tid: $(this).closest('.drop-tickets-tag').data('tid')});
        });
      });
    }
  };

  /**
   * Documents card on the ticket page: add and remove links without editing
   * the ticket.
   *
   * "+ Add document" opens a URL and title row; Enter or Add saves, the row
   * stays open for the next link, Escape or Done closes it. The x on a row
   * removes the link (the document itself is untouched).
   */
  Backdrop.behaviors.dropTicketsInlineDocuments = {
    attach: function (context, settings) {
      $('.drop-tickets-documents-card[data-endpoint]', context).once('drop-tickets-inline-documents').each(function () {
        var $card   = $(this);
        var $panel  = $card.find('.drop-tickets-documents-add');
        var $toggle = $card.find('.drop-tickets-documents-toggle');
        var $url    = $card.find('.drop-tickets-documents-url');
        var $name   = $card.find('.drop-tickets-documents-name');
        var $msg    = $card.find('.drop-tickets-documents-message');
        var $undo   = $card.find('.drop-tickets-documents-undo');
        var removed = [];
        var undoTimer = null;

        // Shows "Removed ... Undo" for a while after links are removed. Each
        // new removal joins the same undo, and restarts the timer.
        function showUndo() {
          var label = removed.length === 1
            ? Backdrop.t('Removed') + ' \u201c' + removed[0].shown + '\u201d.'
            : Backdrop.t('Removed') + ' ' + removed.length + ' ' + Backdrop.t('links') + '.';
          $undo.empty()
            .append($('<span></span>').text(label + ' '))
            .append($('<button type="button" class="drop-tickets-documents-undo-button"></button>').text(Backdrop.t('Undo')))
            .prop('hidden', false);
          clearTimeout(undoTimer);
          undoTimer = setTimeout(hideUndo, 10000);
        }

        function hideUndo() {
          clearTimeout(undoTimer);
          removed = [];
          $undo.prop('hidden', true).empty();
        }

        function openPanel() {
          $panel.prop('hidden', false);
          $toggle.attr('aria-expanded', 'true');
          $url.focus();
        }

        function closePanel() {
          $panel.prop('hidden', true);
          $toggle.attr('aria-expanded', 'false').focus();
          $msg.text('');
        }

        function send(data, onDone, onFail) {
          $card.addClass('drop-tickets-saving');
          $msg.text('');
          data.token = $card.data('token');
          $.ajax({
            url:      $card.data('endpoint'),
            type:     'POST',
            data:     data,
            dataType: 'json',
            success: function (resp) {
              if (resp.ok) {
                $card.find('.drop-tickets-documents-body').html(resp.html);
                $card.find('.drop-tickets-documents-count').text('(' + resp.count + ')');
                if (onDone) { onDone(); }
              }
              else {
                $msg.text(resp.message || Backdrop.t('Could not save the link.'));
                if (onFail) { onFail(); }
              }
            },
            error: function () {
              $msg.text(Backdrop.t('Could not save the link. Reload the page and try again.'));
              if (onFail) { onFail(); }
            },
            complete: function () {
              $card.removeClass('drop-tickets-saving');
            }
          });
        }

        function add() {
          var url = $.trim($url.val());
          if (!url) {
            $msg.text(Backdrop.t('Paste a link first.'));
            $url.focus();
            return;
          }
          send({op: 'add', url: url, title: $.trim($name.val())}, function () {
            $url.val('');
            $name.val('');
            $url.focus();
          });
        }

        $toggle.on('click', function () {
          if ($panel.prop('hidden')) { openPanel(); } else { closePanel(); }
        });
        $card.find('.drop-tickets-documents-close').on('click', closePanel);
        $card.find('.drop-tickets-documents-save').on('click', add);
        $panel.on('keydown', 'input', function (e) {
          if (e.which === 13) {
            e.preventDefault();
            add();
          }
          else if (e.which === 27) {
            e.preventDefault();
            closePanel();
          }
        });

        // The list is replaced after every save, so listen on the body.
        // A removal can be undone for a few seconds: Undo adds the links
        // back (at the end of the list) with the titles they had.
        $card.find('.drop-tickets-documents-body').on('click', '.drop-tickets-document-remove', function (e) {
          e.preventDefault();
          var $row = $(this).closest('.drop-tickets-document');
          var gone = {
            url:   $row.attr('data-url'),
            title: $row.attr('data-title') || '',
            shown: $row.find('.drop-tickets-document-title').text()
          };
          send({op: 'remove', url: gone.url}, function () {
            removed.push(gone);
            showUndo();
          });
        });

        $undo.on('click', '.drop-tickets-documents-undo-button', function () {
          var queue = removed.slice();
          hideUndo();
          (function restore() {
            var next = queue.shift();
            if (next) {
              send({op: 'add', url: next.url, title: next.title}, restore);
            }
          })();
        });
      });
    }
  };

  /**
   * Review / triage toggle buttons.
   *
   * POSTs to the toggle endpoint and updates the button + row class in place
   * so the user can work through the list without page reloads.
   */
  Backdrop.behaviors.dropticketReview = {
    attach: function (context, settings) {
      $('.drop-tickets-review-btn', context).once('drop-tickets-review').on('click', function () {
        var $btn = $(this);
        var $row = $btn.closest('tr');
        var url  = $btn.data('url');

        $btn.prop('disabled', true);

        $.post(url, function (data) {
          if (data.reviewed) {
            $btn.addClass('drop-tickets-review-btn--done')
                .attr('title', Backdrop.t('Reviewed \u2014 click to unmark'));
            $row.addClass('drop-tickets-review-row--done');
          }
          else {
            $btn.removeClass('drop-tickets-review-btn--done')
                .attr('title', Backdrop.t('Mark as reviewed'));
            $row.removeClass('drop-tickets-review-row--done');
          }
        }, 'json').always(function () {
          $btn.prop('disabled', false);
        });
      });
    }
  };

}(jQuery));

(function ($) {
  /**
   * Toggle activity events in the ticket timeline.
   */
  Backdrop.behaviors.dropTicketsActivityToggle = {
    attach: function (context, settings) {
      $('.drop-tickets-toggle-events', context).once('activity-toggle').on('click', function () {
        var $btn      = $(this);
        var $timeline = $btn.closest('.drop-tickets-view-main');
        var hidden    = $timeline.hasClass('drop-tickets-events-hidden');
        if (hidden) {
          $timeline.removeClass('drop-tickets-events-hidden');
          $btn.text($btn.data('label-hide'));
        }
        else {
          $timeline.addClass('drop-tickets-events-hidden');
          $btn.text($btn.data('label-show'));
        }
      });
    }
  };
}(jQuery));

(function ($) {
  /**
   * Image lightbox for ticket body and comment images.
   *
   * Clicking any image inside .drop-tickets-body-inner or
   * .drop-tickets-comment-body opens it in a fullscreen overlay.
   * Zoom in/out via +/- buttons, mouse wheel, or +/- keyboard keys.
   * Close by clicking the overlay background, the × button, or pressing Escape.
   */
  Backdrop.behaviors.dropticketImageLightbox = {
    attach: function (context, settings) {
      // Build the lightbox DOM once, on first attach.
      if (!$('#drop-tickets-lightbox').length) {
        var $lb = $(
          '<div id="drop-tickets-lightbox" class="drop-tickets-lightbox" role="dialog" aria-modal="true">' +
            '<div class="drop-tickets-lightbox-toolbar">' +
              '<button class="drop-tickets-lightbox-zoom-out" aria-label="' + Backdrop.t('Zoom out') + '">&#8722;</button>' +
              '<span class="drop-tickets-lightbox-zoom-level">100%</span>' +
              '<button class="drop-tickets-lightbox-zoom-in"  aria-label="' + Backdrop.t('Zoom in') + '">&#43;</button>' +
              '<button class="drop-tickets-lightbox-zoom-reset" aria-label="' + Backdrop.t('Reset zoom') + '">' + Backdrop.t('Reset') + '</button>' +
              '<button class="drop-tickets-lightbox-close" aria-label="' + Backdrop.t('Close') + '">&times;</button>' +
            '</div>' +
            '<div class="drop-tickets-lightbox-stage">' +
              '<img src="" alt="" />' +
            '</div>' +
          '</div>'
        );
        $('body').append($lb);

        var scale     = 1;
        var STEP      = 0.25;
        var MIN_SCALE = 0.25;
        var MAX_SCALE = 4;

        function applyZoom() {
          $lb.find('.drop-tickets-lightbox-stage img').css('transform', 'scale(' + scale + ')');
          $lb.find('.drop-tickets-lightbox-zoom-level').text(Math.round(scale * 100) + '%');
        }

        function zoomIn() {
          scale = Math.min(MAX_SCALE, +(scale + STEP).toFixed(2));
          applyZoom();
        }

        function zoomOut() {
          scale = Math.max(MIN_SCALE, +(scale - STEP).toFixed(2));
          applyZoom();
        }

        function resetZoom() {
          scale = 1;
          applyZoom();
        }

        function openLightbox(src, alt) {
          resetZoom();
          $lb.find('.drop-tickets-lightbox-stage img').attr({ src: src, alt: alt });
          $lb.addClass('is-open');
        }

        function closeLightbox() {
          $lb.removeClass('is-open');
        }

        // Zoom buttons.
        $lb.find('.drop-tickets-lightbox-zoom-in').on('click', function (e) {
          e.stopPropagation();
          zoomIn();
        });
        $lb.find('.drop-tickets-lightbox-zoom-out').on('click', function (e) {
          e.stopPropagation();
          zoomOut();
        });
        $lb.find('.drop-tickets-lightbox-zoom-reset').on('click', function (e) {
          e.stopPropagation();
          resetZoom();
        });

        // Close button.
        $lb.find('.drop-tickets-lightbox-close').on('click', function (e) {
          e.stopPropagation();
          closeLightbox();
        });

        // Close on overlay background click (not toolbar, not image).
        $lb.on('click', function (e) {
          if ($(e.target).is('#drop-tickets-lightbox, .drop-tickets-lightbox-stage')) {
            closeLightbox();
          }
        });

        // Mouse wheel zoom.
        $lb[0].addEventListener('wheel', function (e) {
          if (!$lb.hasClass('is-open')) { return; }
          e.preventDefault();
          if (e.deltaY < 0) { zoomIn(); } else { zoomOut(); }
        }, { passive: false });

        // Keyboard shortcuts.
        $(document).on('keydown.dropticket-lightbox', function (e) {
          if (!$lb.hasClass('is-open')) { return; }
          if (e.key === 'Escape')               { closeLightbox(); }
          else if (e.key === '+' || e.key === '=') { zoomIn(); }
          else if (e.key === '-')               { zoomOut(); }
          else if (e.key === '0')               { resetZoom(); }
        });

        // Expose openLightbox so the click handler below can use it.
        $lb.data('open', openLightbox);
      }

      // Attach click handler to images in body and comment areas.
      $('.drop-tickets-body-inner img, .drop-tickets-comment-body img', context)
        .once('dropticket-lightbox')
        .on('click', function () {
          var $img = $(this);
          $('#drop-tickets-lightbox').data('open')($img.attr('src'), $img.attr('alt') || '');
        });
    }
  };
}(jQuery));

/**
 * Comment popover: shows the latest comment body on hover / focus of any
 * element carrying the .has-popover class with data-popover-body /
 * data-popover-meta attributes.
 */
(function ($) {
  var $pop = null;

  function ensurePopover() {
    if ($pop) { return $pop; }
    $pop = $('<div class="drop-tickets-popover" role="tooltip" aria-hidden="true">'
      + '<div class="drop-tickets-popover-count"></div>'
      + '<div class="drop-tickets-popover-body"></div>'
      + '<div class="drop-tickets-popover-meta"></div>'
      + '</div>');
    $('body').append($pop);
    return $pop;
  }

  function showPopover(el) {
    var $el = $(el);
    var body  = $el.attr('data-popover-body') || '';
    var meta  = $el.attr('data-popover-meta') || '';
    var count = $el.attr('data-popover-count') || '';
    if (!body) { return; }

    var $p = ensurePopover();
    $p.find('.drop-tickets-popover-count').text(count).toggle(!!count);
    $p.find('.drop-tickets-popover-body').text(body);
    $p.find('.drop-tickets-popover-meta').text(meta).toggle(!!meta);

    // Position above the trigger, clamped to viewport.
    var rect = el.getBoundingClientRect();
    $p.css({ visibility: 'hidden', display: 'block', left: 0, top: 0 });
    var pw = $p.outerWidth();
    var ph = $p.outerHeight();
    var margin = 8;
    var left = rect.left + window.pageXOffset + (rect.width / 2) - (pw / 2);
    var top  = rect.top  + window.pageYOffset - ph - margin;
    // Clamp horizontally.
    var maxLeft = window.pageXOffset + document.documentElement.clientWidth - pw - margin;
    if (left < margin) { left = margin; }
    if (left > maxLeft) { left = maxLeft; }
    // Flip below if no room above.
    if (top < window.pageYOffset + margin) {
      top = rect.bottom + window.pageYOffset + margin;
      $p.addClass('drop-tickets-popover--below');
    }
    else {
      $p.removeClass('drop-tickets-popover--below');
    }
    $p.css({ left: left + 'px', top: top + 'px', visibility: 'visible' });
    $p.attr('aria-hidden', 'false');
  }

  function hidePopover() {
    if (!$pop) { return; }
    $pop.hide().attr('aria-hidden', 'true');
  }

  Backdrop.behaviors.dropTicketsCommentPopover = {
    attach: function (context, settings) {
      $('.has-popover', context).once('drop-tickets-popover').each(function () {
        var el = this;
        $(el).on('mouseenter focus', function () { showPopover(el); });
        $(el).on('mouseleave blur',  function () { hidePopover(); });
      });
    }
  };
}(jQuery));

/**
 * Display menu: the button opens and closes the list; an outside click or
 * Escape closes it. Without this script the list stays visible as plain links.
 */
(function ($) {
  'use strict';

  function setOpen($menu, open) {
    var $button = $menu.find('.drop-tickets-display-menu__button');
    $button.attr('aria-expanded', open ? 'true' : 'false');
    $menu.find('.drop-tickets-display-menu__list').prop('hidden', !open);
  }

  Backdrop.behaviors.dropTicketsDisplayMenu = {
    attach: function (context) {
      $('.drop-tickets-display-menu', context).once('drop-tickets-display-menu').each(function () {
        var $menu = $(this);
        $menu.addClass('is-js');
        setOpen($menu, false);
        $menu.find('.drop-tickets-display-menu__button').on('click', function (event) {
          event.stopPropagation();
          setOpen($menu, $(this).attr('aria-expanded') !== 'true');
        });
        $menu.on('click', function (event) {
          event.stopPropagation();
        });
      });
    }
  };

  $(document).on('click.dropTicketsDisplay', function () {
    $('.drop-tickets-display-menu.is-js').each(function () {
      setOpen($(this), false);
    });
  });
  $(document).on('keydown.dropTicketsDisplay', function (event) {
    if (event.which === 27) {
      $('.drop-tickets-display-menu.is-js').each(function () {
        setOpen($(this), false);
      });
    }
  });
})(jQuery);

(function ($) {
  /**
   * Inline type select on the ticket view page.
   *
   * On change, POSTs the new type to the inline-type endpoint. The type changes
   * the badge, the page tint and other type-dependent parts, so the page
   * reloads on success; reverts on failure.
   */
  Backdrop.behaviors.dropTicketsInlineType = {
    attach: function (context, settings) {
      $('.drop-tickets-type-inline-select', context).once('drop-tickets-inline-type').on('change', function () {
        var $select = $(this);
        var newVal  = $select.val();
        var prevVal = $select.data('current');

        $select.prop('disabled', true).addClass('drop-tickets-saving');

        $.ajax({
          url:      $select.data('endpoint'),
          type:     'POST',
          data:     { type: newVal, token: $select.data('token') },
          dataType: 'json',
          success: function (resp) {
            if (resp.ok) {
              window.location.reload();
              return;
            }
            $select.val(prevVal);
            if (resp.message) { alert(resp.message); }
          },
          error: function () {
            $select.val(prevVal);
          },
          complete: function () {
            $select.prop('disabled', false).removeClass('drop-tickets-saving');
          }
        });
      });
    }
  };

  /**
   * Inline due date input on the ticket view page.
   *
   * On change, POSTs the date (or an empty value to clear it) to the
   * inline-due endpoint; reverts on failure.
   */
  Backdrop.behaviors.dropTicketsInlineDue = {
    attach: function (context, settings) {
      $('.drop-tickets-due-input', context).once('drop-tickets-inline-due').on('change', function () {
        var $input  = $(this);
        var newVal  = $input.val();
        var prevVal = $input.data('current');

        $input.prop('disabled', true).addClass('drop-tickets-saving');

        $.ajax({
          url:      $input.data('endpoint'),
          type:     'POST',
          data:     { due: newVal, token: $input.data('token') },
          dataType: 'json',
          success: function (resp) {
            if (resp.ok) {
              $input.data('current', resp.due);
            }
            else {
              $input.val(prevVal);
              if (resp.message) { alert(resp.message); }
            }
          },
          error: function () {
            $input.val(prevVal);
          },
          complete: function () {
            $input.prop('disabled', false).removeClass('drop-tickets-saving');
          }
        });
      });
    }
  };
}(jQuery));
