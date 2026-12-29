# Sparrow: QA and security report (2026-12-01)

## In short

QA found real problems, including serious security ones. Those listed below as
fixed were retested against the build in this folder, which is already compiled.
The final regression (20 scripts) matched expectations. This was my own testing,
not an independent audit, and **nothing was tested on antiX, Debian 12, 32-bit
or old hardware, or with a real bank login.**

Your next start: setup is already marked done on this computer, so it should not
run again. Run `./sparrow` as before (after closing any open copy).

## Changes you will notice

- **Every download now asks first.** Files that can run programs (`.desktop`,
  `.sh`, `.deb` and so on) default to Cancel. After you cancel, that page may ask
  again only once you click in it.
- **Reloading a form result asks** before sending it again.
- A page can open at most 3 windows at once and show at most 3 messages in quick
  succession. It can no longer close a tab you opened yourself.
- `mailto:` and `tel:` links say so when no program is set up for them.
- Pages without a title, and error pages, show their address in the tab.
- Closing the window while a download runs asks what to do.
- The settings window is wider, so the Troubleshooting tab is no longer hidden.
- Sparrow's own folders are made private to your account (mode 700) at start.
- For your own block lists, web addresses must use `https`. Local files still
  work.

## Security: fixed and retested

| Problem | Now |
|---|---|
| Any web page could read your bookmarks (the start page) | only Sparrow can |
| Files were saved without asking, including launcher files | always asks |
| Dangerous-site warning skipped with `site.com.` or a subdomain | blocked |
| Link to a listed site in a new tab replaced the page you were on | warns in the new tab |
| A page could close the whole browser | refused |
| Window and message floods | limited |
| A frozen page kept using the processor after its tab closed | process ended |
| A second Ctrl+W skipped "you have unsaved changes" | still asks |
| `paypal.com@evil.example` shown as typed in the address bar | the `name@` part is hidden |
| A page could fake the "requests blocked" count | ignored |

My first fix for downloads was incomplete: a review showed that files made by a
page's script still saved silently. The question now sits at a step every
download passes. Smaller hardening changes are listed as S11 in `QA.md`.

## Security: not fixed

- Engine (WebKitGTK) holes are fixed only by your system updates.
- The video helper's checksum catches a damaged download, not a tampered
  release. Block lists are not signed.
- Phishing lists cover pages and frames, not images or scripts, and can never be
  complete.
- A saved local HTML file can still send things over the network, as in other
  browsers.
- Cookies and bookmarks are not encrypted on disk.

## Security: checked, no problem found

