// Middle-click autoscroll. Middle-click an empty part of a page, then move the mouse:
// the page scrolls faster the farther the pointer is from where you clicked. Click, press
// a key or use the wheel to stop. Links, buttons and text fields keep their own
// middle-click (open in a new tab, paste). Costs nothing until used.
(() => {
  if (window.top !== window) return;
  const DEAD = 14;
  let on = false, ox = 0, oy = 0, mx = 0, my = 0, raf = 0, host = null, target = null, cursor = '';
  const SKIP = 'a[href],area,button,input,textarea,select,[contenteditable],video,audio,' +
               'iframe,embed,object,summary,label,[role=button],[role=link]';

  // the whole path: a link may be inside a web component, or around one
  const skips = e => e.composedPath().some(n => n.matches && n.matches(SKIP));

  function scrollableParent(el) {
    for (; el && el !== document.documentElement && el !== document.body; el = el.parentElement) {
      const s = getComputedStyle(el);
      if (/(auto|scroll)/.test(s.overflowY + s.overflowX) &&
          (el.scrollHeight > el.clientHeight + 1 || el.scrollWidth > el.clientWidth + 1)) return el;
    }
    return null;
  }

  const speed = d => Math.abs(d) < DEAD ? 0 : Math.sign(d) * Math.min(45, (Math.abs(d) - DEAD) * 0.11);

  function step() {
    if (!on) return;
    const dx = speed(mx - ox), dy = speed(my - oy);
    if (dx || dy) (target || window).scrollBy(dx, dy);
    raf = requestAnimationFrame(step);
  }

  function stop() {
    if (!on) return;
    on = false;
    cancelAnimationFrame(raf);
    if (host) host.remove();
    host = null;
    document.documentElement.style.cursor = cursor;
  }

  function start(e) {
    on = true;
    ox = mx = e.clientX;
    oy = my = e.clientY;
    target = scrollableParent(e.target);
    cursor = document.documentElement.style.cursor;
    document.documentElement.style.cursor = 'all-scroll';
    host = document.createElement('div');          // closed, so the page's styles cannot reach it
    const root = host.attachShadow({ mode: 'closed' });
    const dot = document.createElement('div');
    dot.textContent = '↕';
    dot.style.cssText = 'position:fixed;left:' + (ox - 14) + 'px;top:' + (oy - 14) + 'px;width:28px;' +
      'height:28px;border-radius:50%;background:rgba(50,50,50,.78);color:#fff;border:2px solid #fff;' +
      'font:bold 18px/28px sans-serif;text-align:center;pointer-events:none;z-index:2147483647';
    root.appendChild(dot);
    host.style.cssText = 'all:initial;position:fixed;z-index:2147483647;pointer-events:none';
    document.documentElement.appendChild(host);
    raf = requestAnimationFrame(step);
  }

  addEventListener('mousedown', e => {
    if (on) { stop(); e.preventDefault(); e.stopPropagation(); return; }
    if (e.button !== 1 || !e.isTrusted) return;
    if (skips(e)) return;
    e.preventDefault();
    e.stopPropagation();
    start(e);
  }, true);
  addEventListener('auxclick', e => { if (on || e.button === 1) { if (!skips(e)) e.preventDefault(); } }, true);
  addEventListener('mousemove', e => { mx = e.clientX; my = e.clientY; }, { capture: true, passive: true });
  addEventListener('keydown', stop, true);
  addEventListener('wheel', stop, { capture: true, passive: true });
  addEventListener('blur', stop);
})();
