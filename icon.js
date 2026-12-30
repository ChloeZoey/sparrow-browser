// The site's icon as SIDE x SIDE pixels, or null. Runs in the page's own process, in Sparrow's own
// script world, as the body of a function with the arguments "old" (the icon shown now) and SIDE.
// The engine's own way unpacks a site's icon in the browser's process, however large it is: a file
// of 250 KB can take a gigabyte there. Here the browser only ever gets the few pixels it shows.
const BYTES = 512 * 1024, LARGEST = 1024;

// not for Sparrow's own pages in place of one that failed or is dangerous: nothing goes to such a site
if (!/^https?:$/.test(location.protocol) || document.querySelector('meta[name=sparrow-page]')) return null;

const links = [...document.querySelectorAll('link[rel~="icon" i][href]')].filter(l =>
  /^https?:/.test(l.href) && !/svg/i.test(l.type) && !/\.svg([?#]|$)/i.test(l.href));
// the smallest that is large enough, else the largest
const rank = l => { const w = parseInt(l.getAttribute('sizes')) || 16; return w >= SIDE ? w : 100000 - w; };
const tries = links.sort((a, b) => rank(a) - rank(b)).slice(0, 2).map(l => l.href);
tries.push(location.origin + '/favicon.ico');

async function load(url) {
  const stop = new AbortController(), late = setTimeout(() => stop.abort(), 20000);
  try {
    const r = await fetch(url, { credentials: 'omit', signal: stop.signal });
    if (!r.ok || !r.body || +r.headers.get('content-length') > BYTES) return null;
    const reader = r.body.getReader(), parts = [];
    let n = 0;
    for (let p; !(p = await reader.read()).done;) {
      n += p.value.length;
      if (n > BYTES) return null;
      parts.push(p.value);
    }
    return await new Blob(parts).arrayBuffer();
  } finally {
    clearTimeout(late);
    stop.abort();       // or the rest still comes: reader.cancel() does not end the transfer
  }
}

// The larger side a picture says it has; 0: not a kind known here
function side(v, at) {
  const kind = v.getUint32(at);
  if (kind === 0x89504e47) return Math.max(v.getUint32(at + 16), v.getUint32(at + 20));     // PNG
  if (kind === 0x47494638) return Math.max(v.getUint16(at + 6, true), v.getUint16(at + 8, true));  // GIF
  if (kind === 0x28000000) return Math.max(Math.abs(v.getInt32(at + 4, true)),              // in an ICO
                                           Math.abs(v.getInt32(at + 8, true)) / 2);
  if (kind >>> 16 === 0x424d) return Math.max(Math.abs(v.getInt32(at + 18, true)),          // BMP
                                              Math.abs(v.getInt32(at + 22, true)));
  if (kind === 0x100) {                                                                     // ICO
    let most = 0;
    for (let i = 0; i < v.getUint16(4, true); i++) {
      const s = side(v, v.getUint32(6 + i * 16 + 12, true));
      if (!s) return 0;
      most = Math.max(most, s);
    }
    return most;
  }
  if (kind >>> 16 === 0xffd8)                                                               // JPEG
    for (let p = 2; ; p += 2 + v.getUint16(p + 2)) {
      const m = v.getUint16(p);
      if (m >> 8 !== 0xff) return 0;
      if (m >= 0xffc0 && m <= 0xffcf && m !== 0xffc4 && m !== 0xffc8 && m !== 0xffcc)
        return Math.max(v.getUint16(p + 5), v.getUint16(p + 7));
    }
  if (kind === 0x52494646 && v.getUint32(8) === 0x57454250) {                               // WebP
    const how = v.getUint32(12), three = p => 1 + (v.getUint32(p - 1, true) >>> 8);
    if (how === 0x56503858) return Math.max(three(24), three(27));
    if (how === 0x56503820) return Math.max(v.getUint16(26, true) & 0x3fff, v.getUint16(28, true) & 0x3fff);
    if (how === 0x5650384c) { const b = v.getUint32(21, true); return 1 + Math.max(b & 0x3fff, b >>> 14 & 0x3fff); }
  }
  return 0;
}

for (const url of tries) {
  if (url === old) return null;
  try {
    const data = await load(url), s = data ? side(new DataView(data), 0) : 0;
    if (!s || s > LARGEST) continue;
    const picture = await createImageBitmap(new Blob([data]));
    const canvas = document.createElement('canvas'), k = SIDE / Math.max(picture.width, picture.height);
    canvas.width = canvas.height = SIDE;
    const c = canvas.getContext('2d'), w = picture.width * k, h = picture.height * k;
    c.imageSmoothingQuality = 'high';
    c.drawImage(picture, (SIDE - w) / 2, (SIDE - h) / 2, w, h);
    picture.close();
    return [url, btoa(String.fromCharCode(...c.getImageData(0, 0, SIDE, SIDE).data))];
  } catch (e) { }       // not to be had, or not a picture
}
return null;