Pasted `javascript:` tricks; stalled pages spoofing the address bar; look-alike
letters in addresses; `apt:`, `ssh:`, `steam:` and `file:` links from pages;
password prompts from embedded images; local files reading other local files;
location and WebRTC; bad certificates; mixed scripts; the page sandbox (your
home folder and Sparrow's cookies were not visible to page processes). Full
screen was only checked without a window manager, so check that on your desktop.

## Other bugs fixed

- A damaged saved session **crashed the browser at every start**.
- A fresh copy of the source could not be installed (`make install` failed).
- Quitting near the end of first-time setup repeated all of it next time.
- A page without a title kept the previous page's title.
- Restarting from Sparrow kept switched-off memory options on.
- A background list update reloaded the page, losing typed text.
- Router addresses opened over `https`; some searches were read as addresses.
- A cancelled computer test reported untried settings as "failed".
- A bookmark that failed to save (full disk) looked saved.
- Choosing "Finish in background" just as a download finished could leave the
  browser running with no window.
- Added missing basics: reopen closed tab, Ctrl+1..9, middle-click close, F11,
  F6, Esc, mouse back/forward.

## What held up

150 open/close cycles (30 on frozen pages) with flat memory and no leftover
processes; random input for several minutes on a memory-error-checking build; a
full disk; no network at first start; garbage configuration files; reset
(removes Sparrow's data, leaves files outside it alone); video playback.

## Your earlier requests, for reference

- Sparrow icon and site icons. Site icons cost -3 to +2 MB, so no switch.
- First start downloads lists and the video helper and compiles rules.
- Search engines, privacy ones first, DuckDuckGo Lite by default. Some engines
  showed robot checks, possibly because of the test network. Qwant is left out
  because it never loaded.
- Reset and re-run options, phishing and malware warnings, your own block lists,
  a separate "This site" window, the optional computer test, clickable links in
  simple view, system advice with traffic lights, icon-only shield with a count.
- YouTube simple view inconsistency: the "mobile version" option on
  `www.youtube.com` redirected to `m.youtube.com`, where simple view was off.

## Added after the report above (right-click menus, video quality, clean addresses)

- **Right-click menus:** page, link, image, selected text, text field, tabs
  (new, reload, duplicate, never unload, mute, copy address, bookmark, close,
  close others, close to the right, reopen), the empty tab row, back and forward
  (recent pages), the address bar (Paste and go) and bookmarks on the start
  page (remove). Links open in a new **tab**, never a window.
- **Video quality:** every way of playing a video (button in the simple view,
  main menu, right-click) asks first: sound only, 240p to 1080p, with a
  suggestion from memory, processor, graphics device and screen. "Always use
  this" stops the question; Settings, Video changes it. The suggestion is an
  estimate, not a playback test. Each size was checked against a real video
  (it gets that size, in H.264) and mpv played 480p and sound only.
- **Clean addresses (like CleanURLs):** `utm_source`, `fbclid` and so on are
  removed from pages you open and from requests pages make, using the
  CleanURLs/ClearURLs rules (LGPL, downloaded with the block lists, a short
  built-in set as fallback). **Your guess about the ad blocker did not work
  out:** the engine accepts address-rewriting rules but does not apply them
  (tried on 2.54 for pages, images and requests), so Sparrow's page extension
  does it. Switch: Settings, Blocking; per site in the site's settings. Sent
  forms are untouched. Redirect links (`google.com/url?q=...`) are skipped for
  addresses you type, paste or copy and for links opened in a new tab; **a plain
  click inside a page still goes through the redirect**, because skipping it
  there could bypass the dangerous-site check. If cleaning ever breaks a login,
  turn it off for that site.
- **Older hole found and fixed:** "Download Linked File" skipped the
  dangerous-site lists (one of them is a list of malware file hosts). Now
  checked, also after a redirect; "Open it anyway" still allows downloads from
  that site.
- Also fixed: a false "This page is not responding" while a page waited for an
  answer to its own question.
- **Not tested:** Mute (no audio registered on the test machine); menus inside
  pop-up windows; any of it on antiX, Debian 12 or real old hardware. The
  engine calls used are documented as 2.40 or older; not run on 2.40.
- Regression: the 20 scripts matched the earlier run except for two expected
  differences (live YouTube content; `&feature=youtu.be` now removed). The
  related ones were rerun on the final build.

## Added later: slow connections, performance, downloads, branding

- **Slow-connection mode** (Settings, Savings; per site in the site's
  settings): pictures wait for a click, web fonts, audio and video are not
  downloaded, embedded boxes wait for a click, sites that honour "Save-Data" send
  lighter pages, and a page cache is kept (revisits cost nothing). Scripts still
  run so sites keep working. Found on the way: without this mode Sparrow keeps
  **no HTTP cache at all** (a memory choice), so even cacheable files are fetched
  again on every visit.
- **How Sparrow is running** (menu or Shift+Esc): memory of the computer and of
  Sparrow, per tab, processor, swap, memory pressure, data downloaded; "put tab
  to sleep". Downloaded sizes are the ones sites announce (or the size of the
  data), so they are close, not exact.
- **Picture settings renamed:** "Load all images" / "Hold back big images (click
  to load)" / "Hold back all images (click to load)", with a sentence under the
  choice.
- **Downloads window** (opens when a download starts; Ctrl+J; toolbar button):
  progress, time left, speed, where it goes; cancel, open (not for programs),
  open folder, try again, remove. A Sparrow flies the pages from the globe to the
  folder. Not tested: Open and Open folder with real handlers installed.
- **A regression I caused and fixed:** my simple-view fix applied site settings
  too late for per-page scripts (click-to-load frames broke); now applied at load
  start for the address being navigated to.
- The full 20-script regression was rerun clean on this build.

## Cores and threads (asked: how multithreaded is Sparrow?)

- Sparrow itself runs on one GTK thread and waits on files and programs
  asynchronously. The engine runs the browser window, the network, **each loaded
  tab** and the video player as separate programs, so they use different cores
  without any setting. A tab's page process runs mostly on one busy thread plus a
  few helpers. Drawing is on the processor by design.
- Two engine options (the top JavaScript compiler tier, threaded compositing)
  looked 14-22% faster in a first test, but that was a run-order artefact: with
  runs alternated against the default (two cores, three each) they were not faster
  (compiler tier 6.4 vs 6.8; compositing 6.6 vs 6.9, and twice the processor time
  while scrolling). They were **not added**.
- **Added (optional, off by default, uses more memory while it works):** prepare
  block lists on several cores (Settings, Savings): about 30% faster on two cores
  and 2-7 times on four, using 150-330 MB more while it works.
- Performance window now shows programs and threads; the computer check has a
  "Processor cores" line.

## Added: window fix, page cache, automatic list updates

- **Bug fixed:** the performance window can be used and closed while the settings window is open,
  in either order (the settings windows were modal; they are ordinary windows now, and only one of the
  two is open at a time). Esc closes the performance and downloads windows. The mouse wheel no longer
  changes a drop-down or number under the pointer while scrolling a settings page (it had changed one of
  my own settings during a test).
- **Page cache:** Settings, Savings: off / small (default) / full. Measured with real sites, two and four
  cores, a page visited twice in one session: busy news pages loaded the second time in about 0.3-0.4 s
  instead of 0.5-0.7 s and fetched 15-30% less; Wikipedia gained nothing; memory did not rise; about 5 MB of
  disk after a few busy pages. Cost: the cache files reveal visited sites (box to empty it on close;
  "Clear browsing data" empties it; private tabs never use it).
