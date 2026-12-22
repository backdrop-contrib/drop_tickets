/**
 * @file
 * DropTickets — datepicker, body toggle, inline status, activity log.
 * Emoji reactions are handled by the shared drop_suite.reactions.js behavior.
 */

(function ($) {
  Backdrop.behaviors.dropticketsTypeProjectToggle = {
    attach: function (context, settings) {
      var $type = $('.droptickets-type-select', context).once('type-project-toggle');
      if (!$type.length) { return; }
      var $projectItem = $type.closest('.droptickets-form-sidebar').find('.form-item-pid');

      function toggleProject() {
        if ($type.val() === 'discussion') {
          $projectItem.hide();
        } else {
          $projectItem.show();
        }
      }

      toggleProject();
      $type.on('change', toggleProject);
    }
  };
}(jQuery));
(function ($) {
  Backdrop.behaviors.dropticketsDatpicker = {
    attach: function (context, settings) {
      if (!$.fn.datepicker) { return; }
      $('.droptickets-datepicker', context).once('droptickets-datepicker').datepicker({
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
      $('.droptickets-body--collapsible', context).once('body-toggle').each(function () {
        var $card  = $(this);
        var $inner = $card.find('.droptickets-body-inner');
        var $btn   = $card.find('.droptickets-body-toggle');

        // If content is short enough, hide the toggle and fade entirely.
        if ($inner[0].scrollHeight <= 400) {
          $btn.hide();
          $card.find('.droptickets-body-fade').hide();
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
  Backdrop.behaviors.dropticketsInlineStatus = {
    attach: function (context, settings) {
      $('.droptickets-status-select', context).once('droptickets-inline-status').on('change', function () {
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

        $select.prop('disabled', true).addClass('droptickets-status-saving');

        $.ajax({
          url:  endpoint,
          type: 'POST',
          data: { status: newStatus, token: token },
          dataType: 'json',
          success: function (resp) {
            if (resp.ok) {
              // Update color class to match new status.
              $select.removeClass(function (i, cls) {
                return (cls.match(/droptickets-status--\S+/) || []).join(' ');
              });
              $select.addClass('droptickets-status--' + newStatus);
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
            $select.prop('disabled', false).removeClass('droptickets-status-saving');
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
  Backdrop.behaviors.dropticketsInlineAssignee = {
    attach: function (context, settings) {
      $('.droptickets-assignee-select', context).once('droptickets-inline-assignee').on('change', function () {
        var $select  = $(this);
        var newVal   = $select.val();
        var prevVal  = $select.data('current');
        var endpoint = $select.data('endpoint');
        var token    = $select.data('token');

        $select.prop('disabled', true).addClass('droptickets-saving');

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
            $select.prop('disabled', false).removeClass('droptickets-saving');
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
  Backdrop.behaviors.dropticketsInlinePriority = {
    attach: function (context, settings) {
      $('.droptickets-priority-select', context).once('droptickets-inline-priority').on('change', function () {
        var $select  = $(this);
        var newVal   = $select.val();
        var prevVal  = $select.data('current');
        var endpoint = $select.data('endpoint');
        var token    = $select.data('token');

        $select.prop('disabled', true).addClass('droptickets-saving');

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
            $select.prop('disabled', false).removeClass('droptickets-saving');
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
  Backdrop.behaviors.dropticketsInlineTags = {
    attach: function (context, settings) {
      $('.droptickets-tags-editor', context).once('droptickets-inline-tags').each(function () {
        var $editor = $(this);
        var $chips  = $editor.find('.droptickets-tags');
        var $input  = $editor.find('.droptickets-tags-input');
        var $msg    = $editor.find('.droptickets-tags-message');

        function send(data) {
          $editor.addClass('droptickets-saving');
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
              $editor.removeClass('droptickets-saving');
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

        $chips.on('click', '.droptickets-tag-remove', function (e) {
          e.preventDefault();
          send({op: 'remove', tid: $(this).closest('.droptickets-tag').data('tid')});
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
  Backdrop.behaviors.dropticketsInlineDocuments = {
    attach: function (context, settings) {
      $('.droptickets-documents-card[data-endpoint]', context).once('droptickets-inline-documents').each(function () {
        var $card   = $(this);
        var $panel  = $card.find('.droptickets-documents-add');
        var $toggle = $card.find('.droptickets-documents-toggle');
        var $url    = $card.find('.droptickets-documents-url');
        var $name   = $card.find('.droptickets-documents-name');
        var $msg    = $card.find('.droptickets-documents-message');
        var $undo   = $card.find('.droptickets-documents-undo');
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
            .append($('<button type="button" class="droptickets-documents-undo-button"></button>').text(Backdrop.t('Undo')))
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
          $card.addClass('droptickets-saving');
          $msg.text('');
          data.token = $card.data('token');
          $.ajax({
            url:      $card.data('endpoint'),
            type:     'POST',
            data:     data,
            dataType: 'json',
            success: function (resp) {
              if (resp.ok) {
                $card.find('.droptickets-documents-body').html(resp.html);
                $card.find('.droptickets-documents-count').text('(' + resp.count + ')');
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
              $card.removeClass('droptickets-saving');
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
        $card.find('.droptickets-documents-close').on('click', closePanel);
        $card.find('.droptickets-documents-save').on('click', add);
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
        $card.find('.droptickets-documents-body').on('click', '.droptickets-document-remove', function (e) {
          e.preventDefault();
          var $row = $(this).closest('.droptickets-document');
          var gone = {
            url:   $row.attr('data-url'),
            title: $row.attr('data-title') || '',
            shown: $row.find('.droptickets-document-title').text()
          };
          send({op: 'remove', url: gone.url}, function () {
            removed.push(gone);
            showUndo();
          });
        });

        $undo.on('click', '.droptickets-documents-undo-button', function () {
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
      $('.droptickets-review-btn', context).once('droptickets-review').on('click', function () {
        var $btn = $(this);
        var $row = $btn.closest('tr');
        var url  = $btn.data('url');

        $btn.prop('disabled', true);

        $.post(url, function (data) {
          if (data.reviewed) {
            $btn.addClass('droptickets-review-btn--done')
                .attr('title', Backdrop.t('Reviewed \u2014 click to unmark'));
            $row.addClass('droptickets-review-row--done');
          }
          else {
            $btn.removeClass('droptickets-review-btn--done')
                .attr('title', Backdrop.t('Mark as reviewed'));
            $row.removeClass('droptickets-review-row--done');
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
  Backdrop.behaviors.dropticketsActivityToggle = {
    attach: function (context, settings) {
      $('.droptickets-toggle-events', context).once('activity-toggle').on('click', function () {
        var $btn      = $(this);
        var $timeline = $btn.closest('.droptickets-view-main');
        var hidden    = $timeline.hasClass('droptickets-events-hidden');
        if (hidden) {
          $timeline.removeClass('droptickets-events-hidden');
          $btn.text($btn.data('label-hide'));
        }
        else {
          $timeline.addClass('droptickets-events-hidden');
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
   * Clicking any image inside .droptickets-body-inner or
   * .droptickets-comment-body opens it in a fullscreen overlay.
   * Zoom in/out via +/- buttons, mouse wheel, or +/- keyboard keys.
   * Close by clicking the overlay background, the × button, or pressing Escape.
   */
  Backdrop.behaviors.dropticketImageLightbox = {
    attach: function (context, settings) {
      // Build the lightbox DOM once, on first attach.
      if (!$('#droptickets-lightbox').length) {
        var $lb = $(
          '<div id="droptickets-lightbox" class="droptickets-lightbox" role="dialog" aria-modal="true">' +
            '<div class="droptickets-lightbox-toolbar">' +
              '<button class="droptickets-lightbox-zoom-out" aria-label="' + Backdrop.t('Zoom out') + '">&#8722;</button>' +
              '<span class="droptickets-lightbox-zoom-level">100%</span>' +
              '<button class="droptickets-lightbox-zoom-in"  aria-label="' + Backdrop.t('Zoom in') + '">&#43;</button>' +
              '<button class="droptickets-lightbox-zoom-reset" aria-label="' + Backdrop.t('Reset zoom') + '">' + Backdrop.t('Reset') + '</button>' +
              '<button class="droptickets-lightbox-close" aria-label="' + Backdrop.t('Close') + '">&times;</button>' +
            '</div>' +
            '<div class="droptickets-lightbox-stage">' +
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
          $lb.find('.droptickets-lightbox-stage img').css('transform', 'scale(' + scale + ')');
          $lb.find('.droptickets-lightbox-zoom-level').text(Math.round(scale * 100) + '%');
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
          $lb.find('.droptickets-lightbox-stage img').attr({ src: src, alt: alt });
          $lb.addClass('is-open');
        }

        function closeLightbox() {
          $lb.removeClass('is-open');
        }

        // Zoom buttons.
        $lb.find('.droptickets-lightbox-zoom-in').on('click', function (e) {
          e.stopPropagation();
          zoomIn();
        });
        $lb.find('.droptickets-lightbox-zoom-out').on('click', function (e) {
          e.stopPropagation();
          zoomOut();
        });
        $lb.find('.droptickets-lightbox-zoom-reset').on('click', function (e) {
          e.stopPropagation();
          resetZoom();
        });

        // Close button.
        $lb.find('.droptickets-lightbox-close').on('click', function (e) {
          e.stopPropagation();
          closeLightbox();
        });

        // Close on overlay background click (not toolbar, not image).
        $lb.on('click', function (e) {
          if ($(e.target).is('#droptickets-lightbox, .droptickets-lightbox-stage')) {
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
      $('.droptickets-body-inner img, .droptickets-comment-body img', context)
        .once('dropticket-lightbox')
        .on('click', function () {
          var $img = $(this);
          $('#droptickets-lightbox').data('open')($img.attr('src'), $img.attr('alt') || '');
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
    $pop = $('<div class="droptickets-popover" role="tooltip" aria-hidden="true">'
      + '<div class="droptickets-popover-count"></div>'
      + '<div class="droptickets-popover-body"></div>'
      + '<div class="droptickets-popover-meta"></div>'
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
    $p.find('.droptickets-popover-count').text(count).toggle(!!count);
    $p.find('.droptickets-popover-body').text(body);
    $p.find('.droptickets-popover-meta').text(meta).toggle(!!meta);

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
      $p.addClass('droptickets-popover--below');
    }
    else {
      $p.removeClass('droptickets-popover--below');
    }
    $p.css({ left: left + 'px', top: top + 'px', visibility: 'visible' });
    $p.attr('aria-hidden', 'false');
  }

  function hidePopover() {
    if (!$pop) { return; }
    $pop.hide().attr('aria-hidden', 'true');
  }

  Backdrop.behaviors.dropticketsCommentPopover = {
    attach: function (context, settings) {
      $('.has-popover', context).once('droptickets-popover').each(function () {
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
    var $button = $menu.find('.droptickets-display-menu__button');
    $button.attr('aria-expanded', open ? 'true' : 'false');
    $menu.find('.droptickets-display-menu__list').prop('hidden', !open);
  }

  Backdrop.behaviors.dropticketsDisplayMenu = {
    attach: function (context) {
      $('.droptickets-display-menu', context).once('droptickets-display-menu').each(function () {
        var $menu = $(this);
        $menu.addClass('is-js');
        setOpen($menu, false);
        $menu.find('.droptickets-display-menu__button').on('click', function (event) {
          event.stopPropagation();
          setOpen($menu, $(this).attr('aria-expanded') !== 'true');
        });
        $menu.on('click', function (event) {
          event.stopPropagation();
        });
      });
    }
  };

  $(document).on('click.dropticketsDisplay', function () {
    $('.droptickets-display-menu.is-js').each(function () {
      setOpen($(this), false);
    });
  });
  $(document).on('keydown.dropticketsDisplay', function (event) {
    if (event.which === 27) {
      $('.droptickets-display-menu.is-js').each(function () {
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
  Backdrop.behaviors.dropticketsInlineType = {
    attach: function (context, settings) {
      $('.droptickets-type-inline-select', context).once('droptickets-inline-type').on('change', function () {
        var $select = $(this);
        var newVal  = $select.val();
        var prevVal = $select.data('current');

        $select.prop('disabled', true).addClass('droptickets-saving');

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
            $select.prop('disabled', false).removeClass('droptickets-saving');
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
  Backdrop.behaviors.dropticketsInlineDue = {
    attach: function (context, settings) {
      $('.droptickets-due-input', context).once('droptickets-inline-due').on('change', function () {
        var $input  = $(this);
        var newVal  = $input.val();
        var prevVal = $input.data('current');

        $input.prop('disabled', true).addClass('droptickets-saving');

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
            $input.prop('disabled', false).removeClass('droptickets-saving');
          }
        });
      });
    }
  };
}(jQuery));
