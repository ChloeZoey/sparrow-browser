# Speed and memory

[Back to the README](../README.md)

## What it does to save memory

- Background tabs are unloaded. The number kept loaded depends on RAM: 1 up to
  768 MB, 2 up to 1.5 GB, otherwise 4. An unloaded tab (moon icon) reloads when
  you open it, and loses its scroll position and back history.
- A tab is not unloaded while you have typed into it, if you typed a password
  into it (while it stays on that site), while it plays audio or downloads, if
  it is a popup or has one open, shows the answer to a sent form, is being printed, or if you pin
  it. These can exceed the limit.
- Engine caches are kept minimal, drawing is done on the CPU, WebGL, WebAudio,
  camera/microphone and autoplay are off, and animations are reduced.
- Ads are blocked by rules compiled into the engine, not by a JavaScript add-on.
- No "huge" memory pages where they waste memory. Many systems back large memory areas with
  2 MB pages, so a few bytes used keep 2 MB in memory, and the engine reserves big areas and
  uses them thinly. Sparrow turns them off for itself and the programs it starts. On
  computers with more than 2 GB the page processes take them back, because scripts that build
  much data ran up to 55% longer without them. Measured here: 30-40 MB less with one page
  open on an 8 GB computer, with no slower scripts; 40-50 MB less on computers with 2 GB or
  less. When memory is already full the system breaks such pages up by itself, so the gap
  narrows; under a 512 MB and a 384 MB limit the same pages loaded and failed either way.
  This only matters where `/sys/kernel/mm/transparent_hugepage/enabled` says `[always]`
  (the case on the Debian 13 test computer); with `madvise` or `never` nothing changes.
  `SPARROW_KEEP_HUGE_PAGES=1` leaves the system's choice alone. Programs Sparrow starts
  (mpv, the DNS helper, a file opened from Downloads) inherit the setting, which does
  them no harm.
- The browser window does not load the 3D graphics libraries (Mesa and its LLVM compiler)
  that the toolkit would otherwise bring in: nothing here draws with them, and they cost
  17 MB. `GDK_GL` and `__EGL_VENDOR_LIBRARY_FILENAMES` in the environment win if you set them.
  The EGL part is only done with WebKitGTK 2.54 or newer: older engines (Debian 12) need the
  driver to start a page at all, so there this saving is not made.

## Memory savers

| Option (page in Settings) | Measured effect | Price |
|---|---|---|
| Tabs kept loaded (Speed and memory) | each extra tab costs a page's memory | more saves reloading on slow processors |
| Run page scripts without the compiler (Speed and memory) | about 25 MB per page | more processor time; web apps slower |
| System memory allocator (Speed and memory) | 5-15 MB less on light pages; 12 MB more on BBC News, 160 MB more on a script-heavy page | 10-40% more processor time; rarely worth it |
| Block scripts from other sites (Page content) | 60-100 MB on news pages, none on Wikipedia | comments, sign-in and payment boxes often break |
| Load embedded boxes when clicked (Page content) | about 180 MB on a page with two embedded videos | verification and map boxes need a click |
| Pause a page when the memory runs out (Speed and memory; on) | the computer answers again within seconds instead of minutes | you decide whether to stop the page |
| Simple view for YouTube (Video) | search results: about 240 MB instead of 600-650 MB | no comments or subscriptions |

## Page cache

Settings, Connection and cache: **off**, **small** (the default) or **full**. A cache keeps copies of the
files of pages you visit, so a second visit loads faster and fetches less. Measured on
two and four cores with real sites, visiting the same page twice in one session: busy
news pages loaded the second time in about 0.3-0.4 s instead of 0.5-0.7 s and fetched
15-30% less; Wikipedia (almost nothing cacheable) gained nothing. Memory was the same with
the cache on or off, and it used about 5 MB of disk for a few busy pages (the engine keeps
it within bounds). A second visit is quicker even with the cache off, because connections
are reused. The cache files tell anyone who can read your account which sites you visited,
so there is a box to empty it whenever Sparrow closes, and "Clear browsing data" empties it.
Private tabs never use it. Slow-connection mode always uses the full cache. The engine
re-checks a cached file with its server when a page is revisited, and a blocking rule cannot
stop that, so Sparrow **empties the cache whenever you change a blocking, picture or site
setting, or the block lists are updated**: nothing cached under looser rules is left to slip past
stricter ones. (Hand-editing config.ini does not do this.)

