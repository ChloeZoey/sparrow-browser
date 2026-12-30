# QA pass (requested 2026-12-01, user away for many hours)

Brief from the user: rigorously test all features, including as a user doing
common things intuitively; look for unexpected behaviour; try to break things;
fix as seen fit.

Rules: never run sudo/apt/pkexec for real; never touch the user's own Sparrow
folders (~/.config, ~/.local/share, ~/.cache); test with XDG overrides in the
scratchpad; delete only own test folders, by explicit name.

Test harness (scratchpad, /tmp, may vanish): lib.sh, server.py on :8765, Xvfb
:99 (3 bytes per pixel: shot.py), mkdrv.py builds a settings-driver binary.
Window: real coords; menu button x=981 y=17; shield ~942; star 901; light 863;
padlock 167. Settings tabs: 0 Appearance, 1 Blocking, 2 Memory, 3 Video,
4 General, 5 This computer, 6 Troubleshooting.

## Before QA: finish the open batch

- [x] light view links (YouTube description/channel)
- [x] YouTube light view inconsistency (mobile+light, shared host settings)
- [x] icon-only shield, blocked count
- [x] This site dialog
- [x] security lists + warning page
- [x] custom block lists
- [x] reset / troubleshooting
- [x] system check (traffic lights)
- [ ] benchmark: full run, results page, apply links, cancel
- [ ] measurements for security lists; README; regression run

## QA plan

1. Code review of all source (done once: findings 1-12)
2. Build/install from a clean copy; first launch as a new user
3. Everyday use by mouse and keyboard: address bar, tabs, back/forward,
   bookmarks, find, zoom, print, downloads, popups, dialogs, shortcuts
4. Break it: odd input, hostile pages (alert loops, popup floods, huge pages,
   crashes, endless loads), corrupt or missing config/session/list files, no
   disk space, no network, many tabs, rapid actions, dialog + close races
5. Feature by feature: blocker, custom lists, security, images, light, dark,
   video, search, site/settings dialogs, system check, benchmark, reset
6. Memory leaks over long use; zombie processes
7. Re-run all regression scripts after fixes

## Findings (from code review; fixed, to be verified by test)

1. "Restart Sparrow" kept switched-off memory options on (inherited env)
2. Background list update reloaded the current page (loses typed form data)
3. Router addresses (192.168.x.x, *.local) opened over https
4. A search containing "://" was treated as an address; mailto: and e-mail
   addresses mishandled
5. Cancelled benchmark run could be recorded in the next test
6. After one refused "unsaved changes", later closes never asked again
7. Very long download file names would fail
8. A link click inside a frame could apply the frame's site settings to the tab
9. Missing common actions: reopen closed tab, Ctrl+1..9, middle-click close,
   F11, F6, Esc in address bar / to stop loading, mouse back/forward buttons

## Security review (tested against local hostile pages: scratchpad server2.py)

### Found, fixed, retested
S1  Any web page could read sparrow:home (the bookmarks) by XHR. Now refused:
    scheme is local + display-isolated, and the handler checks who asks.
S2  Danger list bypass: "site.com." (trailing dot) and subdomains of a listed
    host were opened. Both blocked now. Single-label names ("localhost") do not
    extend to subdomains: in test s5 "sub.localhost" loading is EXPECTED.
    False positives checked on the real lists (18,499 hosts): no well-known
    shared-hosting parent is listed; matching stops at the registered name.
S3  target=_blank link to a listed site replaced the OPENER page with the
    warning. Warning now appears in the new tab.
S4  Downloads without consent: cross-site frame saved a .desktop file; a script
    saved 12 files; run.sh saved silently. Now: ask each time, frames refused,
    one refusal silences the page until the user clicks in it again,
    program-type files default to Cancel.
    A second review found this first fix incomplete: script-made downloads
    (blob:, data:, <a download>) still saved silently. The question now sits at
    the destination step that every download passes. Retested; approved blob
    exports work, also with the address revoked at once.
S5  Page could fake the blocked count with console.log (reached 100000).
S6  "paypal.com@evil" shown as typed in the address bar; user@ now hidden.
S7  window.close() on the only tab closed the whole browser.
S8  One click opened 15 windows (now 3 per burst); endless alerts (now 3 in
    quick succession; dialogs more than 1 s apart are never limited, tested
    with 6 confirms 2 s apart).
S9  Frozen page's process kept using a CPU core after its tab was closed.
S10 Second Ctrl+W after "Stay on page" closed without asking.
S11 Hardening: control characters stripped from typed addresses, scheme
    allowlist, custom search must be http(s), start page checked the same way,
    custom lists must be https, warning key random UUID and single use, reset
    marker removed if restart fails, clear data also forgets closed tabs and
    allowed dangerous sites, Sparrow folders forced to mode 700, closing with
    downloads running asks instead of hiding the window.

### Checked, no problem found
- javascript: with tab/newline/control tricks (pasted): did not run
- popups inherit blocker and settings
- stalled / 204 navigations do not spoof the address bar
- full screen: toolbar stayed visible on Xvfb; NOT checked under a window manager
- look-alike (Cyrillic) host shown as xn--
- external schemes (apt:, ssh:, steam:, file:, magnet:) launch nothing
- password prompt from a cross-site image: none shown
- local HTML file cannot read other files (fetch, XHR, frame)
- WebRTC absent; location denied; self-signed/wrong-host/untrusted certificates
  rejected; mixed scripts blocked; no padlock on Sparrow's own warning screen
- right-to-left override in file names neutralised by the engine
- page processes run in bwrap; home folder and Sparrow cookies not visible

### Known, not fixed (by nature)
- Engine vulnerabilities: only distro updates of WebKitGTK fix these.
- yt-dlp download is checked against a checksum from the same source: protects
  against corruption, not against a compromised release.
- A local HTML file can still send network requests (as in other browsers).
- The danger list only checks pages and frames, not images/scripts.
- Block lists are fetched over HTTPS without signatures.

## QA findings from testing

10. An unreadable line in the saved session (damaged file) crashed the browser at
    every start. Session, bookmarks and typed text are now validated. Fixed.
    Also tried: garbage config/sites/setup/filter/security files, bad values,
    300-tab session, odd command lines: all survived.
    AddressSanitizer/UBSan stress run (rapid tabs, close races, popups): clean.