- **Two latent faults the cache exposed, both fixed:** a start-up race that could let a first page load
  before the "block scripts from other sites" rule was ready, and the engine asking for the first pictures
  of a page before "hold back images" could act. A third effect, the engine re-checking cached files with
  their servers regardless of blocking rules, is handled by emptying the cache whenever a blocking, picture or
  site setting changes or the lists are updated.
- **Block lists update by themselves:** Settings, Blocking: when the browser is idle (default; older than 3
  days, adjustable), at a time of day you choose (a missed time is made up at the next quiet moment), or only
  by the button. Quiet: no progress bar; waits while you type, click, scroll, download, watch video or play
  audio, and while memory is short; a failed try repeats after an hour; shows last and next update.

## Worth trying yourself

Your bank and any site you log in to, especially statement downloads, sign-in
popups and confirmation messages: the new limits were only tested on pages I
wrote. Test details are in `QA.md`; the test scripts are temporary and were not
kept in the project.

I stopped the test servers and virtual display and deleted the test profiles.
The unpacked development packages and small test scripts remain in the temporary
folder, which a reboot clears. Building again after that needs
`libwebkit2gtk-4.1-dev` installed (see the README).

## Memory and CPU slimming pass

Measured one session (a heavy test page plus Wikipedia, 20 s idle sampling),
alternating runs, per-process proportional memory:

| Change | Result |
|---|---|
| Window process: toolkit GL off + EGL driver list hidden (`GDK_GL`, `__EGL_VENDOR_LIBRARY_FILENAMES`, tuning mode, user values win) | **kept**: window process 70–72 MB → 54 MB (-17 MB; the Mesa/LLVM stack was being loaded for nothing). Page and network processes unchanged. |
| JavaScript engine: `forceRAMSize`, smaller heap growth, 1 GC marker / no concurrent GC, no DFG tier | no difference beyond ±15 MB run-to-run noise (no DFG was slightly worse); not adopted |
| malloc: `MALLOC_ARENA_MAX=1`, trim/mmap thresholds | no measurable difference; not adopted (the optional system-allocator saver stays as it was) |
| Compiler: `-O2`, `-flto`, `-fno-plt`, stripping, linker hash/-O1 | binary differs by 6–40 KB of file that is not resident; no benefit; `-Os` kept |
| Dropping the 91,000 plain-domain block rules (10 shards → 1) | page process 83 → 78 MB, but loses most of the blocking: **rejected** |
| Idle CPU | window 0.0 %, network 0.0 %, page 0–0.3 % with 2–4 wakeups/s: nothing to trim |

A single small page costs about 75 MB in its page process with blocking off and
about 83 MB with it on; the engine itself is most of that.

## Round: slimming, site defaults, YouTube, small web, portal, bangs, Optimize, lists

Everything in the request was done and tested; details in QA.md and README. In short:

- **Memory:** the browser window process dropped 17-22 MB (the toolkit was loading the 3D driver
  stack for nothing). Many other things were measured and did not help (engine options, malloc,
  compiler flags, fourteen engine switches, tracking prevention): listed in README so they are not
  tried again.
- **Site settings:** every choice in the "This site" window has a default for all sites; mobile
  version is on by default.
- **YouTube:** ads inside the video data are now removed in normal view. Verified on stand-in data
  and a real page that still plays; a real ad has not been seen.
- **Search:** Wiby, FrogFind, Marginalia, Teclis, Search My Site and Mwmbl, and 130 local !bangs.
- **Portal:** `sparrow:portal`, linked from the start page: tested light sites (15 dead or unsuitable
  addresses left out), light versions of busy sites, small-web directories, and lighter programs
  for common web apps. Busy sites offer their light version once, with the three choices asked for
  plus "Open it".
- **Optimize:** one window for lists, loading common sites ahead, and the settings test; offered at
  the end of the first start. Measured gain from loading ahead is modest (10-40% on four of six
  sites, none on two).
- **Lists:** all lists (ads, cookie notices, address cleaning, security, your own) are downloaded and
  prepared at first start and by every update; security lists have their own daily clock and say so
  when they fail.
- **Tasks reopened:** two of my own earlier "done" marks (the page-process and window-process slimming)
  were premature; they were finished properly in this round.

## Round: ahead-of-time speed-ups

Five options were built and tested (see README, "Work done ahead of time", and QA.md): address
lookup at start-up (on), idle page-cache refresh (off), login pre-read (off), a spare page process
(off, 50 MB, 0.14 s for links opened in new tabs) and hover prefetch (off, large gain only for slow
pages). Honest results: the login pre-read could not be measured on this machine; hover prefetch made
no difference on the real sites tried; the spare process gains little. All of them are off by
default except the address lookup, which costs no memory.