## Optimize

Settings, This computer, **Optimize...** (also offered at the end of the first start) is
one window that runs everything that speeds Sparrow up, each step optional with a
plain description:

1. **Update the lists**: downloads and prepares the block lists, your own lists and the
   lists of dangerous sites again (ticked unless that happened in the last day);
2. **Load common sites ahead**: opens about twenty sites (Wikipedia, Bing, Hacker News,
   BBC, the Guardian, GitHub, Stack Overflow and so on, heavier ones only on computers
   with enough memory), your search engine, your start page and your first bookmarks, one at a time
   in tabs that close by themselves, with the ad blocker on. Their pictures, styles and
   scripts are kept in the page cache, so the next visit loads from disk. Cookies and
   site data those sites set during the run are removed afterwards (data that was already
   there is left alone). It is skipped when the page cache is off or the disk has under
   400 MB free;
3. **Test which settings suit this computer**: the existing test, started for you.

The window says what it is doing and what it cost: how many sites loaded and how big
the page cache is.

What it gained, measured: loading each site in a new session with only the cache carried over
(cookies removed, as the step does) against an empty cache, median of three on two cores:
Hacker News 1.06 to 0.64 s, GitHub 2.79 to 2.26 s, BBC News 1.06 to 0.92 s, Wikipedia 1.97 to
1.76 s; the Guardian and Stack Overflow showed no change. So the gain is real but modest, and
largest for sites with many files that do not change. The default cache ("small") keeps about
17 MB for these sites; "full" (Settings, Connection and cache) keeps more.

## This computer

Settings, **This computer**:

- **Setup suggestions**, with green ✓ / amber ! / red ✗ marks: memory,
  compressed swap (zram), swappiness, /tmp, out-of-memory protection, processor
  speed setting, graphics, desktop effects, disk space, video parts. Sparrow only
  reads; commands are shown for you to run, adapted for systems without systemd.
- **Test this computer**: measures which settings help on this machine, every setting that
  can change speed or memory, each in its own fresh browser, compared with the defaults.
  Nothing changes by itself; results are kept, shown on `sparrow:benchmark`, with a **Turn
  on** link where a setting helped. Four groups, any of which can be unticked (all ticked
  when you open it; the **Optimize** step runs only the first two):

  | Group | Settings tested | Judged by |
  |---|---|---|
  | Graphics card and more threads | card, threads, both | scrolling (frames per second, processor time), load time, memory |
  | Memory savers | no compiler, system allocator, block other sites' scripts, load boxes on click | memory, processor time |
  | What pages load | big / on-screen / all pictures held back, fonts and video, cookie notices, simple view, slow-connection mode, simple view for YouTube; for comparison only: no ad blocking, desktop pages, no JavaScript, dark mode | memory, load time, processor time |
  | Waiting | full cache, no cache, prefetch on hover, spare page process, reading files in advance, preparing lists on several cores | a second visit; following a link after pointing at it; a page in a new tab; starting from the disk; preparing the ad rules |

  Each page run loads Wikipedia, BBC News or the Guardian, lets it settle, notes memory and
  processor time, then scrolls it for eight seconds. Because whoever loads a site first pays
  for the cold network and server caches, each site gets a warm-up load that is thrown away,
  the defaults are measured both before and after the settings, start-up is timed three times
  each, and a timing difference earns a "Turn on" only if at least two sites show it. The waiting settings (and the defaults)
  also visit the page again, point at a link for 1.5 s and follow it, and open a new tab.
  "For comparison" rows are never offered, because they would switch off blocking or change
  what you see. Not tested, because a short test cannot show them: the start-up address
  lookup, the idle cache refresh, mpv's light video output and encrypted DNS. The start-from-disk
  test asks the system to forget Sparrow's files first, which it may ignore. Optionally runs
  BrowserBench Speedometer. One pass of everything is about half an hour on a fast virtual
  machine, much longer on an old one (an estimate is shown first; **Thorough** runs three
  passes). One pass is noisy: treat small differences as nothing.

