# Video and YouTube

[Back to the README](../README.md)

## Video

Videos are played by `mpv`, using Sparrow's own copy of `yt-dlp` in
`~/.local/share/sparrow/` (the latest official release, checked against its
SHA-256 list). If videos stop playing, update it under **Settings, Video**:
YouTube changes often.

Debian's own `yt-dlp` is too old for YouTube: `mpv` fails with "The page needs to
be reloaded". `yt-dlp` warns that YouTube support without a JavaScript runtime
is deprecated; it played without one when this was written.

Before playing, Sparrow asks for a quality (sound only to 1080p) and suggests one
from the computer's memory, processor, graphics device and screen. The
suggestion is an estimate, not a playback test: choose lower if it stutters.
"Always use this" stops the question; **Settings, Video** changes it back. H.264
is preferred and AV1 avoided where there is a choice. `mpv`'s buffer is limited
to 25 MB. `mpv`'s memory comes **on top of** the browser's, so on a very small
machine close other tabs first.

Measured on a virtual machine without 3D graphics (PSS of `mpv` alone, 30 s of
480p in a window): its default output used about 200 MB and 10.6 s of processor
time; **Settings, Video, Light video output** (`xv`, else `x11`) used 126 MB and
4.2 s. Only the `x11` half could be tested. With working graphics, leave it off.

On ARM boards such as the Raspberry Pi 3 and 4, **Settings, Video, Use this board's video
decoder** plays H.264 with the chip's own decoder. It is off by default and has not been tried on
a real board: see [Raspberry Pi and other ARM boards](raspberry-pi.md).

## YouTube ads

Video ads travel inside the data the page receives, so address filters cannot see them.
On YouTube (normal view, ad blocking on) Sparrow runs a small script before the page's
own scripts: it removes the ad entries from the player data and the feed, hides ad
containers, and as a last resort skips or fast-forwards an ad that still starts. It
costs next to nothing. YouTube changes its pages often, so this may need updating; if
ads appear again, the simple view and mpv never show them.

What was tested: the script against stand-in YouTube data (player data, a feed with ad slots,
`JSON.parse` and `fetch` responses: all ad entries removed, everything else kept), and on a
real watch page, which loaded and played normally with the script running. No ad was served
during that test, so removal of a real ad has not been seen; nor has the fast-forward fallback.