11. Clean copy of the source could not be installed (filters/*.json never made
    by the documented steps). `make` now makes them (best effort). Fixed.
12. Quitting at the optional test offer or the mpv question repeated the whole
    first-time setup (downloads + compile) at the next start. Fixed.
13. Cancelled benchmark: untried settings were reported as "failed". Now "not
    run". Cancel itself leaves no processes behind (tested at 3 s and 22 s).
14. A page without a title kept the previous page's title (tab and window).
15. F5 / back-forward on a form result sent the form again without asking
    (server log showed two POSTs). Now asks, Cancel is the default.
16. Typed mailto:/tel: did nothing, and clicked ones failed silently with no mail
    program. Now says so.
17. A bookmark that could not be saved (full disk) looked saved. Now reported.
    Full disk (tiny tmpfs) otherwise fine: old files stay intact.
    Offline and never-answering first launch: finishes with included lists.
18. A download could be pointed at a dangling symlink name (it failed, nothing
    written outside); such names are now skipped.
19. Settings: Troubleshooting tab was hidden behind a scroll arrow; "darken all
    other sites" stayed clickable with dark mode off. Both fixed.
Long run: 150 tab cycles (30 hung pages): memory, handles, processes flat, no
zombies. Random input, 6 seeds on the sanitizer build: no reports, no CRITICAL.
(Busy page processes seen right after one killed run exited on their own.)
20. Quitting during the video-helper step also repeated setup. Fixed.

## Final state
Regression of 20 scripts on the final build: as expected, 0 CRITICAL.
Also rerun: reset (symlinked outside files untouched), custom lists and This
site window, video playback through the light view button.
Note: "localhost" in a hosts-style custom list is skipped by design.
Report for the user: QA-REPORT.md

21. "Finish in background" chosen after the download had just finished left a
    hidden process running. Fixed and tested (driver: timed close and answer).
    The dialog limit now does nothing if the engine's dialog cannot be watched
    (unverified internal name on 2.40), so questions are never swallowed there.
    After 21, rerun: download gate and dialog scripts (gate, s8). The other
    18 regression scripts ran on the build just before it.

## Later: right-click menus, video quality, address cleaning

New files: menus.h, clean.h. Test scripts: scratchpad rclick/ (own server on
:8780). Menus are pictured with `xwd -id` (the root window shows them black on
Xvfb); move the pointer, pause, then click (an instant jump from a hovered
toolbar button swallows the click, which is a synthetic-input effect).

- Content blocker "redirect" rules compile on 2.54 but are not applied
  (page, image and fetch tried), so cleaning is in the page extension.
- Cleaning tested: link click (address bar shows cleaned), image, fetch,
  redirect step, redirect that insists on its parameter (no loop), link in a
  frame (stays in the frame), form POST untouched, typed address, off for all
  sites, off for one site (also toggled while running), unwrapped redirect to a
  listed host shows the warning, javascript: and %00 targets refused, all 891
  patterns compile. About 260 KB per page process.
- Quality: each choice fetched its own size in H.264 (a [fps<=30] preference
  first made 720p/1080p give 480p on a 60 fps video: removed). Real mpv played
  480p and sound only. Dialog, stored choice, Escape tested.
- Menus tested: link, page, image, selection, text field, tab, tab row, back,
  address bar; duplicate, close others/right, reopen, copy, paste and go,
  bookmark, remove bookmark on the start page, search selection, download
  linked file (still asks, Cancel default for .desktop), unsaved input.
- Not tested: mute, "open image/video in new tab", popups' menus.
- Found on the way, older: "save link" downloads skipped the dangerous-site
  lists (now checked); "page is not responding" showed while "leave this page?"
  waited (fixed).

## Polish pass

Found by using it (screenshots at 1000x680 and 800x600):
- Load errors were the engine's bare one-line text. Now a page per kind of
  error, with Try again / Go back (links handled by Sparrow, no scripts);
  cancelled loads, refused downloads, warning pages and links for other
  programs are filtered out and leave the page alone. Tested: connection
  refused, name not found, expired certificate, restricted port, Try again with
  the site up, Go back, cancelled download. Not tested: timeout, offline.
- Find bar had no feedback. Now match count (up to 1000+), "Not found" with a
  red field, previous/next, Shift+Enter, F3, and it re-runs when the tab changes.
- A hovered link stayed in the status line after leaving the page; and moving
  the pointer over plain text wiped real messages. Both fixed.
- Zoom gave no sign of the level (Zoom N% now shown). Download end said only
  "Download finished" (now "Saved name in folder").
- Address bar: first click selects all.
- 18 tabs left room for 3 (each 240 px): tabs narrow as their number grows (6 in
  view at 800 px).
- Window and settings were fixed at 1000x680 / 740 wide: window now fits the
  screen (800x600: 800x590); settings fit.
- Start page: host under each bookmark. Context menu: "Open link", "Save link
  as...", "Save image as...", "Copy image address" are Sparrow's own items with
  consistent capitals; other engine items ("Copy Image", "Copy Link with
  Highlight", text-field items) keep the engine's wording.
- Left as is: no download list or "open folder" button, no per-site zoom, no
  history list, error page title is generic ("Can't open page").

## Light view carried over to the next site (reported by the user)

From a light-view page (YouTube description link), the page of another site came
up in light view while the button showed it off. Cause: when a load starts the
engine still reports the previous page's address; Sparrow applied that site's
settings at that moment, undoing the correct ones set when the link was clicked.
Fix: site settings are applied at "committed"/"redirected" (new address known).
Tested with two local hostnames (light on one): link out (page runs normally,
button off), Back (light again, button on), link into the light site (light,
button on).

## Slow-connection mode, performance window, image names, downloads window

(test harness moved to a new work folder after the scratchpad was withdrawn)
- Image modes renamed: "Load all images", "Hold back big images (click to
  load)", "Hold back all images (click to load)", with a sentence under the
  choice that changes with it.
- Slow-connection mode: tested on a local page: default (image fetched), mode on
  (image held back, Save-Data header sent), on but off for the site, off but on
  for the site. A cacheable script was fetched again on the second visit with the
  mode off and not with it on: the normal (memory-tuned) setup keeps no HTTP
  cache.
- Performance window: per-tab memory from each page process (it reports its own
  PSS; the sandbox hides process numbers, so processes are told apart by a random
  tag). Four tabs: 36+35+35+34 MB = the 4 page processes (140 MB). The engine
  never emits resource "received-data" since 2.40, so downloaded bytes are
  counted from the response length at "finished", else the size of the data.
- Regression found by f1 (click-to-load frames) after the light-view fix: site
  settings applied only at "committed" came too late for scripts and filters.
  Now applied at load start for the address being navigated to (noted when the
  click is decided), and again at commit. f1 and the light-view test pass.
- Downloads window: slow 2 MB file (progress, speed, time left), unknown size
  (pulsing), cancel (partial file removed), try again, several at once, remove,
  clear finished, close-when-done, toolbar button. Not tested: Open and Open
  folder on a machine with handlers (none here: the message appears).

Later: the download animation now has a Sparrow carrying each page from the globe
to the folder (it perches on the folder when done); the bird (art.h) is also on
the start page, error pages and the downloads and performance windows. The first
full regression after the download window was invalid (my cleanup loop still
named the old binary path, so earlier scripts left Sparrow windows behind, and
some helper files had not been copied): rerun clean, 20 scripts identical to the
earlier run except live YouTube content.

## Cores and threads

- Census (threads by name in the page process, while loading and scrolling
  Wikipedia): tuned Sparrow runs it on one busy thread (+2 helper threads, JIT
  workers when scripts run); the engine's own defaults add a threaded compositor
  (11 threads) and llvmpipe threads.
- Option tests, two cores via taskset, Speedometer 3.1 x1: a first matrix seemed to
  show +14% (compiler tier) and +22% (threaded compositing). Repeated with the runs
  alternated, three each: default 6.83 / 6.91, compiler tier 6.42, compositing 6.64.
  The first gains were run-order artefacts (the default ran first, when the machine
  was slowest). Both options removed; env JSC_useFTLJIT=true remains.
- Threaded compositing also doubled the page process's processor time while
  scrolling (5.9 s against 2.8 s) and spawned no compositor threads in this setup.
- Parallel block-list compile (new, optional, off by default): fresh cache, time
  until all 10 rule files exist and peak memory of Sparrow's processes: two cores
  6.5 / 4.8 s -> 3.6 / 4.0 s (242-254 -> 395 MB); four cores 4.4 / 3.5 s -> 2.0 / 0.5 s
  (242-257 -> 341-587 MB). Only started when MemAvailable allows 900 MB per job.
- Pitfall while testing: leftover page processes from an earlier run (and a
  cleanup loop that matched the old binary path) made some checks read the wrong
  process; the final checks were made on clean processes.
- Performance window now shows programs and threads; computer check has a
  "Processor cores" line.

"Light view" renamed "Simple view" everywhere the user sees it (button tooltip, site window,
settings, messages, light.js page footer, README, report). Settings keys (light, light-youtube)
and the code keep the old name so existing settings files still work.

## Round: certificate info, menu, caches, GPC, HTTPS-only, autoscroll, storage, private tabs, DNS

- Certificate details (https: issued to/by, names, dates, SHA-256) in the site window; http says so.
- Main menu regrouped; "Settings for this site" only in the shield menu; right click on + lists
  recently closed tabs and offers a private tab.
- Cache info: per site (page cache, saved data, cookies, clear button) and in the performance
  window (overall, per tab "Kept on disk"). The page cache is nearly off unless slow-connection mode.
- GPC: Sec-GPC on page and sub-requests, navigator.globalPrivacyControl, global and per-site off:
  tested (header seen by server, JS value, both off switches).
- HTTPS-only: tested with a name that resolves to this computer (localtest.me): upgraded, TLS error
  against an http-only server -> explanatory page -> "open anyway" for the session; mode off, site off,
  local address, typed without scheme.
- Autoscroll: scrolls proportional to distance, stops on click/key, up and down, off by setting,
  middle-click on a link still opens a tab.
- Storage view (Settings, General): by kind, total.
- Private tabs: cookies isolated both ways and gone after the last private tab; nothing in the saved
  session; not in closed tabs; no localStorage value or cookie found on disk; links from a private
  tab are private; violet address bar, lock icon, start page notice.
- Encrypted DNS: standalone helper test with a SOCKS client (resolved over DoH, wrong password
  refused, broken provider = no fallback, nonexistent name, exits when parent exits); in the browser:
  page via DoH, local page untouched, broken provider -> error page, invalid address -> notice.
  Found and fixed: the first helper listened on all interfaces (now 127.0.0.1 only); the two-thread
  relay never delivered end-of-stream (one poll loop now).
- Pitfalls: Makefile did not list new headers as dependencies, so edits to doh.h did not rebuild
  (cost several wrong test results); running other Sparrow tests while the regression runs
  disturbed it (timing-dependent checks).
- Final clean regression (20 scripts) matched the previous clean run except one real find: hosts written
  with a trailing dot ("a.b.localhost.") were not exempt from HTTPS-only and failed. Fixed in
  https_exempt_host (trailing dots ignored); s5 and the HTTPS-only cases rechecked.

## Round: window blocking bug, page cache, automatic list updates

- Bug: the performance window could not be closed while the settings window was open (and
  the other order). Cause: settings and site windows were modal (and ran a nested loop).
  Now plain windows with callbacks; opening one settings window closes the other; Esc closes
  the performance and downloads windows. Tested both orders and the site window.
- Found while testing: the mouse wheel over a drop-down or number box in the settings changed
  it (GTK default) - changed my own Encrypted DNS setting during a test. Now the wheel is passed
  to the page.
- Page cache (off/small/full; default small; slow mode forces full): two-visit benchmark added to
  the built-in benchmark (SPARROW_BENCH_TWICE). Medians of two runs, 2 and 4 cores, three sites:
  BBC second visit 0.51-0.58 s off vs 0.32-0.36 s cached; Guardian 1.1-1.5 s vs 0.3-0.7 s; Wikipedia
  no difference; memory no higher. Default run (no setting) matched "small". Option to empty the
  cache on close tested (folder gone).
- Automatic list updates: idle mode (waits for quiet, does not start while the pointer moves, starts
  after), failure retries (converter replaced by a failing script), set-time mode (on time even
  while busy; missed time waits for a quiet moment; not due when lists are fresh), off, low memory
  guard; the update is silent. Test overrides: SPARROW_IDLE_SECONDS, SPARROW_CHECK_SECONDS,
  SPARROW_UPDATE_AGE, SPARROW_RETRY_SECONDS, SPARROW_FREE_MB, SPARROW_CONVERTER.
- The full regression after turning the page cache on by default caught two real faults that the
  cache made visible:
  1. Start-up race: the four small rule sets (third-party scripts, third-party frames, all scripts,
     fonts/media) are prepared asynchronously; with a warm compiled store the first page could
     load before they were ready, so "block scripts from other sites" let a script through.
     Start-up now waits for them (small_pending).
  2. Preloading: with the cache on the engine requests pictures while it parses, before the page's
     own script (which says "hold back images") has run, so a few small pictures were fetched in
     "hold back all images" mode. The browser now tells the page extension each site's picture mode
     (image-modes message and init data) and the extension uses it when the page cannot answer yet.
     Tested nine runs (3 cache levels x 3): nothing fetched.
  3. Found while chasing 2: the engine re-requests (revalidates) cached files when a page is revisited
     and a blocking rule or the extension's cancel cannot stop that (the request showed If-None-Match
     and Sec-GPC, so it passed our extension, which had said "block"). So the cache is emptied
     whenever a blocking/picture/site setting changes or the lists are updated (purge_cache). The
     regression harness empties the cache before each start, as the browser now does on a change.
  Final regression (20 scripts) then matched the last clean run except logo.svg now requested once
  instead of twice (the cache) and the a.b.localhost. case (HTTPS-only trailing dot fix).

## Round: memory and CPU pass, site defaults, YouTube ads, small web, portal, bangs, Optimize, lists

What was tested (virtual display, real internet where stated; the page-process and network
measurements are in README, "The memory and CPU pass"):

- **Site settings and their defaults.** Every choice in the "This site" window now has a default for
  all sites (Settings, General: mobile version, JavaScript, simple view; the others were already
  under Blocking, Savings and Appearance). Mobile version is on by default. Tested: default user
  agent is the phone one; `mobile=false` gives the desktop one; a site entry beats the default.
- **YouTube ads.** The script was run against stand-in data (player data, feed, JSON.parse, fetch).
  First version left two ad slots in a nested feed list: fixed by pruning the whole tree (only when
  the text mentions ads, for JSON.parse; only /youtubei/ answers, for fetch). A real watch page
  loads and plays with the script on. No real ad was seen, so real removal is untested.
- **Search engines.** Wiby and FrogFind added; FrogFind shows no search box to modern browsers, so
  Sparrow sends an old browser name to that one site (checked: results page renders). Marginalia,
  Teclis, Search My Site and Mwmbl added after each answered with results; Curlie (empty page) and
  Stract (404) left out. Memory of each results page measured.
- **!bangs.** `!w linux kernel` opened Wikipedia's search, `x !name` and `!name` alone worked, an
  unknown bang was searched for as typed, `!bangs` opened the list, a bang of the user's own
  (written in config.ini, with `%s` in the address) worked and `bangs=false` turned it all off.
- **Light web portal.** 59 of the 74 addresses collected from the two lists and my own additions
  answered and were kept; 15 were left out (one was down for maintenance twice, several were gone, one
  redirected to the full site, one needs an account, and so on). The portal page and the link on the
  start page render. 12 small-web directories were added after the second request.
- **Light-version offers.** Checked on the real npr.org: the bar appears; Open it goes to the text
  site; Always open it saves the choice and sends later visits (including an article address, mapped
  to the text article) straight to the text site; Not now is silent for the rest of the session and
  saves nothing; Never ask saves "never". A local test hook (`SPARROW_TEST_LIGHT`) was added to
  check all four buttons quickly; each sent the response it should.
- **Optimize.** First start on a fresh profile and cache, with the real lists: all lists downloaded
  within a minute, rules compiled (ads and cookie-notice rules both), then the offer appeared. In the
  window: the lists step ran the full update, the user's own lists and the security lists; the
  page-load step loaded 19 sites in about four minutes, closed its tabs and reported the cache size;
  the test step started the settings test.
- **Lists.** With a stand-in converter: security lists were refreshed with automatic updates
  switched off; a failing security download was retried and said so on screen; a scheduled update
  fetched the user's own lists again after the main update.

Faults found in this round, all fixed:

1. The light-version bar had its four buttons beside the text, which made the window wider than a
   small screen. They now sit under the text.
2. "Always open it" would have sent the visitor straight back from the light site's own
   "go to full site" link. It now lets a visit through that comes from the light version.
3. Optimize's page-load step opened its tabs but never loaded them (a background tab waits to be
   looked at) and finished at once with an empty cache.
4. The cookie-notice rules were only compiled when that setting was on, so first start and updates
   did not prepare them. They are now always compiled, and loaded only when used (the failure
   message and the reload that goes with loading them are skipped while they are off).
5. The user's own block lists were only refreshed by the button, never by the schedule.
6. The security lists were refreshed once per start; a long session let them go stale and a failed
   download was silent. Checked every hour now, downloaded when older than a day, and reported.
7. Two lists of the user's finishing together could lose one's rebuild (`custom_dirty`).
8. Not in the program, but worth recording: while testing I overwrote one of my own regression
   scripts (`f1.sh`; recovered from the session log), ran tests alongside the regression (which
   garbled it, as before) and used a screenshot helper that mis-read 4-byte pixels. The final
   regression was run alone.

Final regression (20 scripts, run alone, after the last code change): identical to the last clean
run except for a live news headline that changes daily. No CRITICAL lines.
Not tested, as before: Mute, menus in popups, real old hardware (antiX, Debian 12, 32-bit), Open
and Open folder with real handlers; and a real YouTube ad being removed.

## Round: ahead-of-time speed-ups

1. **Address lookup at start-up.** The log showed the right hosts (search engine, bookmarks; the
   first version missed the search engine, because its `%s` made the address unparseable) and
   nothing with the setting off.
2. **Idle cache refresh.** With short test timers: a full run opened 19 sites, closed its tabs,
   removed the cookies and said so (36 MB downloaded); a key press at 40 s stopped it after 6
   sites; with the setting off nothing ran. Fault found: a stopped run was counted as done for a
   week; it now counts only when finished and otherwise retries in six hours.
3. **Login pre-read.** `--preload` and `--preload-evict` run and exit cleanly; ticking the setting
   writes the autostart file and unticking removes it. The benefit could not be measured here.
4. **Spare page process.** First version never started a process (a view does not start one until
   it has work); a trivial script starts it. Then: the spare is 50 MB, a tab opened from a link
   shows its page 0.14 s sooner, the back history holds no blank page, a new spare appears after
   each use, typing in a new tab still works. Finding: typing hides process start-up, so a spare
   gains nothing for tabs opened by hand.
5. **Hover prefetch.** First version (an ordinary fetch) sent the request but the engine kept
   nothing: the click was as slow and the server saw two requests. The engine's own `LinkPrefetch`
   feature (identifier checked: my first guess at the name did nothing) reuses the answer: 1.54 s
   to 0.11 s on a slow cacheable page. No gain on Hacker News or GitHub on a fast connection.
Final regression: identical to the previous clean run (20 scripts, run alone, no CRITICAL lines).

## Site window: embeds and dark mode

Checked on a page with a frame from another site, reading a background pixel and the server log:
defaults; site dark with global off (dark); global dark (dark); global dark, site off (light);
embeds off for the site (frame not requested); global click-to-load, and a site overriding it
(frame requested). The simple view follows the site's choice in all four combinations. Clicking
both boxes in the window saved the two settings, reloaded the page dark and replaced the frame
with a load button. The old "Invert colours for dark mode" box could only be used with dark mode
on; its saved key is kept, so earlier choices still apply.

## Round: on-screen image mode, site window layout, bookmarks and favorites, user data

- Image mode "only when on screen": on a long page only the top pictures were fetched at load,
  the middle ones after scrolling there, the bottom ones at the end (server log), background
  pictures included.
- Site window: screenshots with both sections folded and open.
- Bookmarks: an old two-column file came up as favorites; Ctrl+D editor (name, folder,
  favorite) saved; manager: favorite toggle, move, edit, delete after confirming, search,
  folder filter, Escape, export and re-import (existing entry kept); start-page link.
- Data: export through the dialogs held every kind in its own subfolder (zip mode 600), with a
  live cookie and open tab; importing it into another profile restored bookmarks, settings, site
  settings, tab and cookie after the restart and kept the old files. The helper was also tested
  alone: folder export, partial export and import, a hostile zip with paths pointing outside
  (ignored), a file that is not an export.
- Other browsers: made-up Chrome and Firefox profiles (Firefox database in WAL mode); bookmarks,
  folders and bar-to-favorites arrived, `javascript:` and tag entries skipped, expired and
  container cookies skipped. Fault found and fixed: a cookie that was not "secure" was sent as
  SameSite=None and silently dropped.
- Not tested: real installations of those browsers (only made-up profiles in their formats),
  Falkon, Opera, Brave, Edge, Vivaldi and Pale Moon profiles.
Final regression for this round (run alone): identical to the previous clean run.

## GPU drawing and extra threads

- Found while preparing it: the table of engine variables Sparrow sets held only seven; with
  the two GL variables added earlier, the system-allocator saver's variables could be silently
  dropped. The table is larger now and says so if it ever fills.
- Defaults unchanged: same engine environment as before; no driver loaded, no /dev/dri open.
- GPU on: compositor and painting threads appear, Mesa loaded, Wikipedia renders and scrolls;
  software driver here (no /dev/dri opened, and the line in "How Sparrow is running" says so).
- Painting thread variable honoured (1, 3, 4 workers); the GPU painting variable had no visible
  effect with a software driver.
- Fallbacks: a left-over trial marker switched the option off; a normal start cleared its marker
  after 30 s; a clean quit cleared it; killing Sparrow in the first half minute switched it off
  at the next start; a second window did not mistake the running one for a crash; two killed
  page processes switched it off; `--no-gpu` ran without it.
- Benchmark: the measured browser reports frame rate and scroll processor time; made-up results
  gave the new column, verdicts and a "Turn on" that set both options.
- A test-environment trap, not a Sparrow fault: on a virtual display with the GLX extension,
  any second window of a GTK program is black (shown with a ten-line GTK program), unless the
  toolkit's GL is off.
- Not tested: real graphics hardware, any crash in a real driver, Debian 12's older engine.
Final regression with both options off (run alone): identical to the previous clean run. After it only a settings description string and the README changed.

## Benchmark: every performance setting

Four groups; each page run records memory, load, processor time and scrolling, and the waiting
settings also a second visit, a followed link, a new tab; start-up and list preparation are
timed from outside. Verified by running the whole test from the window (75 test browsers, all
recorded), then the Waiting group again and the Memory group; Optimize ticks only graphics and
memory (30 test browsers, about 11 minutes here).

Faults found by those runs, all fixed:

1. The followed-link time was never recorded: a scripted click was ignored on one site, and the
   chosen address did not survive between two script calls.
2. In every measured browser the cookie-notice rules were compiled again (about 5 s of "load
   time") and then not loaded at all: the compiler wrote to the browser's own folder while the
   browser read the shared one. Older than this change.
3. The defaults always ran first on each site and paid for the cold caches, which made "More
   threads" look 16% faster to load on all three sites. Warm-up, defaults at both ends, and
   two-site agreement now.
4. The system-allocator and no-compiler savers could be dropped silently (see the GPU section).

In this virtual machine the verdicts seen were: a spare page process opens a new tab sooner
(0.17 s to 0.03 s, +45 MB); preparing lists on several cores is much quicker (9.5 s to 3.7 s);
prefetch, full cache and reading files ahead showed no clear benefit. The graphics card result
is meaningless here (software drawing).
Final regression after the benchmark change (run alone): identical to the previous clean run.

## Graphics option with VirtualBox 3D acceleration

- The driver reports `SVGA3D` (hardware); before, `llvmpipe`.
- **Fault:** with the card on, pages were blank (window captures: toolbar drawn, page area white;
  default mode drew). Turning off shared graphics buffers lost hardware drawing; copying frames
  through memory (`WEBKIT_DMABUF_RENDERER_FORCE_SHM=1`) kept it and drew. Now automatic on
  `vmwgfx`, with a setting; unticking it brought the blank page back.
- **Fault:** a measured (benchmark) browser left the graphics trial marker behind; a later run
  with the same profile switched the card off silently. Measured browsers now take no part.
- **My own wrong conclusion, corrected:** because of that fault I first reported the slow first
  page as a one-time cost. It happens at every start.
- The bookmarks window's contents drew correctly with the card on. Whole-screen captures were
  unreliable under XFCE's compositor (same with the card off): check windows by eye.
- The regression scripts were in /tmp and were lost in a reboot: **no full regression was run**
  after these changes. Checked instead: default mode draws and sets no new engine variable.
- Later the same day the suite was partly recovered into `tests/` and run once: it finished, but
  with many differences from the old output that are **not yet examined** (see tests/README.md).
  It is neither a pass nor a confirmed regression.

## Missing dependency check (Debian and Fedora)
- `tests/deps/run.sh`: pretend systems and a pretend pkexec. Checked: the question, the exact
  install commands, success then Restart, dismissed dialog, no dialog agent (terminal),
  Don't ask again, image-based Fedora, nothing missing, and the launcher's library check.
- Package names checked on Fedora 43 and Debian bookworm/trixie package indexes.
- **Not checked:** a real installation with a real password prompt; any real Fedora system.
- Regression rerun after the dependency check (2026-12-02): same output as the run before it,
  apart from the title of a live YouTube video. This shows the change altered nothing the suite
  looks at; it does not clear the differences from the older reference, still unexamined.
  `/tmp` filled up in between because test runs left gigabytes there; they now work in
  `~/.cache/sparrow-test-runs` and clean up.
- The differences from the older reference were then examined: all behavioural ones came from the
  recovered tests (shared cache, two input files, five lost script edits), not from Sparrow.
  After the fixes `t1 t4 s8 post gate` match; the others matched in a full run apart from the
  expected differences listed in tests/README.md. No Sparrow code was changed. The five were
  rerun on their own, not as part of one more full run.

## Uneven icons on KDE Plasma
- Cause: icons were asked for by a size name, which GTK treats as a hint; Breeze has some only
  large (`utilities-system-monitor` only at 48). All small icons are now forced to 16 px, and the
  performance entry uses `speedometer-symbolic` where the theme has it.
- Checked with the Breeze icon files on a virtual screen under the Adwaita widget style, and with
  Adwaita icons: toolbar, main menu, shield menu, site settings. **Not checked** on a real
  Plasma desktop, with display scaling, or with Breeze's own widget style.

## Compiled program in the testers' zip
- `release/make-zip.py` compiles against Debian 12's libraries (`release/build-prebuilt.sh`) and
  puts the program in the zip; `install.sh` uses it on x86_64 and compiles otherwise.
  `tests/package.sh` checks both paths with a pretend `sudo`, and starts the program on a tree made
  of Debian 12's own libraries. `ON=debian12 tests/run-regression.sh` runs the suite there.
- This found two faults that made Sparrow unusable on Debian 12, in all earlier test zips and in
  builds made there:
  - **No page loaded at all**: hiding the EGL driver list (a memory saving) crashes every page
    process of WebKitGTK 2.50. Now done only from 2.54 on.
  - **Simple view (and light YouTube) stayed blank and Sparrow eventually died**: Debian 12's GLib (2.74)
    ignores a signal block matched by signal alone, so updating the toolbar button "clicked" it,
    for ever. Now blocked by function.
- **Not checked:** a real Debian 12, antiX or Fedora installation.

## Clicking held-back images
- `tests/regression/i2.sh`: a page with a mousedown trap, see-through layer, `pointer-events:none`,
  visible menu, text over a picture, missing picture, hand moving while pressing, double click,
  slideshow, and the three right-click cases; `i1` for the plain behaviour.
- A script-made click has `isTrusted` false; sites that check it ignore *Click without loading*.
- **Not checked:** touch screens, pictures inside embedded frames (no menu entry there), a spread of
  real web sites.
- Full suite with `i2` run on Debian 13 and on Debian 12 libraries (2026-12-03): both give only the
  expected differences listed in tests/README.md. The warning-page test had clicked below the
  buttons on Debian 12 (different fonts); its click height was changed.
- Settings tabs, image mode change, site settings (a switch flipped), bookmarks, performance and
  downloads windows opened on Debian 12 libraries: alive and idle after each. The performance menu
  entry had no icon there; it now falls back to the information icon.

## Settings reorganized, with search (2026-12-03)
- Seven tabs became a side bar of eleven pages, grouped by what a person looks for: General,
  Appearance, Page content, Ads and blocking, Privacy and security, Speed and memory, Connection
  and cache, Video, Your data, This computer, Troubleshooting. No setting, key or default
  changed; the memory savers that are really "what pages load" (scripts from other sites,
  embedded boxes, fonts and video) moved to Page content and keep their measured figures.
- Search: every option, section and button is noted with its name, description and section
  while the window is built; words must begin a word (so "ad" does not match "load"), whole
  words and words in the name rank first, a few synonyms are known, an option and a section of
  the same name show once. Choosing a result opens the page, waits until it is laid out,
  scrolls to the option, focuses and marks it. Escape empties the search, then closes.
- Pages are built once and never rebuilt (background installs and list updates write into
  them). The index is dropped when the window is destroyed in any way; both settings windows
  now clear their pointer on any destroy (a test that destroyed the site window from outside
  showed a stale pointer).
- Tested: `tests/regression/settings.sh` on an 800x600 screen (every page scrolled through,
  light and dark; searches picture, dark, cookie, gpu, cache, password (no result), memory,
  "clear history", ad; Enter, Down+Enter, Escape twice), on Debian 13 and on Debian 12's
  libraries; `windows.sh` (every page, a setting changed, a search) on both; `icons.sh` with
  Breeze: all eleven side-bar icons present and 16 px.
- Texts that named the old tabs (status messages, the light portal, README, TESTERS.txt) now
  name the new pages.
- **Not checked:** a real KDE Plasma or other desktop with a window manager (the tests have none,
  so window focus and placement there are untested), screen readers.
- After two last fixes (search notes only the pages, never other windows opened meanwhile; the
  search box empties after every jump) `settings.sh` was rerun on Debian 13 only.
- Full regression suite on Debian 13 after the change: only the expected differences listed in
  tests/README.md. `windows.sh` and `settings.sh` were also run on Debian 12's libraries
  (alive and idle throughout, no CRITICAL lines). The testers' zip was **not** rebuilt.


## Speed and memory, second pass (2026-12-03)
- New tools: `tests/perf.sh` (start-up time, processor time and memory of every process,
  medians of five starts, local and real pages) and `tests/memlimit.sh` (real sites under a
  hard memory limit, no swap, in a systemd scope). Both are in tests/README.md.
- **Kept: no transparent huge pages** for the window and network processes (`prctl`, inherited
  by everything Sparrow starts); page processes take them back on computers with more than
  2 GB, where the data-building test page's script otherwise ran 55% longer. Measured on this
  8 GB machine (kernel setting `always`): 32-45 MB less in all on every page (blank 135 vs 171,
  Wikipedia 245 vs 278, BBC News 317 vs 356), the same or less processor time, scripts as fast.
  With 512 MB and no swap all sites loaded either way, 45 MB apart while there was room; at
  384 MB the same site (Mastodon) ran out of memory either way. `SPARROW_KEEP_HUGE_PAGES=1`
  or `--no-tuning` turns it off. Below 2 GB page processes keep them off too: on a small
  computer memory matters more; the slower script case was **not** measured on such a machine.
- **Rejected:** starting the first page's process while the window is built (the window came
  25-80 ms later); a full garbage collection once a page is quiet (0-10 MB, through a private
  engine function); nothing worth taking in building the window or loading the block lists.
- **System memory allocator option, measured again** with huge pages handled as above: 5-16 MB
  less on blank, news-like and Wikipedia pages, 12 MB more on BBC News, 163 MB more and a
  0.5 s slower load on the data-building page, 10-40% more processor time everywhere. Left as
  an option, off; its description in Settings and the README now say so.
- One Wikipedia start out of thirty had no title and no page process after 20 s; it did not
  happen again in 29 further starts. Cause unknown.
- Results recorded earlier in this file were measured with huge pages on; the README's "What
  was measured" table was measured again for this pass.

## postmarketOS and the phone layout (2026-12-03)
- **Alpine family** everywhere Debian and Fedora are handled: the dependency question
  (`apk add`, Alpine package names, `doas` when there is no `sudo`, GNOME Console and foot as
  terminals), the launcher, `install.sh` (always compiles on musl), zram and earlyoom advice
  with OpenRC commands, and `apk` found in `/sbin`. `tests/deps/run.sh` has pretend
  postmarketOS cases (password accepted; no password agent, so a terminal with `doas`) and
  the launcher with missing libraries: all ran the expected commands.
- **Builds:** Alpine 3.25 (postmarketOS v26.12, WebKitGTK 2.54.2, GCC 15.2) and Alpine 3.24
  (v26.06, WebKitGTK 2.48.7) without warnings; cross-compiled and linked for aarch64 with
  clang against Alpine's ARM libraries (a link check only: no ARM program was run). Clang's
  one warning (two joined strings in a list) was answered with parentheses.
- **Package:** `release/postmarketos/APKBUILD` built with `abuild` in the Alpine root (busybox
  `install -t` works); the package installed and its `sparrow` launcher started the program.
  Its signature could not be checked there (a throwaway key), and `hicolor-icon-theme` was
  added to its dependencies after a missing-theme warning.
- **Phone layout** below 600 pixels (back above 640): bottom bar, tab list, long press (on
  Back and Forward also in the wide layout, where a held mouse button does it),
  shorter menu, one-column settings, and `fit_to_screen` for the other windows (labels wrap,
  rows of buttons flow, too-wide grids become one column, too-tall windows scroll). Found and
  fixed while testing: hidden widgets measure 0 (the fitting ran before the contents were
  shown); a window is sized for its narrowest width, so its height has to be measured there;
  a menu opened by a held press closed again on release (it now opens on release); GTK
  re-selects the settings list's row when the list comes back, which opened the page again
  (only a tap opens a page now); keys go to the main window without a window manager (the
  test focuses windows itself).
- Tested: `tests/regression/phone.sh` at 360x720 and at 720x1440 with `GDK_SCALE=2` on
  Debian 13, and at 360x720 on Alpine 3.25: every window fits, the tab list, history by long
  press, menu, shield, settings list/page/search/Escape, bookmarks, performance, downloads,
  and the switch to the wide layout and back. `windows.sh` (1100x750) and `settings.sh`
  (800x600) unchanged, and the full suite on Debian 13 gives only the expected differences.
- **Wayland:** under headless phoc 0.59 (720x1440, scale 2) Sparrow opened in the phone layout
  (picture taken with grim). mpv's shared-memory output (`wlshm`) failed before the first
  frame under both phoc and cage, so on Wayland the light video output no longer changes
  mpv's output; mpv's default output played a test video under phoc.
- **Full suite on Alpine 3.25** (`ON=alpine`, the program built on musl): the same output as on
  Debian 13 apart from one live YouTube title, no CRITICAL lines. `phone.sh` also passed on
  Alpine 3.24.
- **The zip's `install.sh` in the Alpine root** (as root, network on): it found the Alpine
  family, ran `apk update` and `apk add`, compiled on musl (not the zip's glibc program) and
  installed under `/usr/local`. `gtk-update-icon-cache` is a separate package on Alpine (its
  absence is ignored by make); it is now among the extras. In the test root `apk` had to be
  wrapped to ignore its exit status, which counts a file owner it could not keep in a user
  namespace as an error; a real system has no such error.
- **Debian 12 libraries** (`ON=debian12`, the zip's program): the full suite gives the same
  output as Debian 13 apart from one live YouTube title, no CRITICAL lines; `phone.sh` at
  360x720 passed (on the build before the last small change, which counts the tabs from the
  notebook for both the button and the list). A first Debian 12 run was spoiled from `i1` on
  because a cleanup deleted its work folder mid-run (my mistake, not Sparrow's); it was run
  again in full.
- **Reproducible:** the Alpine 3.24 root was deleted and made again by `tests/alpine-env.sh`
  alone, then built and passed `phone.sh`; `tests/wayland.sh` repeats the phoc check (Sparrow
  in the phone layout, a tab count of 1, mpv's default output playing, wlshm not).
- Alpine test roots need what package triggers normally do (busybox links, the file type
  database GTK's image loading uses through glycin, icon caches); `tests/alpine-env.sh` does
  it. A real system runs its triggers.
- **Not tested:** a real phone, a touch screen (long press was a held mouse button; WebKit's
  own long press on a page was not tried), the on-screen keyboard, running on ARM, Plasma
  Mobile and Sxmo, the advice texts for zram and earlyoom on Alpine (only their code was
  read).
- The testers' zip (`release/sparrow-test-2026-12-03.zip`) was rebuilt after the last change,
  with `postmarketos/APKBUILD` in it, and `tests/package.sh` passed (install.sh both ways, the
  program on Debian 12's libraries). This covers the speed and memory pass above too.

## About page (2026-12-03)
- `sparrow:about`: version ("test version of 2026-12-03" then, 0.1.0 since; `SPARROW_VERSION` can be set when
  building), what Sparrow runs on (WebKitGTK, GTK, libsoup and GLib versions read at run time,
  the system's name, processor type and kernel, memory, X11 or Wayland and the layout, drawing,
  sandbox), the settings, data and cache folders, credits (from the README's list) and the
  license (not chosen then; GPL-3.0-or-later since). Linked at the bottom of the start page and from Settings,
  Troubleshooting, "About Sparrow" (found by searching "about"; "version" finds a section about
  site versions first). No menu entry, to keep the menu short. TESTERS.txt asks for its lines.
- Tested with `tests/regression/about.sh`: typed on the start page and on a web page, opened
  from Settings by search, and refused to a web page's link while an ordinary link at the
  same place is followed (Sparrow's pages were already refused to web pages; this page shows
  folder names, so it was checked). Pictures at 1100x750 and at 360x720 in dark mode.
- Full suite on Debian 13 afterwards: expected differences only; about.sh on Debian 12's and Alpine 3.25's libraries: the same results. Zip rebuilt, package.sh passed.

## Getting ready for GitHub (2026-12-28)
- Personal details: searched every file, the built programs and the zips for the author's
  e-mail, name, computer name, home folder, network addresses and passwords. Only three GPU test
  scripts had the home folder written in; they now get the project folder from
  `tests/gpu/run.sh` (checked for syntax only: they need the real screen).
- `.gitignore`: built files, the block lists (made by `make`), the prebuilt program and the
  zips stay out of git. A copy with only the files git would keep builds, block lists included.
- `tests/build-env.sh` repairs library links after a system update of WebKitGTK (links go to
  the major version, `libfoo.so.0`).
- License GPL-3.0-or-later (`LICENSE`, the About page, README, APKBUILD, the zip). Name
  "Sparrow Browser" in the menu entry, README and About page; window titles still end in
  "Sparrow". Version 0.1.0. Application ID `io.github.ChloeZoey.SparrowBrowser` (desktop file
  and icons renamed; `make install` removes the old `org.sparrow.Browser` files, and
  `make uninstall` removes both). Home page https://github.com/ChloeZoey/sparrow-browser.

## Security review and 0.1.1 (2026-12-28)
- A focused review of the code web pages can reach: built-in pages, navigation, downloads,
  programs started, updaters, import, the page extension. Not an independent audit.
- Fixed, each first shown to work against 0.1.0 with a hostile page (https test sites with a
  throwaway certificate authority):
  - `sparrow-error:` links were obeyed from any page or frame: an advert framed in an https site
    could press "open the unencrypted version" for that site. The links now carry a random key
    that is good for one error page's address only.
  - An address with an odd escape (`%zz`, `%FF`, a lone `%`) has no host for GLib's parser, so
    the dangerous-site check and HTTPS-only let it pass. `clean_host()` now gives GLib only the
    host part, in the browser and the page extension.
  - More file types count as able to run programs (.rpm, .apk, .flatpakref, .jnlp and others).
- The full suite matched the reference apart from the differences tests/README.md lists.
- Tests: `s6.sh` (needs `s5` run before it) has the odd addresses, the new `s9.sh` a frame that tries the error page's links.
- The README was split into `docs/`, and shows the icon; the zip includes `docs/`.

## Security, bug and performance round for 0.1.2 (2026-12-28)
Six areas were gone through separately, each in a copy of its own: web-reachable code, helpers and
stored data, memory safety (sanitizers, random driving, fuzzing), the interface, pages and
downloads, performance. Findings were reproduced before they were fixed. Not an independent audit.
- **Security.** A page that opened a listed site in a new window could read the warning page and
  press "Open it anyway" (now `sparrow-warn:page` has an origin of its own; `s10.sh`). "JavaScript
  off" for a site was ignored when a script or refresh led there. HTTPS-only ended when a site left
  on http redirected elsewhere. "Search for the selection" in a private tab opened a normal one.
  `name:password@192.168.1.1` was sent to the search engine. Lists follow https redirects only.
- **Data.** One damaged line in a settings file no longer costs the rest (`*.damaged` keeps the
  original); an unreadable bookmarks file is not replaced; block lists are replaced only when the
  new ones are complete, and a web page is not taken for a list; import and export use little memory
  and leave no half files.
- **Stability.** Popups that close themselves cannot end the browser; no more dangling pointers at
  quit or when the network process dies during a download; a killed DNS helper is started again.
- **Pages.** GET forms are not cleaned; a page cut off halfway stays; lazy, web-component and
  late background pictures in the click-to-load and on-screen modes; downloads that end early fail.
- **Interface.** Address bar and tab switching, the site settings window keeps to its tab, quitting
  through the last tab or Restart asks when a download is running, phone-width fixes, completion.
- **Quitting asks** (the user's decision): Ctrl+Q, closing the window and Restart ask pages typed into
  whether they object, as Ctrl+W does for one tab, and show one question for all of them (`s8.sh`).
- **Performance.** See docs/measurements.md, "Later in December 2026". The rewritten address
  cleaner gave the same answers as the old one on 40,000 more generated addresses.
- The full suite matched the reference on Debian 13 and on Debian 12's libraries, apart from the
  differences tests/README.md lists; `windows.sh`, `settings.sh` (800x600), `about.sh` and
  `phone.sh` (360x720) passed on Debian 13. Built without warnings on Alpine 3.25; not run there.
- Known and left: pictures preloaded by script (`new Image()`) stay empty in the click-to-load
  modes; "Try again" after a failed POST loses the form; popups follow their opener's site settings;
  two Sparrows without a session bus share one profile; bookmark import stops at 5,000; a frame from another port or subdomain of the
  same site is fetched although it shows a button.

## Raspberry Pi, and a second review round for 0.1.3 (2026-12-29)
Raspberry Pi OS 13 (64-bit and 32-bit) in QEMU, see docs/raspberry-pi.md and tests/raspberry-pi/.
Then three areas gone through separately again: the browser core, the helpers and installer, the
windows. Findings were reproduced before they were fixed. Not an independent audit.
- **ARM.** 0.1.2 did not install on 32-bit Raspberry Pi OS (GTK's package has another name there).
  The zip now has a ready-made 64-bit ARM program. The system check warns about an old web engine.
- **Browsing stopped for good.** A damaged cookie file (power cut) crashed the engine's network
  process at every start (`s15.sh`).
- **Block lists.** Closing Sparrow while they were prepared lost all of it, and a compiled part cut
  short was never made again (`s14.sh`). Incomplete downloads were taken into use; one rule could
  keep the compiler busy for minutes.
- **Security and privacy.** Popups had the engine's settings instead of Sparrow's (WebGL, camera and
  audio interfaces, user agent). At start-up the names of the search engine, start page and
  bookmarks went to the system's DNS although encrypted DNS was on; a DNS helper that died twice
  left its port to any local program. "Try again" on a private download used the normal cookies.
  Titles and download names could turn their text around or add lines to Sparrow's own questions.
  The program is built with stack and library-call checks on every system.
- **Data.** Exports lacked local storage and databases; an import cut short was not finished, and a
  second one replaced the only copy of the original settings (`s15.sh`).
- **Lost work.** Typed text in popups, or after "Stay open"; the answer to a sent form; the rest of a
  page being printed when its tab was closed or unloaded (`s16.sh`); "Test this computer" dropped
  typed text in every tab. Quitting during a print now asks.
- **Being ended by the system** (logging out, shutting down) is a normal exit: "clear the cache on
  closing" is carried out, and the graphics card setting is not mistaken for a crash.
- **Installer.** On a Debian without sudo no package could be installed (root's PATH was missing).
- **Interface.** "Update block lists now" stayed grey when Settings was opened while the lists were
  being prepared. The first-launch screens work by keyboard and fit a phone; Optimize leaves no trace
  in "Reopen closed tab" and says when nothing could be loaded; most options keep the page cache.
  A video player that cannot be started is no longer blamed on yt-dlp.
- The full suite matched the reference on Debian 13 and on Debian 12's libraries, apart from the
  differences tests/README.md lists; `windows.sh`, `about.sh`, `settings.sh` (800x600) and `phone.sh`
  (360x720) passed on Debian 13; `t2 t4 s10 s12`-`s16` on Alpine 3.25. The final
  zip installed on a fresh emulated Raspberry Pi OS (64-bit, 1 GB) and opened sparrow:about and a
  long Wikipedia article. Not run on real boards or phones.
- Known and left: pictures preloaded by script in the click-to-load modes; "Try again" after a failed
  POST loses the form; popups follow their opener's site settings; a frame from another port or
  subdomain is fetched although it shows a button; a hard kill within 30 seconds of starting with the
  graphics card on still counts as a crash; a file: bookmark is not taken back by an import.

## Polish for 0.1.4 (2026-12-29)
Every window looked at on a virtual screen with a simple window manager (Openbox), in light and dark,
with normal and large text (17 point), at 800x600 and 1000x700, and on a phone's screen.
- **Windows** open in the middle of the browser's instead of anywhere, partly off the screen, and
  with large text they fit: contents wrap, and a window taller than the screen scrolls, so its
  buttons can be reached (`s17.sh`; 0.1.3 fails it). The page names in Settings keep their room.
- **Focus.** After a question asked from Settings, Settings is in front again, not the main window.
  Escape closes Optimize and the speed test too, unless they are running.
- **"How Sparrow is running"** is laid out anew (the user's wish): four large figures, the tabs, then
  cards with an icon for every figure instead of paragraphs; its text can be copied with a button
  (`s18.sh`). Looked at in light, dark, large text, 800x600, a phone's width and with KDE's icons.
  Open it takes about 1 MB, as before, and gives it back when closed.
- **Export and import** no longer freeze the windows; a note says that it is working.
- **Search shortcuts.** One of the user's own that cannot work is named in Settings instead of ignored.
- **Bookmarks.** A local file's bookmark comes back from an exported list.
- **Simple view** keeps pages written from right to left that way when only the body says so.
- **Unknown systems** get no `apt` command. "Try again" is not offered for a download made by the page
  itself, which cannot be asked for again. The find bar and status line have space at their left;
  one wording for printing; two more Settings buttons are found by the search.
- **Being ended** (logging out) while an export or import runs ends Sparrow without a leftover question.
- The full suite matched the reference on Debian 13 and on Debian 12's libraries, apart from the
  differences tests/README.md lists; `windows.sh` and `about.sh` passed on both, `settings.sh`
  (800x600) and `phone.sh` (360x720) on Debian 13, `t4 t2 s10 s15 s17 s18` on Alpine 3.25. The last three
  small fixes and the new status window came after the full Debian 12 run; `t4 s13 s15 s17 s18` and
  `windows.sh` were run there again. Not run on real
  boards or phones.
- Known and left: as for 0.1.3, without the file: bookmark. A broken rule in the user's own block list
  is looked at twice.

## Torture tests for 0.1.5 (2026-12-29)
Four programs of tests, kept in `tests/torture/` (see tests/README.md): hostile pages and servers, damaged
files and full disks and killed processes, random input, random clicking; most of it also with the
compiler's memory checks. About 15 million random inputs, 190 hostile pages, 450 damaged files, 270 kills and
10,000 random clicks and keys. No memory error in Sparrow's reading of outside text. Found and fixed:
- **Not starting any more.** A site's icon of 12 KB unpacked to 400-1000 MB in the browser's own process,
  on the visit and at every start again. The browser's process does not read sites' icons any more: the page's own process, in
  the sandbox, fetches the icon, refuses it above 1024x1024 or 512 KB, and hands over 32x32 pixels (`site-icon.h`, `icon.js`,
  `s22.sh`). An icon of 16000x16000: under 60 MB more in the browser instead of about 1000. No logins or cookies are sent with it, or
  an icon behind a password would open the password window. After a start that was cut short no tab is loaded (`s19.sh`).
- **Printing.** GTK's print window ended Sparrow when something on its second page was changed while no printer was chosen
  (`monkey-print.sh`); those pages are grey then. Several pages per side end the page's process whenever there is more than one
  sheet, also in a program of 40 lines without Sparrow (WebKitGTK 2.54.3): no longer offered, unless the printer does it.
  The first version of this repair ended Sparrow at every Ctrl+P on Alpine (a list of windows of which some were gone); only
  `s20.sh` with `ON=alpine` showed it, not the memory checks on Debian. Printing is to be tested on all three systems.
- **No way out.** Pages that asked to download or print again and again; one click that started 50 mail
  programs or opened 40 tabs; a message of 10,000 lines; a link of several megabytes under the pointer
  (`s20.sh`). The download question named the site on show instead of the one the file came from.
- **Lost or damaged data.** Bookmarks after a damaged spot were gone with the next change; a session
  file that could not be read was replaced; fetched block lists that were damaged left the blocker off;
  a reset or import cut short by a full disk. Damaged files are kept as `.damaged`, and Sparrow says so.
- **Being ended.** With a question or the print window open, logging out took 8 seconds and skipped the
  clean-up. Editing a bookmark at that moment used freed memory.
- **Standing still.** On 256-384 MB one heavy page kept the whole computer from answering for four to six
  minutes. Sparrow now pauses it and asks (`pause.h`, `s21.sh`, `tests/torture/monkey-pause.sh`). The first
  version left the paused process behind when Sparrow was killed; a small shell now watches over it.
- **Memory.** Page parts without a stated size were copied into the browser only to be counted: a style
  sheet of 200 MB took 800 MB there. They are no longer counted ("or more"). When memory runs out the
  system now ends a page and not the browser.
- **Typing.** An address being typed was replaced when the page changed its own address; a held Ctrl+T opened
  tab after tab; on the phone layout Tab from the address bar led to a hidden button and no key worked.
- **A script as a bookmark** (`javascript:`), ticked as favorite, ran in Sparrow's own start page when clicked. It could
  not read files; now it is not a link there any more.
- **Passwords in an address** with an odd form went to the search engine.
- **Dark mode** showed black on dark until the whole of a slow page had arrived.
- **Starts.** No usable home folder: a crash without a word, now a message. A second start waited for ever for a
  Sparrow that hangs.
- Tried and dropped: a new page process for every site (`process-swap-on-cross-site-navigation`): 40-80 MB
  more after twelve changes of site, no faster.
- Known and left, in the engine or GTK: a tooltip of 5 MB or a list with 20,000 entries blocks the window; about 22 KB stay
  behind for each closed tab; 1,500 open tabs take 19 s to start and more than 8 s to close. Once or twice in several hundred ends
  a process printed "corrupted double-linked list" while closing; it could not be brought about again.

## New versions (0.1.6, 2026-12-29)
- **Reminder:** once a week one question to GitHub's list of releases (5 KB). "releases/latest" cannot be used: it leaves out
  pre-releases, and all have been that so far. A release counts once its zip is there. The bar waits for ten seconds without input, as it moves the page.
- **Update now** (`newer.h`, `tools/update-sparrow.py`): fetched as the user, checked against GitHub's SHA-256, then `pkexec` runs the
  copy in `/usr/local/share/sparrow` that only root can change. It reads the zip once, checks it again and unpacks it from
  memory into a folder of root's, so a file exchanged in between is refused; so are older versions, links and names outside the folder.
- Tested (`tests/update/`): eight kinds of answers, twelve kinds of downloads, nine installations; the way from the reminder to
  the restarted new version, a dismissed password, no password dialog, no terminal, a wrong clock; with the memory checks too. The bar
  on Debian 12 and Alpine. Not tested: a real password dialog, a real update from GitHub (there is no later version yet), compiling on Alpine through it.
- **Looked into and left out: updating without asking.** Sparrow belongs to root in `/usr/local`, so that needs a service that runs as
  root all the time, and anybody who got into the GitHub account would then be root on every computer without a click. It would
  need signed releases first. The better way for that is a package source (apt, apk) of Sparrow's own: signed, and updated together with the system.
- `s21` once said that the page after a paused one "stands still". Not seen again in four whole runs and 20 tries of that step; cause unknown.
