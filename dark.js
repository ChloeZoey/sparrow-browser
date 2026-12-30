// Dark mode for sites without a dark theme of their own. Sites that have one
// are already using it, because the browser reports that dark is preferred.
// A page that still looks light gets inverted (see the style sheet in
// sparrow.c, keyed on data-sw-dark).
(() => {
  const ATTR = 'data-sw-dark';

  // Brightness of the first solid background at or above e; null if none.
  function behind(e) {
    for (; e; e = e.parentElement) {
      const m = getComputedStyle(e).backgroundColor.match(/[\d.]+/g);
      if (m && (m.length < 4 || +m[3] > 0.5))
        return (0.299 * m[0] + 0.587 * m[1] + 0.114 * m[2]) / 255;
    }
    return null;
  }

  function check() {
    const root = document.documentElement;
    if (!root || !document.body) return;
    root.removeAttribute(ATTR);         // measure the page's own colours
    // With no background set the canvas is white, unless the page asked for
    // the engine's dark one.
    const blank = getComputedStyle(root).colorScheme.includes('dark') ? 0 : 1;
    // A grid over the window. Dark header bars on a white page must not count
    // as a dark page, so it takes most of the points.
    let dark = 0;
    for (let x = 0; x < 5; x++)
      for (let y = 0; y < 5; y++) {
        const e = document.elementFromPoint(innerWidth * (x + 0.5) / 5, innerHeight * (y + 0.5) / 5);
        const b = behind(e || document.body);
        if ((b === null ? blank : b) < 0.45) dark++;
      }
    if (dark < 18) root.setAttribute(ATTR, '');
  }

  if (document.readyState === 'complete') {
    check();                            // run on a finished page: decide now
  } else {
    // A long page on a slow connection is read while it arrives.
    let wait = 250;
    const early = () => {
      if (document.readyState !== 'loading') return;
      if (document.body && document.body.childElementCount) check();
      wait = Math.min(wait * 2, 8000);
      setTimeout(early, wait);
    };
    setTimeout(early, wait);
    addEventListener('DOMContentLoaded', check);
    addEventListener('load', () => { check(); setTimeout(check, 1500); });
  }
})();