## Work done ahead of time

Five more ways to be quicker, each a setting (Speed and memory, or Connection and cache for
the cache refresh), with what was measured:

| Setting | Default | What it does | Measured |
|---|---|---|---|
| Look up the search engine and bookmarks at start-up | on (does nothing with encrypted DNS) | Asks the engine to resolve the addresses of your search engine, start page and first bookmarks a moment after starting. Only DNS: the engine has no call for opening the connection itself without a page process, which would cost memory | the first lookup of a site took 30-215 ms here (about 90 ms typical); that is the most it can save, per site, once |
| Refresh the page cache while idle | off | Repeats Optimize's "load common sites ahead" once a week (`cache-refresh-days`), only after five quiet minutes with 700 MB free, stopping when you return; a stopped run is retried in six hours | a run loads 19 sites and downloads about 35 MB; the cache gain is in the Optimize section above |
| Read Sparrow's files into memory at login | off | Writes `~/.config/autostart/sparrow-preload.desktop`, which runs `sparrow --preload`: it asks the system to read the engine libraries, its helper programs and (with 1.5 GB or more) the prepared blocking rules into the file cache at the lowest priority, then exits. Desktops that ignore that folder need the command in their own start-up list | **not measured**: on this machine a 92 MB library reads in about 110 ms whether or not it is in the cache, so no difference could be shown. It is meant for slow disks |
| Keep a page process ready for the next tab | off | Holds one started page process, never navigated (so no blank page appears in the back history); the next tab that loads without typing takes it, and a new spare is made four seconds later. Dropped when memory runs short; not for private tabs | the spare is a 50 MB process. A link opened in a new tab showed its page in 0.07 s after switching to it, against 0.21 s: **0.14 s sooner**. A tab you open and type in gains nothing, because its process starts while you type |
| Load a link in advance when the pointer rests on it | off | After 200 ms on a link, adds `<link rel=prefetch>` (the engine's own prefetch, turned on per page; needs WebKitGTK 2.42, so it does nothing on Debian 12's 2.40). Skips action-like addresses (logout, delete, buy, ...), plain links from secure pages, touch, private tabs, slow-connection mode, the simple view and a cache that is off | a page that takes 1.5 s to arrive opened in 0.11 s after a rest on its link (one request instead of two); on Hacker News and GitHub, on a fast connection, **no measurable difference** |

(An earlier try used an ordinary fetch instead of the engine's prefetch; the engine kept
none of its answers, so the click still waited.)

## Cores, threads and the graphics card

Sparrow does not do much itself: the engine runs the browser window, the network, **each
loaded tab** and the video player as separate programs, so they use different cores without
any setting. By default a tab is drawn on the processor, mostly on one thread: old graphics
drivers are where accelerated drawing breaks, and it costs less memory. Video in mpv already
uses the card's decoder where it can (`--hwdec=auto-safe`) and all cores. Preparing the block
lists can use several cores (Settings, Speed and memory; 150-330 MB more while it works; 30% faster on
two cores, 2-7 times on four).

Two more options (Settings, Speed and memory; both **off by default**, both need a restart):

- **Draw pages with the graphics card (GPU).** Switches the engine to accelerated compositing
  and drawing, lets the toolkit use OpenGL again and turns on WebGL.
- **Use more threads on several cores.** Lets page scripts use the engine's top compiler
  (its own thread) and, with the graphics option on, paints pages on more threads (cores
  minus one, at most eight; engines from 2.44). Without the graphics option no painting
  threads are used. On this 8-core machine the engine already uses four painting workers.

