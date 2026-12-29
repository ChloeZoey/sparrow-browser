// Held-back images. "var swImages" is set before this runs: 'large' or 'none' keep a
// same-sized placeholder until it is clicked; 'visible' loads each picture by itself when
// it comes within sight.
(() => {
  const OK = '#sw-ok';
  const EVERY = swImages === 'none';
  const VISIBLE = swImages === 'visible';
  const waiting = new Set();
  let timer = 0;
  // Pictures the user has asked for are not held back again. The element itself is let
  // through for a moment only (lazy loaders swap a rough picture for the real one),
  // so that a slideshow does not go on to fetch every picture after one click.
  const wanted = new WeakMap(), wantedAddresses = new Set(), failed = new WeakSet();
  const refit = new Set();

  const svg = (w, h, body = '') => 'data:image/svg+xml,' + encodeURIComponent(
    `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}">${body}</svg>`);
  const BLANK = svg(1, 1);
  const DARK = matchMedia('(prefers-color-scheme: dark)').matches;
  const first = set => set ? set.trim().split(/,\s+/)[0].trim().split(/\s+/)[0] : '';

  function address(img) {
    let u = img.getAttribute('src');
    if (!u || u.startsWith('data:')) {
      const source = img.parentElement && img.parentElement.localName === 'picture' &&
                     img.parentElement.querySelector('source[srcset]');
      u = first(img.getAttribute('srcset')) || (source && first(source.getAttribute('srcset')));
    }
    if (!u) return '';
    try { u = new URL(u, document.baseURI).href; } catch (e) { return ''; }
    return /^https?:/.test(u) && !u.endsWith(OK) ? u : '';
  }

  // 'visible': load what is on screen or about to be, and nothing else.
  const sight = VISIBLE && new IntersectionObserver(entries => {
    for (const e of entries) {
      if (!e.isIntersecting) continue;
      const el = e.target;
      sight.unobserve(el);
      if (el.dataset.swSrc) load(el, el.dataset.swSrc);
      else if (el.dataset.swBg) {
        el.style.backgroundImage =
          el.dataset.swBg.replace(/url\("(https?:[^"#]*)(#[^"]*)?"\)/g, 'url("$1' + OK + '")');
      }
    }
  }, { rootMargin: '100px' });

  // Pictures drawn as backgrounds were held back too: find them once the page is built,
  // and again when it has finished, and show each as it comes into sight.
  if (VISIBLE) {
    const backgrounds = () => {
      let n = 0;
      for (const el of document.querySelectorAll('body, body *')) {
        if (++n > 4000) break;
        if (el.dataset && el.dataset.swBg === undefined) {
          const b = getComputedStyle(el).backgroundImage;
          if (b.includes('url("http') && !b.includes(OK)) {
            el.dataset.swBg = b;
            sight.observe(el);
          }
        }
      }
    };
    addEventListener('DOMContentLoaded', () => setTimeout(backgrounds, 100));
    addEventListener('load', () => setTimeout(backgrounds, 600));
    // and for what a script adds later (a look every half second at most, and
    // no more than a twentieth of the time on pages that never stop changing)
    let soon = 0, wait = 500;
    new MutationObserver(changes => {
      if (soon || !changes.some(c => [...c.addedNodes].some(n => n.nodeType === 1 && n.localName !== 'img'))) return;
      soon = setTimeout(() => {
        const t = performance.now();
        backgrounds();
        wait = Math.max(500, 20 * (performance.now() - t));
        soon = 0;
      }, wait);
    }).observe(document, { subtree: true, childList: true });
  }

  // srcset and <source> would override the src we set.
  function strip(img) {
    img.removeAttribute('srcset');
    const p = img.parentElement;
    if (p && p.localName === 'picture') p.querySelectorAll('source').forEach(s => s.remove());
  }

  // The engine keeps a loading=lazy picture's first request, made without the "#..." that
  // lets it through, and uses it for ours too: that one is refused. Ask once more.
  const lazy = new WeakSet();
  function again(e) {
    const img = e.target;
    if (!img || img.localName !== 'img' || !lazy.has(img)) return;
    lazy.delete(img);
    const u = img.getAttribute('src') || '';
    if (!u.endsWith(OK)) return;
    e.stopImmediatePropagation();
    img.removeAttribute('src');
    img.setAttribute('src', u);
  }
  addEventListener('error', again, true);

  function load(img, u) {
    waiting.delete(img);
    failed.delete(img);
    delete img.dataset.swSrc;
    img.style.removeProperty('cursor');
    strip(img);
    if (img.getAttribute('loading') === 'lazy') {
      img.removeAttribute('loading');
      lazy.add(img);
      img.addEventListener('error', again, true);         // in a web component, only here
    }
    img.setAttribute('src', u.split('#')[0] + OK);
  }

  const attr = (img, name) => /^\d+$/.test(img.getAttribute(name) || '') ? +img.getAttribute(name) : 0;

  function decide(img) {
    const u = img.dataset.swSrc;
    if (!u) return;
    let w = attr(img, 'width'), h = attr(img, 'height');
    if (!w || !h) {
      const r = img.getBoundingClientRect();
      const rw = Math.round(r.width), rh = Math.round(r.height);
      if (rw > 1 && rh > 1) {
        // A square here usually means only the width is fixed.
        w = rw; h = rw === rh && rw > 200 ? Math.round(rw * 0.6) : rh;
      }
    }
    const known = w > 0 && h > 0;
    if (!EVERY) {
      const small = known ? w <= 64 || h <= 64 || w * h <= 10000
                          : !!img.closest('a,button,nav,header,[role=button],[role=navigation]');
      if (small || /\.(svg|ico)(\?|$)/i.test(u)) { load(img, u); return; }
    }
    waiting.delete(img);
    draw(img, known ? w : 160, known ? h : 90);
  }

  // What the page says the picture shows, for those who cannot see it: just as useful here.
  function description(img) {
    const by = (img.getAttribute('aria-labelledby') || '').split(/\s+/)
      .map(id => { const e = id && document.getElementById(id); return e ? e.textContent : ''; })
      .join(' ');
    const text = by.trim() || img.getAttribute('aria-label') || img.getAttribute('alt') ||
                 img.getAttribute('title') || '';
    // characters that may not appear in an image's text are dropped
    return Array.from(text.replace(/\s+/g, ' ').trim())
      .filter(c => c >= ' ' && !(c >= '\ud800' && c <= '\udfff' && c.length === 1) &&
                   c !== '\ufffe' && c !== '\uffff')
      .slice(0, 600);
  }

  const escaped = t => t.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');

  // Lines of at most "per" characters, cut between words where there are any.
  function wrap(chars, per, most) {
    const lines = [];
    let rest = chars.slice();
    while (rest.length && lines.length < most) {
      let n = rest.length;
      if (n > per) {
        const space = rest.lastIndexOf(' ', per);
        n = space > per / 3 ? space : per;
      }
      lines.push(rest.slice(0, n).join('').trim());
      rest = rest.slice(rest[n] === ' ' ? n + 1 : n);
    }
    if (rest.length && lines.length)
      lines[lines.length - 1] = Array.from(lines[lines.length - 1]).slice(0, per - 1).join('') + '\u2026';
    return lines;
  }

  function draw(img, w, h) {
    // The page may show the box smaller or larger than its stated size; text is drawn so
    // that it reads at its normal size on screen.
    // Measuring makes the engine lay the page out, so it is done only for boxes with a
    // description, and for those met while the page is still being read, once afterwards.
    const about = description(img);
    let shown = 0;
    if (document.readyState !== 'loading') {
      if (about.length || img.getAttribute('aria-labelledby')) shown = img.getBoundingClientRect().width;
    } else if (about.length || img.getAttribute('aria-labelledby')) {
      if (!refit.size)
        addEventListener('DOMContentLoaded', () => setTimeout(() => {
          refit.forEach(i => held(i) && draw(i, ...i.dataset.swBox.split('x').map(Number)));
          refit.clear();
        }, 150), { once: true });
      refit.add(img);
    }
    const k = shown > 20 ? Math.min(6, Math.max(0.5, w / shown)) : 1;
    const sw = w / k, sh = h / k;             // the size on screen
    const ink = DARK ? '#ccc' : '#333';
    const line = (text, y, size, bold) =>
      `<text x="50%" y="${y * k}" font-family="sans-serif" font-size="${size * k}" fill="${ink}" ` +
      `${bold ? 'font-weight="bold" ' : ''}text-anchor="middle">${escaped(text)}</text>`;
    let label = '';
    if (sw >= 70 && sh >= 20) {
      const head = failed.has(img) ? 'Not loaded: try again' : 'Show image';
      const rows = about.length
        ? wrap(about, Math.max(8, Math.floor((sw - 12) / 6.2)), Math.min(8, Math.floor((sh - 24) / 15)))
        : [];
      const top = sh / 2 - (rows.length * 15) / 2 + 4;
      label = line(head, top, 13, rows.length > 0) +
              rows.map((t, i) => line(t, top + 15 * (i + 1) + 2, 12)).join('');
    }
    img.style.setProperty('cursor', 'pointer');
    img.setAttribute('src', svg(w, h,
      `<rect width="100%" height="100%" fill="${DARK ? '#2b2b2b' : '#ddd'}" ` +
      `stroke="${DARK ? '#555' : '#999'}" stroke-width="2"/>` + label));
    img.dataset.swBox = w + 'x' + h;
  }

  function later() {
    clearTimeout(timer);
    const run = () => waiting.forEach(decide);
    if (document.readyState === 'loading')
      addEventListener('DOMContentLoaded', () => setTimeout(run, 150), { once: true });
    else
      timer = setTimeout(run, 150);
  }

  function see(img) {
    const u = address(img);
    if (!u) return;
    img.dataset.swSrc = u;
    strip(img);
    if (Date.now() - wanted.get(img) < 1500 || wantedAddresses.has(u.split('#')[0])) {
      if (!wanted.has(img)) wanted.set(img, 0);
      load(img, u);
      return;
    }
    if (VISIBLE) {
      // A blank box of the size the page asked for, so that what is further down stays
      // further down until the picture is there.
      img.setAttribute('src', svg(attr(img, 'width') || 160, attr(img, 'height') || 90));
      sight.observe(img);
      return;
    }
    img.setAttribute('src', BLANK);
    if (attr(img, 'width') && attr(img, 'height')) decide(img);
    else { waiting.add(img); later(); }
  }

  const watcher = new MutationObserver(changes => {
    for (const c of changes) {
      if (c.type === 'attributes') {
        const t = c.target;
        if (t.localName !== 'img') continue;
        if (c.attributeName === 'src' || c.attributeName === 'srcset') see(t);
        else if (held(t) && t.dataset.swBox) draw(t, ...t.dataset.swBox.split('x').map(Number));
      } else {
        for (const n of c.addedNodes) {
          if (n.localName === 'img') see(n);
          else if (n.querySelectorAll) { n.querySelectorAll('img').forEach(see); shadows(n); }
        }
      }
    }
  });
  const WATCH = { subtree: true, childList: true, attributes: true,
                  attributeFilter: ['src', 'srcset', 'alt', 'aria-label', 'title'] };
  watcher.observe(document, WATCH);

  // Pictures inside web components: their insides are documents of their own to an observer.
  const watched = new WeakSet();
  function shadows(root) {
    const look = e => {
      const s = e.shadowRoot;
      if (!s || watched.has(s)) return;
      watched.add(s);
      watcher.observe(s, WATCH);
      s.querySelectorAll('img').forEach(see);
      shadows(s);
    };
    if (root.shadowRoot !== undefined) look(root);
    for (const e of root.querySelectorAll('*')) look(e);
  }
  addEventListener('DOMContentLoaded', () => shadows(document));
  addEventListener('load', () => shadows(document));

  const held = e => e && e.dataset && e.dataset.swSrc && (e.getAttribute('src') || '').startsWith('data:');

  const inside = (r, x, y) => x >= r.left && x < r.right && y >= r.top && y < r.bottom;

  // Is this element, lying over a picture, something the user sees and means to click
  // instead of it? A menu, a dialog or a small button is; a see-through layer is not.
  const onText = (el, x, y) => Array.from(el.childNodes).some(n => {
    if (n.nodeType !== 3 || !n.nodeValue.trim()) return false;
    const range = document.createRange();
    range.selectNodeContents(n);
    return Array.from(range.getClientRects()).some(r => inside(r, x, y));
  });

  function covers(el, area, x, y) {
    const style = getComputedStyle(el);
    if (style.visibility !== 'visible') return false;
    for (let a = el; a; a = a.parentElement)
      if (+getComputedStyle(a).opacity < 0.1) return false;
    if (onText(el, x, y)) return true;
    if (/^(img|video|canvas|iframe|embed|object)$/.test(el.localName)) return !held(el);
    const r = el.getBoundingClientRect();
    if (el.matches('button,input,select,textarea,summary,[role=button],[role=menuitem]') &&
        r.width * r.height < area / 2) return true;
    const colour = style.backgroundColor.match(/[\d.]+/g);
    const alpha = !colour ? 0 : colour.length > 3 ? +colour[3] : 1;
    const wholeScreen = r.width * r.height >= innerWidth * innerHeight * 0.9;
    return alpha >= (wholeScreen ? 0.1 : 0.6);
  }

  // The held picture the user sees at this point, whatever the page has laid over it.
  function under(x, y) {
    let stack = document.elementsFromPoint(x, y);
    let found = null, depth = Infinity, over = null;
    for (const img of document.querySelectorAll('img[data-sw-src]')) {
      const r = img.getBoundingClientRect();
      if (!held(img) || !inside(r, x, y) || getComputedStyle(img).visibility !== 'visible') continue;
      let now = stack, i = now.indexOf(img);
      if (i < 0) {                       // the page made it ignore the mouse: look again
        const was = img.style.getPropertyValue('pointer-events');
        const priority = img.style.getPropertyPriority('pointer-events');
        img.style.setProperty('pointer-events', 'auto', 'important');
        now = document.elementsFromPoint(x, y);
        img.style.setProperty('pointer-events', was, priority);
        i = now.indexOf(img);
      }
      if (i >= 0 && i < depth) {
        depth = i;
        found = img;
        over = now.slice(0, i);
      }
    }
    if (!found) return null;
    const r = found.getBoundingClientRect();
    return over.some(el => !el.contains(found) && covers(el, r.width * r.height, x, y)) ? null : found;
  }

  // One click on a held picture loads it and does nothing else: the page hears neither the
  // press nor the release nor the click.
  let pressed = null, last = null, passing = false;

  const plain = e => !VISIBLE && !passing && e.button === 0 && !e.ctrlKey && !e.shiftKey && !e.metaKey && !e.altKey;
  const stop = e => { e.preventDefault(); e.stopImmediatePropagation(); };

  function aim(e) {
    // the second half of a double click must not reach the page either
    if (last && e.timeStamp - last.time < 600 && inside(last.rect, e.clientX, e.clientY)) return last;
    const at = e.composedPath()[0] || e.target;         // inside a web component too
    const img = held(at) ? at : under(e.clientX, e.clientY);
    return img ? { img, rect: img.getBoundingClientRect(), time: -1000 } : null;
  }

  addEventListener('pointerdown', e => {
    if (!plain(e)) { pressed = null; return; }
    pressed = aim(e);
    if (pressed) stop(e);
  }, true);

  for (const type of ['mousedown', 'pointerup', 'mouseup', 'dblclick'])
    addEventListener(type, e => {
      if (!plain(e)) return;
      if (type === 'dblclick' && last && e.timeStamp - last.time < 900 &&
          inside(last.rect, e.clientX, e.clientY)) { stop(e); return; }
      if (type === 'mousedown' && !pressed) pressed = aim(e);
      if (pressed) stop(e);
    }, true);

  // a hand that moves a little between press and release must not start a drag instead
  for (const type of ['dragstart', 'selectstart'])
    addEventListener(type, e => { if (pressed) e.preventDefault(); }, true);

  // touch screens: keep the page's own touch handling off the picture (the click still comes)
  for (const type of ['touchstart', 'touchend'])
    addEventListener(type, e => {
      const t = e.changedTouches[0];
      if (!VISIBLE && !passing && t && (held(e.target) || under(t.clientX, t.clientY))) e.stopImmediatePropagation();
    }, { capture: true, passive: true });

  addEventListener('click', e => {
    if (!plain(e)) return;
    // a click made with the keyboard has no position: only the picture itself counts
    const hit = e.detail === 0 && !e.clientX && !e.clientY
      ? (held(e.target) ? { img: e.target, rect: e.target.getBoundingClientRect() } : null)
      : pressed || aim(e);
    pressed = null;
    if (!hit) return;
    stop(e);
    if (!held(hit.img)) return;
    last = { img: hit.img, rect: hit.rect, time: e.timeStamp };
    wanted.set(hit.img, Date.now());
    wantedAddresses.add(hit.img.dataset.swSrc.split('#')[0]);
    load(hit.img, hit.img.dataset.swSrc);
  }, true);

  // A picture that was asked for and did not arrive gets its box back.
  addEventListener('error', e => {
    const img = e.target;
    if (VISIBLE || !img || img.localName !== 'img' || !wanted.has(img)) return;
    const u = img.getAttribute('src') || '';
    if (!u.endsWith(OK)) return;
    wanted.delete(img);
    wantedAddresses.delete(u.slice(0, -OK.length));
    failed.add(img);
    last = null;
    img.dataset.swSrc = u.slice(0, -OK.length);
    const box = (img.dataset.swBox || '160x90').split('x').map(Number);
    draw(img, ...box);
  }, true);

  // "Click without loading the image" in the right-click menu: remember what was under
  // the pointer, tell the browser a held picture is there, and click it when asked.
  let menu = null;
  addEventListener('contextmenu', e => {
    const img = VISIBLE ? null : held(e.target) ? e.target : under(e.clientX, e.clientY);
    const here = !!img && window === top;      // the browser can only click in the main page
    menu = here ? { el: e.target, x: e.clientX, y: e.clientY } : null;
    try { webkit.messageHandlers.held.postMessage(here); } catch (x) {}
    // a page with a menu of its own must not hide the browser's over a held picture
    if (img) e.stopImmediatePropagation();
  }, true);

  if (window === top) {
    globalThis.swClickThrough = () => {
      if (!menu || !menu.el.isConnected) return false;
      const at = { bubbles: true, cancelable: true, composed: true, view: window,
                   clientX: menu.x, clientY: menu.y, button: 0, detail: 1 };
      const mouse = { pointerType: 'mouse', isPrimary: true, pointerId: 1 };
      passing = true;
      menu.el.dispatchEvent(new PointerEvent('pointerdown', { ...at, ...mouse, buttons: 1 }));
      menu.el.dispatchEvent(new MouseEvent('mousedown', { ...at, buttons: 1 }));
      menu.el.dispatchEvent(new PointerEvent('pointerup', { ...at, ...mouse }));
      menu.el.dispatchEvent(new MouseEvent('mouseup', at));
      menu.el.dispatchEvent(new MouseEvent('click', at));
      passing = false;
      return true;
    };
  }
})();
