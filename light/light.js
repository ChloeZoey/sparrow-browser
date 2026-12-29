// Simple view (the code and settings still say "light"): replaces a loaded page with a small one built from its content.
// Runs after loading, with the page's own scripts switched off. Evaluates to
// "youtube", "article" or "none" (page left as it was).
(() => {
  const STYLE = `
    body{font:17px/1.55 sans-serif;max-width:40em;margin:0 auto;padding:1em;background:#fbfaf7;color:#222}
    h1{font-size:1.5em;line-height:1.25} img,video,table{max-width:100%;height:auto}
    a{color:#1558b0} pre{overflow:auto} .meta{color:#666;font-size:.9em}
    form{display:flex;gap:.5em;margin:0 0 1em} input{flex:1;font-size:1em;padding:.4em}
    button{font-size:1em;padding:.4em 1em;cursor:pointer}
    .v{display:flex;gap:.8em;margin:0 0 .9em;text-decoration:none;color:inherit}
    .v img{width:120px;height:90px;object-fit:cover;flex:none;background:#ddd}
    .v b{display:block;line-height:1.3} .desc{white-space:pre-wrap;overflow-wrap:anywhere}
    `;
  const DARK = `
      :root{color-scheme:dark} body{background:#1b1d1f;color:#d6d3cd} a{color:#8ab4f8}
      .meta{color:#9a968e} .v img{background:#333}`;
  // self.swDark: this site's own choice; undefined follows the system's preference.
  const COLOURS = () => self.swDark === true ? DARK : self.swDark === false ? ''
    : '@media (prefers-color-scheme:dark){' + DARK + '}';

  const el = (tag, props = {}, ...kids) => {
    const e = Object.assign(document.createElement(tag), props);
    e.append(...kids);
    return e;
  };

  function page(title, ...nodes) {
    const head = el('head', {}, el('meta', { name: 'viewport', content: 'width=device-width' }),
                    el('title', { textContent: title }));
    // The light view has its own dark colours, so it must not be inverted too.
    document.documentElement.removeAttribute('data-sw-dark');
    const dir = document.body ? document.body.dir : '';       // right-to-left pages stay so
    document.documentElement.replaceChildren(head, el('body', { dir }, ...nodes));
    // A constructed sheet: a <style> element would be refused by many sites'
    // content security policy.
    const sheet = new CSSStyleSheet();
    sheet.replaceSync(STYLE + COLOURS());
    document.adoptedStyleSheets = [sheet];
    scrollTo(0, 0);
  }

  // ---- YouTube: the pages carry their video lists as data ----

  function data() {
    for (const s of document.scripts) {
      const t = s.textContent;
      const at = t.indexOf('var ytInitialData = ');
      if (at < 0) continue;
      let json = t.slice(at + 20).trim();
      // The phone site stores it as an escaped string instead of an object.
      if (json[0] === "'")
        json = json.slice(1, json.lastIndexOf("'")).replace(/\\(x([0-9a-fA-F]{2})|.)/g,
          (m, e, hex) => hex ? String.fromCharCode(parseInt(hex, 16)) : e);
      try { return JSON.parse(json.slice(0, json.lastIndexOf('}') + 1)); } catch (e) { return null; }
    }
    return null;
  }

  const text = o => !o ? '' : o.simpleText || o.content || (o.runs || []).map(r => r.text).join('');

  // Where a piece of YouTube data points to. Links out of YouTube go through a
  // redirect page; use the real destination.
  function address(endpoint) {
    const c = endpoint || {};
    const u = (c.urlEndpoint || {}).url ||
              ((c.commandMetadata || {}).webCommandMetadata || {}).url;
    if (!u) return '';
    try {
      const full = new URL(u, 'https://www.youtube.com');
      const target = full.pathname === '/redirect' && full.searchParams.get('q');
      const out = target ? new URL(target) : full;
      return /^https?:$/.test(out.protocol) ? out.href : '';
    } catch (e) { return ''; }
  }

  // The description's text with its links made clickable. The ranges are given
  // alongside the text.
  function linked(d) {
    const all = d.content || '', parts = [];
    let at = 0;
    for (const r of [...(d.commandRuns || [])].sort((a, b) => a.startIndex - b.startIndex)) {
      const url = address(((r.onTap || {}).innertubeCommand));
      const piece = all.slice(r.startIndex, r.startIndex + r.length);
      const label = piece.trimEnd();
      if (!url || r.startIndex < at || !label) continue;
      parts.push(all.slice(at, r.startIndex), el('a', { href: url, textContent: label }));
      at = r.startIndex + label.length;
    }
    parts.push(all.slice(at));
    return parts;
  }

  function collect(root) {
    const videos = new Map(), info = {};
    const add = (id, title, meta, length) => {
      if (/^[\w-]{11}$/.test(id || '') && title && !videos.has(id))
        videos.set(id, { id, title, meta: meta.filter(Boolean).join(' · '), length });
    };
    const walk = o => {
      if (!o || typeof o !== 'object') return;
      const old = o.videoRenderer || o.compactVideoRenderer || o.gridVideoRenderer ||
                  o.videoWithContextRenderer;
      if (old)
        add(old.videoId, text(old.title || old.headline),
            [text(old.ownerText || old.shortBylineText), text(old.shortViewCountText || old.viewCountText),
             text(old.publishedTimeText)], text(old.lengthText));
      const l = o.lockupViewModel;
      if (l && l.contentType === 'LOCKUP_CONTENT_TYPE_VIDEO') {
        const m = (l.metadata || {}).lockupMetadataViewModel || {};
        const rows = ((m.metadata || {}).contentMetadataViewModel || {}).metadataRows || [];
        const parts = rows.flatMap(r => r.metadataParts || [])
          .map(p => text(p.text) || text(((p.avatarStack || {}).avatarStackViewModel || {}).text));
        const badge = JSON.stringify(l.contentImage || {}).match(/"text":"(\d+(?::\d\d)+)"/);
        add(l.contentId, text(m.title), parts, badge ? badge[1] : '');
      }
      if (o.videoPrimaryInfoRenderer) info.title = text(o.videoPrimaryInfoRenderer.title);
      if (o.videoOwnerRenderer) {
        const owner = o.videoOwnerRenderer.title || {};
        info.channel = text(owner);
        info.channelUrl = address(((owner.runs || [])[0] || {}).navigationEndpoint);
      }
      if (o.attributedDescription && !info.description) info.description = o.attributedDescription;
      Object.values(o).forEach(walk);
    };
    walk(root);
    return { videos: [...videos.values()], info };
  }

  function youtube() {
    const d = data();
    if (!d) return 'none';
    const { videos, info } = collect(d);
    const query = new URLSearchParams(location.search);
    const id = location.pathname === '/watch' ? query.get('v') : '';
    const nodes = [el('form', { action: '/results', method: 'get' },
      el('input', { name: 'search_query', placeholder: 'Search YouTube', value: query.get('search_query') || '' }),
      el('button', { textContent: 'Search' }))];
    if (id && /^[\w-]{11}$/.test(id)) {
      const play = el('button', { textContent: '▶ Play in mpv' });
      // Only this script can reach the browser; the site's scripts cannot.
      play.addEventListener('click', e => {
        if (e.isTrusted) webkit.messageHandlers.play.postMessage('https://www.youtube.com/watch?v=' + id);
      });
      nodes.push(el('h1', { textContent: info.title || 'Video' }),
                 el('p', { className: 'meta' }, info.channelUrl
                    ? el('a', { href: info.channelUrl, textContent: info.channel || 'Channel' })
                    : info.channel || ''),
                 el('img', { src: `https://i.ytimg.com/vi/${id}/mqdefault.jpg`, width: 320, height: 180 }),
                 el('p', {}, play),
                 el('p', { className: 'desc' }, ...linked(info.description || {})),
                 el('h3', { textContent: 'More videos' }));
    }
    for (const v of videos)
      if (v.id !== id)
        nodes.push(el('a', { className: 'v', href: '/watch?v=' + v.id },
          // Declared small so "large images only" mode still shows these 3 kB files.
          el('img', { src: `https://i.ytimg.com/vi/${v.id}/default.jpg`, width: 96, height: 72, alt: '' }),
          el('span', {}, el('b', { textContent: v.title }),
             el('span', { className: 'meta', textContent: [v.length, v.meta].filter(Boolean).join(' · ') }))));
    if (!videos.length && !id)
      nodes.push(el('p', { textContent: 'No videos on this page. Use the search box.' }));
    page(info.title || 'YouTube (simple)', ...nodes);
    return 'youtube';
  }

  // ---- articles: Mozilla Readability, checked against the page ----

  const squash = s => s.replace(/\s+/g, ' ').trim();

  // Readability sometimes drops text, including a story's opening paragraphs.
  // Losing text is worse than keeping some clutter, so compare with the page.
  function lostText(root, content) {
    const kept = squash(content.textContent);
    const want = [...root.querySelectorAll('p')]
      .filter(p => !p.closest('nav,aside,footer,figure,form'))
      .map(p => squash(p.textContent)).filter(t => t.length > 80);
    const missing = want.map(t => !kept.includes(t.slice(0, 60)));
    return missing.slice(0, 5).some(Boolean) || missing.filter(Boolean).length > want.length / 10;
  }

  // Plain extraction: the text blocks of the <article> element, in order.
  function blocks(root) {
    const out = el('div');
    const wanted = 'h2,h3,h4,p,ul,ol,blockquote,pre,table,img';
    for (const n of root.querySelectorAll(wanted)) {
      if (n.closest('nav,aside,footer,form,button,[hidden],[aria-hidden=true]')) continue;
      const outer = n.parentElement.closest('p,ul,ol,blockquote,pre,table');
      if (outer && root.contains(outer)) continue;         // copied with its parent
      if (n.localName === 'ul' || n.localName === 'ol') {  // skip menus of links
        const linked = [...n.querySelectorAll('a')].reduce((sum, a) => sum + a.textContent.length, 0);
        if (linked > n.textContent.length * 0.7) continue;
      }
      if (n.localName !== 'img' && !n.textContent.trim()) continue;
      out.append(n.cloneNode(true));
    }
    return out;
  }

  function article() {
    if (!isProbablyReaderable(document)) return 'none';
    const a = new Readability(document.cloneNode(true)).parse();
    if (!a || !a.content) return 'none';
    let body = el('article');
    // The same markup the page already held.
    body.innerHTML = a.content;
    const own = document.querySelectorAll('article');
    if (own.length === 1 && lostText(own[0], body)) body = blocks(own[0]);
    page(a.title || document.title,
         el('h1', { textContent: a.title || '' }),
         el('p', { className: 'meta', textContent: [a.byline, a.siteName].filter(Boolean).join(' · ') }),
         body,
         el('p', { className: 'meta', textContent: 'Simple view. Press the book button for the full page.' }));
    if (a.dir) document.body.dir = a.dir;
    return 'article';
  }

  return /(^|\.)youtube\.com$/.test(location.hostname) ? youtube() : article();
})();
