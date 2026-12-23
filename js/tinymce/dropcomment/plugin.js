/**
 * @file
 * TinyMCE plugin for Drop Tickets comments.
 *
 * - @mention autocomplete, using the Mentions module's autocomplete route.
 * - Pasting a screenshot uploads it and inserts an image, the same as the
 *   plain comment box does (drop_tickets.comment-paste.js).
 *
 * Both use TinyMCE's own API (autocompleter and paste events), so nothing
 * here needs a licence key. The URLs come from the format's editor options,
 * set by drop_tickets_tinymce_external_plugins().
 */
(function () {
  'use strict';

  tinymce.PluginManager.add('dropcomment', function (editor) {
    editor.options.register('dropcomment_mentions_url', {processor: 'string', default: ''});
    editor.options.register('dropcomment_mentions_prefix', {processor: 'string', default: '[@'});
    editor.options.register('dropcomment_mentions_suffix', {processor: 'string', default: ']'});
    editor.options.register('dropcomment_upload_url', {processor: 'string', default: ''});
    editor.options.register('dropcomment_upload_token', {processor: 'string', default: ''});

    // Mockup of a contextual tip: if someone picks a mention with the mouse,
    // remind them (max 3 times) that Enter works. Stops once they use Enter.
    // Counters live in localStorage for now; clear keys "dropTip.mentionEnter.*"
    // to see it again.
    var lastEnterKey = 0;
    editor.on('init', function () {
      editor.getDoc().addEventListener('keydown', function (event) {
        if (event.key === 'Enter' || event.key === 'Tab') {
          lastEnterKey = Date.now();
        }
      }, true);
    });
    function dropcommentMentionTip() {
      var shownKey = 'dropTip.mentionEnter.shown';
      var learnedKey = 'dropTip.mentionEnter.learned';
      try {
        if (Date.now() - lastEnterKey < 1000) {
          window.localStorage.setItem(learnedKey, '1');
          return;
        }
        var shown = parseInt(window.localStorage.getItem(shownKey) || '0', 10);
        if (window.localStorage.getItem(learnedKey) || shown >= 3) {
          return;
        }
        window.localStorage.setItem(shownKey, String(shown + 1));
        editor.notificationManager.open({
          text: 'Tip: press Enter to pick a suggestion.',
          type: 'info',
          timeout: 4000
        });
      }
      catch (e) {}
    }

    // @mentions: type @ and the start of a name.
    var mentionsUrl = editor.options.get('dropcomment_mentions_url');
    if (mentionsUrl) {
      editor.ui.registry.addAutocompleter('dropcomment-mentions', {
        trigger: '@',
        minChars: 1,
        columns: 1,
        maxResults: 5,
        fetch: function (pattern) {
          return fetch(mentionsUrl + encodeURIComponent(pattern), {credentials: 'same-origin'})
            .then(function (response) { return response.json(); })
            .then(function (names) {
              return names.map(function (name) {
                return {type: 'autocompleteitem', value: name, text: name};
              });
            })
            .catch(function () { return []; });
        },
        onAction: function (autocompleteApi, range, value) {
          dropcommentMentionTip();
          editor.selection.setRng(range);
          editor.insertContent(editor.options.get('dropcomment_mentions_prefix') + value +
            editor.options.get('dropcomment_mentions_suffix') + '&nbsp;');
          autocompleteApi.hide();
        }
      });
    }

    // Pasted screenshots: upload, then insert the image.
    var uploadUrl = editor.options.get('dropcomment_upload_url');
    var uploadToken = editor.options.get('dropcomment_upload_token');
    if (uploadUrl) {
      editor.on('paste', function (event) {
        var items = (event.clipboardData && event.clipboardData.items) || [];
        var imageItem = null;
        for (var i = 0; i < items.length; i++) {
          if (items[i].type.indexOf('image') === 0) {
            imageItem = items[i];
            break;
          }
        }
        if (!imageItem) {
          return;
        }
        event.preventDefault();

        var placeholderId = 'dropcomment-upload-' + Date.now();
        editor.insertContent('<span id="' + placeholderId + '">[uploading image…]</span>');

        var formData = new FormData();
        formData.append('file', imageItem.getAsFile(), 'image.png');
        formData.append('token', uploadToken);

        fetch(uploadUrl, {method: 'POST', body: formData, credentials: 'same-origin'})
          .then(function (response) { return response.json(); })
          .then(function (data) {
            var placeholder = editor.dom.get(placeholderId);
            if (!placeholder) {
              return;
            }
            if (data && data.url) {
              editor.dom.replace(editor.dom.create('img', {src: data.url, alt: ''}), placeholder);
            }
            else {
              editor.dom.remove(placeholder);
            }
          })
          .catch(function () {
            var placeholder = editor.dom.get(placeholderId);
            if (placeholder) {
              editor.dom.remove(placeholder);
            }
          });
      });
    }
  });
})();