**Which is faster depends on the computer.** Settings, This computer, *Test this computer*
now measures all of them (graphics card, threads, both) next to the defaults: memory, load
time, processor time, and scrolling (frames per second and processor time while a page is
scrolled for eight seconds), with a "Turn on" link where one helps.

**Whether the card is really used:** "How Sparrow is running" says whether a page process
has a graphics device (`/dev/dri/...`) open; "on, but ... still in software" means the driver
draws on the processor, which is slower than leaving the option off. Its button **Engine's
graphics report** opens the engine's own page naming the renderer (`llvmpipe` or `softpipe`
mean software). Your user needs access to `/dev/dri` (normally given by the desktop, or the
`render`/`video` groups).

**If windows or menus come up black or empty** with the card on (nothing crashes then, so
Sparrow cannot notice), start `sparrow --no-gpu`, which starts without it, and untick it.

**If it breaks:** if Sparrow does not stay running for half a minute with the card on, or two
page processes crash, the option switches itself off and says so. `sparrow --no-gpu` starts
once without it; or set `gpu=false` in `~/.config/sparrow/config.ini`.

**Measured on a VirtualBox machine with 3D acceleration (128 MB video memory)**, 8 cores,
three rotated passes, medians; "processor time" is the virtual machine's only, not the host's:

| | default | card | card and threads |
|---|---|---|---|
| Animation-heavy test page, frames/s | 23 | 43 | 44 |
| Plain scrolling page, processor s per 8 s of scrolling | 4.1 | 2.8 | 2.8 |
| Wikipedia / BBC / Guardian, frames/s | 57 / 54 / 58 | 56 / 56 / 50 | 59 / 59 / 51 |
| Same sites, processor s per 8 s of scrolling | 3.1 / 3.6 / 6.2 | 4.4 / 4.9 / 8.2 | 4.4 / 5.1 / 8.6 |
| Memory, whole browser | 165-354 MB | 55-80 MB more | the same as the card alone |
| First page after starting | 0.34 s | 1.5-5 s | the same |

Later visits in a session were as quick as by default (10-20 ms for a local page), new tabs
about 50 ms slower. So on that machine the card helps heavy animation, not ordinary sites,
and costs memory and seconds at each start: **leave it off there** unless animation matters.
Threads made no consistent difference. No switch tried removed the start delay.

**Blank pages on VirtualBox and VMware.** With their 3D driver (`vmwgfx`) the engine drew but
nothing appeared, without any crash. Sparrow now copies finished frames through ordinary
memory on that driver (a checkbox under the graphics option turns this on or off by hand,
also for other hardware that shows blank pages). The card still does the drawing.

With a software driver (no 3D acceleration) the option only costs: about 140-170 MB more and
more processor time. Nothing has been tested on physical graphics hardware.

## How Sparrow is running

Main menu, or Shift+Esc. On top, four large figures: the computer's memory, Sparrow's share of
it, processor use, and requests blocked. Below them the tabs, biggest first, with their state
(showing, in background, asleep), memory (tabs that share a process say "shared"), data
downloaded and kept on disk; "Put tab to sleep" frees a tab's memory. Then the details: where
Sparrow's memory goes (pages, browser window, network, video player), programs, load, swap,
waiting for memory, page cache, data of sites, and the graphics card. The button at the top
right copies the figures as text, for a report. It updates every two seconds while open and
costs nothing when closed. Memory is PSS (shared memory counted fairly).

## Making a weak machine cope

How much is needed: 1 GB is comfortable, 512 MB opens any site one at a time, 256 MB (or 192 MB with zram)
is enough for light ones. See [How little memory is enough](measurements.md#how-little-memory-is-enough).

- Use compressed swap (zram): `sudo apt install zram-tools`. On a machine with
  under 1 GB this matters more than anything the browser can do. Keep some disk
  swap as well.
- Run a light window manager and close other programs.
- Prefer mobile or "lite" versions of heavy sites.
