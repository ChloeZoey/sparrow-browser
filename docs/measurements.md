# What was measured

[Back to the README](../README.md)

On a fast 64-bit Debian 13 virtual machine with WebKitGTK 2.54, one page open, memory of
all browser processes (PSS) 8 seconds after the page's title appeared, median of three starts
(`tests/perf.sh`, December 2026), compared with the same program running the engine at its
default settings without blocking (`--no-tuning`):

| Page               | Sparrow | Engine defaults |
|--------------------|---------|-----------------|
| Blank              | 136 MB  | 239 MB          |
| Wikipedia article  | 245 MB  | 374 MB          |
| BBC News           | 321 MB  | 436 MB          |
| Guardian front     | 305 MB  | 437 MB          |
| Mastodon (explore) | 372 MB  | 538 MB          |
| YouTube home       | 299 MB  | 426 MB          |

The window also appeared sooner (about 95 ms against 160 ms) and every page's title 100-170 ms
sooner. YouTube's home page goes on loading after its title appears; these figures are from
8 seconds after it.

Sites change daily, so expect different numbers. The network of the earlier measurements
blocked some ad servers by DNS, so the figures do not isolate the ad blocker's share.
The cookie/popup list added roughly 5-25 MB per page.

Single news articles, imitating a 768 MB machine on one processor core (median
of 3; memory in MB / processor seconds to load):

| Page | Default | Simple view | Other sites' scripts blocked |
|---|---|---|---|
| Wikipedia article | 300 / 3.2 | 252 / 1.9 | 303 / 3.3 |
| BBC News article | 328 / 5.2 | 230 / 1.2 | 226 / 1.3 |
| Guardian article | 294 / 2.1 | 244 / 1.3 | 235 / 1.4 |

Both articles still rendered fully with other sites' scripts blocked. Many big
sites load their own code from a second domain, which that option also blocks,
so some menus or buttons may stop working.

Tried and left out because they measured no saving: turning off audio/video,
background workers or link preloading, and a "use more memory to save processor
time" engine mode.

### How little memory is enough

