// YouTube ads, normal view. The ads come inside the video's own data, so address
// filters cannot see them. This removes them from that data before the player reads
// it, and as a second line skips any that still start. Runs in the page's own world.
(() => {
  if (window.__swYt) return;
  window.__swYt = 1;
  const AD_KEYS = ['adPlacements', 'playerAds', 'adSlots', 'adBreakHeartbeatParams'];
  const AD_ITEMS = ['adSlotRenderer', 'promotedSparklesWebRenderer', 'displayAdRenderer',
                    'bannerPromoRenderer', 'statementBannerRenderer', 'inFeedAdLayoutRenderer'];
  function prune(o, depth) {
    if (!o || typeof o !== 'object' || depth > 24) return;
    if (Array.isArray(o)) {
      for (let i = o.length - 1; i >= 0; i--) {
        const it = o[i];
        if (it && typeof it === 'object') {
          const c = it.content || it.richItemRenderer && it.richItemRenderer.content;
          if (AD_ITEMS.some(k => k in it || (c && typeof c === 'object' && k in c))) { o.splice(i, 1); continue; }
          prune(it, depth + 1);
        }
      }
      return;
    }
    for (const k of AD_KEYS) if (k in o) delete o[k];
    for (const k in o) {
      const v = o[k];
      if (v && typeof v === 'object') prune(v, depth + 1);
    }
  }
  function hold(name) {
    let v;
    try {
      Object.defineProperty(window, name, {
        configurable: true,
        get() { return v; },
        set(x) { try { prune(x, 0); } catch (e) {} v = x; }
      });
    } catch (e) {}
  }
  hold('ytInitialPlayerResponse');
  hold('ytInitialData');
  const parse = JSON.parse;
  const AD_WORDS = /adPlacements|playerAds|adSlots|adSlotRenderer|promotedSparkles|displayAdRenderer|bannerPromoRenderer|inFeedAdLayoutRenderer/;
  JSON.parse = function (text) {
    const r = parse.apply(this, arguments);
    try { if (r && typeof r === 'object' && typeof text === 'string' && AD_WORDS.test(text)) prune(r, 0); } catch (e) {}
    return r;
  };
  const json = Response.prototype.json;
  Response.prototype.json = function () {
    const mine = this.url && this.url.indexOf('/youtubei/') >= 0;
    return json.apply(this, arguments).then(r => { try { if (mine) prune(r, 0); } catch (e) {} return r; });
  };
  function skip() {
    const p = document.querySelector('.html5-video-player.ad-showing, #movie_player.ad-showing');
    if (!p) return;
    const b = p.querySelector('.ytp-skip-ad-button, .ytp-ad-skip-button, .ytp-ad-skip-button-modern');
    if (b) b.click();
    const v = p.querySelector('video');
    if (v && isFinite(v.duration) && v.duration > 0) {
      v.muted = true;
      v.playbackRate = 16;
      if (v.currentTime < v.duration - 0.2) v.currentTime = v.duration - 0.1;
    }
  }
  setInterval(skip, 400);
})();
