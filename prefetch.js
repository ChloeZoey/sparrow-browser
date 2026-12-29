// Prefetch on hover. When the pointer rests on a link for a moment, ask the engine to
// fetch that page ahead of the click, so the click can be answered from the page cache.
// Only plain page links; never ones that look like an action; at most forty a page; never
// from an encrypted page to a plain one. Nothing is done for touch, for keyboard use, or
// when the pointer only passes over. Needs the engine's LinkPrefetch feature (Sparrow turns
// it on for the pages that use this script).
(() => {
  const done = new Set();
  let timer = 0, over = null;
  const risky = /log-?out|sign-?out|sign-?off|delete|remove|unsubscribe|cancel|confirm|checkout|purchase|buy|vote|like|subscribe|download|login|logoff/i;
  function wanted(a) {
    let u;
    try { u = new URL(a.href, document.baseURI); } catch (e) { return null; }
    if (!/^https?:$/.test(u.protocol) || a.hasAttribute('download')) return null;
    if (u.protocol === 'http:' && location.protocol === 'https:') return null;
    if (u.href.split('#')[0] === location.href.split('#')[0]) return null;
    if (risky.test(u.pathname + u.search) || done.size >= 40 || done.has(u.href)) return null;
    return u.href;
  }
  document.addEventListener('pointerover', e => {
    if (e.pointerType === 'touch' || !e.target.closest) return;
    const a = e.target.closest('a[href]');
    if (!a || a === over) return;
    over = a;
    clearTimeout(timer);
    timer = setTimeout(() => {
      const href = wanted(a);
      if (!href || !document.head) return;
      done.add(href);
      // the engine's own prefetch, which keeps the answer in a cache of its own for the click
      const l = document.createElement('link');
      l.rel = 'prefetch';
      l.href = href;
      document.head.append(l);
    }, 200);
  }, { passive: true, capture: true });
  document.addEventListener('pointerout', () => { clearTimeout(timer); over = null; }, { passive: true, capture: true });
})();