Measured on 2026-12-29 on a whole small computer (`tests/torture/small.sh`): Debian 12 with only a window manager,
so the system, the desktop and the engine's files all count, as on a real one. The system alone used 50-60 MB.
Pages opened one after another in one tab: a light page (NPR's text version), a Wikipedia article, the
Guardian, BBC News, YouTube. "Swap" means compressed swap in memory (zram, half the memory's size).

| Memory | Swap | Light page, Wikipedia | Guardian, BBC, YouTube |
|---|---|---|---|
| 1 GB | none | fine | fine, about 260 MB left |
| 512 MB | none | fine | all load; tight from the second on, YouTube slow |
| 384 MB | none | fine | too much for the Guardian; BBC and YouTube loaded |
| 320 MB | none | fine | the same |
| 256 MB | none | work; Wikipedia takes four times as long to open | too much |
| 256 MB | zram | work | too much for the Guardian |
| 192 MB | zram | light page works, Wikipedia is slow | very slow or not at all |
| 160 MB | zram, and the savers below | load, too slow to use | not tried |
| 192 MB and less | none | not usable | not usable |

- **Comfortable:** 1 GB. **Any site, one at a time:** 512 MB. **Light sites:** 256 MB, or 192 MB with zram.
- "Too much" means the page is paused or ended; Sparrow 0.1.5 itself stayed up in every run
  from 256 MB, and from 192 MB with zram.
- The very first start, which prepares the block lists, worked at 384 MB without swap and at 256 MB with zram.
  At 256 MB without swap and at 192 MB with zram the system ended that work: Sparrow ran, but without blocking ads (the
  shield is orange then).
- The savers "no compiler for scripts", "block scripts from other sites", "load boxes when clicked" and
  "system allocator" together did not make 192 MB without swap usable.
- This computer was emulated, so its times say nothing about yours. A real one with an old hard disk waits
  longer when it is short of memory. A full desktop (GNOME, KDE) needs several hundred MB more.

**Pausing a page that is too heavy** (new in 0.1.5). Without swap, a computer short of memory drops parts of all
programs and reads them back from the disk, over and over. With the Guardian loading, time until a new tab appeared:

| Memory | without the pause | with it |
|---|---|---|
| 256 MB | more than 337 s, until the system ended the page | 3-4 s once paused (its page complete after 49 s) |
| 384 MB | 266 s, until the system ended the page | 36 s once paused |

The pause comes after half a minute of this. The emulated computer was about 27 times slower than the one it ran on.

Earlier, with a limit on the browser alone (`tests/memlimit.sh`): at 512 MB all sites loaded, at 384 MB
Mastodon's page ran out of memory in every run.

## The memory and CPU pass

Measured with a heavy test page plus Wikipedia open, then idle, repeating each variant:

| Tried | Result |
|---|---|
| Toolkit GL off and EGL driver list hidden | **kept**: browser window process 70-72 MB down to 49-54 MB (-17 to -22 MB); page and network processes unchanged |
| JavaScript engine options (RAM size, heap growth, one GC thread, no concurrent GC, no DFG tier) | no change beyond run-to-run noise; not used |
| malloc settings (one arena, trim thresholds) | no change; not used (the optional system-allocator saver stays as it was) |
| Compiler flags: `-O2`, `-flto`, `-fno-plt`, stripping | the program differs by 6-40 KB of file that is not resident; `-Os` kept |
| Fourteen engine switches (encrypted media, media source, WebRTC, local database, DNS prefetch, quirks, canvas acceleration, text-area resizing, hyperlink auditing, XSS auditor, frame flattening ...) switched off | page process 83-85 MB with every one of them: unused engine features cost nothing; none used |
| Intelligent tracking prevention off | network process 37 MB either way (about 1 MB); not worth the lost protection |
| Dropping the 91,000 rules that block a plain domain (10 rule files down to 1) | page process 83 down to 78 MB, but most of the blocking is lost: rejected |
| Idle: window 0.0 % processor, network 0.0 %, page 0-0.3 %, 2-4 wakeups a second | nothing to trim |

One small page costs about 75 MB in its page process with blocking off and about 83 MB with
it on; the engine itself is most of that. Small changes: the total RAM figure is read once,
not every five seconds.

A second pass (December 2026) measured each start the same way with `tests/perf.sh`: time to
the window and the first page, processor time, and memory of every process, median of five
starts, on local pages (blank, a news-like page, a page whose script builds much data) and on
Wikipedia, BBC News and lite.cnn.com. The rows above were measured with huge pages on, which
can hide differences smaller than 2 MB a process.

| Tried | Result |
|---|---|
| No huge memory pages, in every process | **kept for the window and network process**: 41-49 MB less in all on every page, the same processor time on real sites, but the data-building script ran 55% longer |
| ... and page processes take them back above 2 GB of memory | **kept**: 30-40 MB less than the system default, scripts as fast as before |
| The same under a hard memory limit, no swap (512 MB, 384 MB) | 45 MB less while there is room; near the limit the system breaks huge pages up itself and the gap closes. The same pages loaded (and the same one ran out at 384 MB) either way |
| Starting the first page's process while the window is built | rejected: on a fast computer the page came 20-30 ms sooner, but the window always appeared 25-80 ms later, and on a throttled one both were later |
| A full garbage collection of a page's scripts once it is quiet | rejected: 0-10 MB back, usually 1-3 MB, through an engine function that is not public |
| The system memory allocator option, measured again | 5-16 MB less on blank, news-like and Wikipedia pages, 12 MB more on BBC News, 163 MB more on the data-building page, 10-40% more processor time everywhere: it stays an option, off, and its description says so |
| Building the window (15 ms widgets, 17 ms showing them), loading block lists (25 ms), the danger lists (0.5 MB of memory) | ordinary costs; nothing to gain |

### Later in December 2026

Counted rather than timed (instructions, private memory of the window process, calls that wait for
the disk), on Debian 13 with WebKitGTK 2.54, interleaved runs of local pages, five or six each.

| Tried | Result |
|---|---|
| Freeing the main and shield menus after use | **kept** (a leak): about 210 KB for every opening |
| Address-cleaning patterns compiled only when a piece of their text is in the address | **kept**: 1.36 to 0.12 million instructions per address with a "?", 0.1 MB less per page process; the processor time of a page did not change measurably |
| Dangerous hosts kept as 64-bit hashes instead of names | **kept**: 0.5 MB less |
| Window icon pictures freed once the X server has them | **kept**: about 0.6 MB less (nothing on Wayland) |
| Session file written only when it changed | **kept**: 6 to 2 waits for the disk at the start and for a new tab |
| Freed memory handed back after the settings window closes | **kept**: 2.1-2.7 MB (not on musl) |
| The same after start-up | rejected: 55 KB |
| Not counting the bytes of files without a stated length | rejected: no difference |
| Autoscroll script off | rejected: within the noise |
| Fewer wakeups when idle | nothing to gain: 2.4 a second for the whole browser |

Together the window process needs about 1 MB less private memory (15.2 to 14.2 MB).
