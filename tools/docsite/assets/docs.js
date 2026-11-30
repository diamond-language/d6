// d6 documentation site: the narrow-screen navigation drawer, keeping the
// current page visible in the sidebar, search, and Run buttons on guide examples.
(() => {
  const toggle = document.querySelector('.nav-toggle');
  const setOpen = (open) => {
    document.body.classList.toggle('nav-open', open);
    toggle.setAttribute('aria-expanded', String(open));
  };
  toggle.addEventListener('click', () => setOpen(!document.body.classList.contains('nav-open')));
  document.addEventListener('keydown', (event) => { if (event.key === 'Escape') setOpen(false); });
  document.querySelector('.content').addEventListener('click', () => setOpen(false));

  const current = document.querySelector('.sidebar a.current');
  if (current) current.scrollIntoView({ block: 'center' });

  // Program output (the Run panel and ```output blocks) is mostly plain text with
  // d6 values in it, so only value tokens get colour: double-quoted strings,
  // numbers, :symbols, true/false/nil, and class names. Prose words stay plain,
  // and an apostrophe never opens a string.
  const escapeText = (text) => text.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
  const OUTPUT_TOKEN = new RegExp([
    '("(?:[^"\\\\\\n]|\\\\.)*")',                                  // 1 string
    '((?<![\\w.])-?\\d+(?:\\.\\d+)?(?:e[+-]?\\d+)?(?![\\w.]))',     // 2 number
    '((?<![\\w:]):[A-Za-z_]\\w*[?!]?)',                             // 3 symbol
    '(\\b(?:true|false|nil)\\b)',                                   // 4 value keyword
    '((?<=#<)[A-Z]\\w*(?:::[A-Z]\\w*)*)',                           // 5 class in #<...>
    '((?<![\\w:])[A-Z][a-z]\\w*(?:::[A-Z]\\w*)+)',                  // 6 namespaced constant
  ].join('|'), 'g');
  const OUTPUT_CLASSES = ['tok-str', 'tok-num', 'tok-sym', 'tok-kw', 'tok-const', 'tok-const'];
  const highlightOutput = (text) => {
    let html = '';
    let last = 0;
    for (const match of text.matchAll(OUTPUT_TOKEN)) {
      const group = match.slice(1).findIndex((part) => part !== undefined);
      html += escapeText(text.slice(last, match.index));
      html += `<span class="${OUTPUT_CLASSES[group]}">${escapeText(match[0])}</span>`;
      last = match.index + match[0].length;
    }
    return html + escapeText(text.slice(last));
  };
  document.querySelectorAll('pre > code.language-output').forEach((code) => {
    code.innerHTML = highlightOutput(code.textContent);
  });

  // Run buttons. The interpreter is the homepage REPL's WebAssembly build, served
  // from the site root; it is fetched on the first click, not on page load.
  const article = document.querySelector('article[data-runnable]');
  if (!article) return;
  const root = document.body.dataset.siteRoot || '../../';
  let interpreter = null;
  const loadInterpreter = () => {
    interpreter ??= import(new URL(`${root}js/diamond-wasm.js`, location.href).href)
      .then(({ DiamondRepl }) => DiamondRepl.load(new URL(`${root}wasm/diamond.wasm`, location.href).href))
      .catch((error) => { interpreter = null; throw error; });
    return interpreter;
  };

  const show = (panel, text, failed) => {
    panel.hidden = false;
    panel.classList.toggle('run-error', failed);
    // An error stays one colour, so it reads as an error rather than as values.
    if (failed) panel.textContent = text;
    else panel.innerHTML = highlightOutput(text);
  };

  article.querySelectorAll('pre > code.language-d6:not([data-run="no"])').forEach((code) => {
    const pre = code.parentElement;
    const wrapper = document.createElement('div');
    wrapper.className = 'runnable';
    pre.replaceWith(wrapper);
    wrapper.append(pre);

    const button = document.createElement('button');
    button.type = 'button';
    button.className = 'run-button';
    button.textContent = 'Run';
    button.setAttribute('aria-label', 'Run this example');
    wrapper.append(button);

    const panel = document.createElement('pre');
    panel.className = 'run-output';
    panel.hidden = true;
    panel.setAttribute('aria-live', 'polite');
    wrapper.append(panel);

    button.addEventListener('click', async () => {
      button.disabled = true;
      button.textContent = interpreter ? 'Running…' : 'Loading…';
      try {
        const repl = await loadInterpreter();
        button.textContent = 'Running…';
        const result = repl.run(code.textContent);
        const parts = [result.output.replace(/\n$/, ''), result.error].filter((part) => part !== '');
        show(panel, parts.length ? parts.join('\n') : '(no output)', result.status !== 0);
      } catch (error) {
        show(panel, `Could not load the interpreter: ${error.message}`, true);
      } finally {
        button.disabled = false;
        button.textContent = 'Run';
      }
    });
  });
})();

// Search. tools/docsite/search.d6 writes search-index.json at the docs root: one
// entry per section, so every result links straight to its heading. The index is
// fetched the first time the box is focused and searched here, in the browser.
(() => {
  const input = document.querySelector('.search-input');
  const list = document.querySelector('.search-results');
  if (!input || !list) return;

  const LIMIT = 15;
  const PER_PAGE = 4;
  let entries = null;
  let loading = null;
  let failed = false;
  let results = [];
  let active = -1;

  const load = () => {
    loading ??= fetch(new URL('../search-index.json', location.href))
      .then((response) => {
        if (!response.ok) throw new Error(`HTTP ${response.status}`);
        return response.json();
      })
      .then(({ pages, entries: raw }) => {
        entries = raw.map(([page, heading, id, level, parents, text]) => {
          const [title, url, section] = pages[page];
          return {
            heading, id, level, parents, text, title, url, section,
            headingLower: heading.toLowerCase(),
            parentsLower: parents.toLowerCase(),
            titleLower: title.toLowerCase(),
            textLower: text.toLowerCase(),
          };
        });
      })
      .catch(() => { failed = true; });
    return loading;
  };

  const occurrences = (haystack, needle, cap) => {
    let count = 0;
    for (let at = haystack.indexOf(needle); at >= 0 && count < cap; at = haystack.indexOf(needle, at + needle.length)) count += 1;
    return count;
  };

  const startsWord = (text, at) => at === 0 || !/[a-z0-9_]/.test(text[at - 1]);

  // Every word must appear somewhere in the section; where it appears decides the
  // order: in the heading counts most, then the headings it sits under, then the
  // page title, then the text.
  const score = (entry, words, phrase) => {
    let total = 0;
    for (const word of words) {
      const inHeading = entry.headingLower.indexOf(word);
      const inTitle = entry.titleLower.includes(word);
      const inParents = entry.parentsLower.includes(word);
      const inText = occurrences(entry.textLower, word, 5);
      if (inHeading < 0 && !inParents && !inTitle && inText === 0) return 0;
      if (inHeading >= 0) total += 10 + (startsWord(entry.headingLower, inHeading) ? 6 : 0);
      if (entry.headingLower === word) total += 20;
      if (inParents) total += 6;
      if (inTitle) total += 4;
      total += inText;
    }
    if (words.length > 1) {
      if (entry.headingLower.includes(phrase)) total += 15;
      if (entry.textLower.includes(phrase)) total += 5;
    }
    return total + (4 - entry.level);
  };

  const search = (query) => {
    const phrase = query.trim().toLowerCase().replace(/\s+/g, ' ');
    const words = phrase.split(' ').filter(Boolean);
    if (!words.length) return [];
    const scored = [];
    for (const entry of entries) {
      const value = score(entry, words, phrase);
      if (value > 0) scored.push([value, entry]);
    }
    scored.sort((a, b) => b[0] - a[0]);
    const perPage = new Map();
    const picked = [];
    for (const [, entry] of scored) {
      const seen = perPage.get(entry.url) || 0;
      if (seen >= PER_PAGE) continue;
      perPage.set(entry.url, seen + 1);
      picked.push(entry);
      if (picked.length === LIMIT) break;
    }
    return picked;
  };

  const escapeHtml = (text) => text.replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
  const escapeRegExp = (text) => text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');

  // `text` as HTML with each searched word wrapped in <mark>.
  const highlight = (text, words) => {
    const pattern = new RegExp(`(${words.map(escapeRegExp).join('|')})`, 'gi');
    return text.split(pattern).map((part, index) => (index % 2 ? `<mark>${escapeHtml(part)}</mark>` : escapeHtml(part))).join('');
  };

  // About 170 characters of the section, around the first searched word.
  const snippet = (entry, words) => {
    const positions = words.map((word) => entry.textLower.indexOf(word)).filter((at) => at >= 0);
    const first = positions.length ? Math.min(...positions) : 0;
    let start = Math.max(0, first - 50);
    if (start > 0) {
      const space = entry.text.indexOf(' ', start);
      if (space >= 0 && space < first) start = space + 1;
    }
    const end = Math.min(entry.text.length, start + 170);
    return (start > 0 ? '…' : '') + entry.text.slice(start, end) + (end < entry.text.length ? '…' : '');
  };

  const href = (entry) => `../${entry.url}${entry.level > 1 ? `#${entry.id}` : ''}`;

  const setActive = (index) => {
    const options = list.querySelectorAll('[role="option"]');
    options.forEach((option, at) => option.setAttribute('aria-selected', String(at === index)));
    active = index;
    if (index >= 0 && options[index]) {
      input.setAttribute('aria-activedescendant', options[index].id);
      options[index].scrollIntoView({ block: 'nearest' });
    } else {
      input.removeAttribute('aria-activedescendant');
    }
  };

  const open = (show) => {
    list.hidden = !show;
    input.setAttribute('aria-expanded', String(show));
  };

  const message = (text) => {
    list.innerHTML = `<li class="search-message">${escapeHtml(text)}</li>`;
    results = [];
    setActive(-1);
    open(true);
  };

  const render = () => {
    const query = input.value;
    if (!query.trim()) { open(false); results = []; return; }
    if (failed) { message('Search needs the docs served over HTTP.'); return; }
    if (!entries) { message('Loading the index…'); return; }
    results = search(query);
    if (!results.length) { message(`No results for “${query.trim()}”`); return; }
    const words = query.trim().toLowerCase().split(/\s+/);
    list.innerHTML = results.map((entry, index) => {
      const page = entry.level > 1 ? `${entry.section} · ${entry.title}` : entry.section;
      const where = entry.parents ? `${page} › ${entry.parents}` : page;
      return `<li role="option" id="search-option-${index}" aria-selected="false">` +
        `<a href="${escapeHtml(href(entry))}" tabindex="-1">` +
        `<span class="result-heading">${highlight(entry.heading, words)}</span>` +
        `<span class="result-where">${escapeHtml(where)}</span>` +
        `<span class="result-snippet">${highlight(snippet(entry, words), words)}</span>` +
        '</a></li>';
    }).join('');
    setActive(0);
    open(true);
  };

  const go = (index) => {
    const entry = results[index];
    if (!entry) return;
    open(false);
    location.href = new URL(href(entry), location.href).href;
  };

  input.addEventListener('focus', () => {
    if (!entries && !failed) load().then(render);
    if (input.value.trim()) render();
  });
  input.addEventListener('input', render);
  input.addEventListener('keydown', (event) => {
    if (event.key === 'ArrowDown' && results.length) {
      event.preventDefault();
      setActive((active + 1) % results.length);
    } else if (event.key === 'ArrowUp' && results.length) {
      event.preventDefault();
      setActive((active - 1 + results.length) % results.length);
    } else if (event.key === 'Enter') {
      event.preventDefault();
      go(active >= 0 ? active : 0);
    } else if (event.key === 'Escape') {
      if (input.value) { input.value = ''; open(false); } else { input.blur(); }
      event.stopPropagation();
    }
  });
  // Keep focus in the box while a result is pressed, so blur doesn't close the list
  // before the click lands; the link itself navigates, so a new-tab click works too.
  list.addEventListener('mousedown', (event) => event.preventDefault());
  // Close only when focus moves elsewhere in the page. Leaving the window (a
  // screenshot tool, another app) blurs the box too, but keeps the results open;
  // the check waits a tick because focus hasn't settled during the blur event.
  input.addEventListener('blur', () => {
    setTimeout(() => {
      if (document.hasFocus() && document.activeElement !== input) open(false);
    }, 0);
  });

  // "/" anywhere outside a text field jumps to the search box.
  document.addEventListener('keydown', (event) => {
    if (event.key !== '/' || event.ctrlKey || event.metaKey || event.altKey) return;
    const target = event.target;
    if (target.closest && target.closest('input, textarea, select, [contenteditable="true"]')) return;
    event.preventDefault();
    input.focus();
    input.select();
  });
})();
