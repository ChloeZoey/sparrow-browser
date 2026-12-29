# Sparrow Browser

https://github.com/ChloeZoey/sparrow-browser

A small web browser for old computers, for Debian, antiX and similar.

It is not a new engine. Sparrow is a thin C program on top of the distribution's
WebKitGTK, so security fixes for the engine arrive with your normal system
updates. **Keep the system updated, especially if you use it for banking.**

**This project is vibecoded:** the code was written by an AI assistant (Claude), directed and
tested by its author. It has its own test suite (`tests/`) but has had no independent review or
security audit, so read the code before relying on it for anything important.

## Install

Debian, antiX and relatives:

    sudo apt install build-essential pkg-config libwebkit2gtk-4.1-dev \
                     python3 adwaita-icon-theme mpv
    make
    sudo make install

Fedora (package names checked against Fedora 43; Sparrow has not been run on Fedora):

    sudo dnf install gcc make pkgconf-pkg-config webkit2gtk4.1-devel \
                     python3 adwaita-icon-theme mpv
    make
    sudo make install

postmarketOS and Alpine: see [Phones and postmarketOS](#phones-and-postmarketos).

Then run `sparrow`, or pick it from the menu. It also runs straight from the
build folder with `./sparrow`.

## Missing parts

Two checks, for the Debian, Fedora and Alpine (postmarketOS) families, each with an **Install** button that asks for
your password (the desktop's dialog, or a terminal where there is none):

- **Before starting** (installed copies): the `sparrow` command is a small script that looks for
  WebKitGTK, GTK and libsoup, without which the program cannot load, then runs `sparrow-bin`.
  It asks with whatever dialog program exists (zenity, kdialog, xmessage) or in the terminal.
  Started from the menu on a system with none of those, it opens a terminal showing the command.
  Running `./sparrow` in the build folder skips this check.
- **After the window opens**: secure connections, certificates, toolbar icons and python3 are
  asked about at every start while missing; mpv and the in-page sound and video plugins can be
  answered with **Don't ask again**.

On other distributions the missing parts are only listed. On image-based Fedora (Silverblue and
the like) the `rpm-ostree` command is shown instead of installing. yt-dlp is not a system
package: Sparrow keeps its own copy.

## Phones and postmarketOS

postmarketOS (and Alpine Linux, which it is built on) has everything Sparrow needs. On the
phone, in the unpacked folder:

    sh install.sh

or as a package, from the `postmarketos` folder: `abuild -r`, then
`doas apk add ~/packages/*/*/sparrow-browser-*.apk` (the first lines of `APKBUILD` say how to
set up `abuild`). The zip's ready-made program is for ordinary 64-bit PC systems, so on a phone
`install.sh` always builds Sparrow from source. Missing parts are installed with `apk`, asking
for the password with `doas` where there is no `sudo`; advice about zram and earlyoom names
OpenRC's commands. Sparrow should appear in the app list of Phosh and Plasma Mobile: its
desktop file carries their keys for phones (not yet seen on a phone).

**The phone layout.** Whenever the window is narrower than 600 pixels (a phone, a phone turned
upright, or a small desktop window) Sparrow switches to a layout for small touch screens, and
back at 640:

- the address bar alone at the top (with Reload);
- a bar at the bottom: Back, Forward, Tabs (showing how many are open), Simple view, the
  blocking shield and the menu;
- no row of tabs: the Tabs button shows a list of them, each with its menu and a close
  button, and buttons for a new tab, a new private tab and reopening a closed one;
- holding a finger on Back or Forward lists the pages behind or ahead, as a right click does
  (this works in the wide layout too, with a held mouse button); holding it on Tabs lists the
  tabs closed lately;
- the menu adds Start page and leaves out keyboard shortcuts;
- Settings shows the list of pages first, then the page chosen, with a back arrow;
- every other window (bookmarks, downloads, site settings, How Sparrow is running) is fitted
  to the screen: long text wraps, rows of buttons flow onto more lines, tall windows scroll.

Nothing else changes: the settings, the memory savers and the blocking are the same.
On Wayland, **Settings, Video, Light video output** only lowers the picture size: mpv keeps
its usual output, since its shared-memory one (`wlshm`) failed under both phone-style
compositors tried.

What has and has not been tried is in QA.md: the layout was tested on phone-sized virtual
screens, at scale 1 and 2, and the program was built and run on Alpine's own libraries
(musl); it has not been run on a real phone, with a touch screen or an on-screen keyboard,
or on an ARM processor.

## First start

Sparrow sets itself up before showing pages:

1. downloads current block lists: ads and trackers, cookie notices and popups, the
   rules for cleaning addresses, and the phishing and malware lists (the included
   lists are used if that fails);
2. compiles the ad blocking rules and the cookie-notice rules, once (the cookie-notice
   rules are kept ready on disk and loaded only when you switch that setting on);
3. downloads the video helper (`yt-dlp`) and, if `mpv` is missing, offers to
   install it;
4. offers **Optimize**: optional steps that make Sparrow faster on this computer
   (see below).

It took about 20 seconds on a fast machine; expect minutes on an old one. Each
download can be skipped and gives up after two minutes. A download that failed,
for example with no network, is retried in the background at a later start; one
you skipped is not. You can pick a search engine on the same screen.

Installing `mpv` needs your password. Sparrow asks through `pkexec` if your
desktop has a password dialog, otherwise it opens a terminal running
`sudo apt install mpv`.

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

## Light web portal

`sparrow:portal`, linked from the start page, lists: light versions of busy sites (CNN
Lite, NPR Text, CBC Lite, ...), about sixty light sites to bookmark (from the lists at
github.com/mdibaiee/awesome-lite-websites and greycoder.com/a-list-of-text-only-new-sites
plus others), and programs to install instead of web apps (mail, office, PDF, music,
news, chat; Debian package names). Every site address was fetched before it was
listed, and 15 that failed or turned out not to be light were left out (see QA-REPORT.md).
The figures next to each site are the size of its page text and its script count, not
a full measurement. The lists are in `portal/*.tsv`; `tools/check-portal.sh URL` tests
an address again and `tools/make-portal.py > portal.h` rebuilds the page.

**Light versions of busy sites.** Opening CNN, NPR, CBC, the Christian Science Monitor,
YouTube, ESPN, the Guardian, Slashdot or weather.com (their front pages, and CNN and NPR
articles) shows a bar at the top of the page: **Open it**, **Always open it**,
**Not now** (until Sparrow closes) or **Don't ask again**. "Always" sends the site to
its light version before anything of the original is loaded. For YouTube the light
version is Sparrow's own simple view. The answers are kept per site under Settings,
General, where they can be changed, and the offers can be switched off. Some light
versions are not the site's own (marked unofficial), and a light version cannot always
do everything: NPR Text has no audio player, for instance.

## Search engines

Chosen under **Settings, General**; privacy-focused engines are listed first.
DuckDuckGo Lite is the default. "Memory" is the whole browser showing one result
page; engines were checked on one day from one network.

| Engine | Memory | Without JavaScript | Notes |
|---|---|---|---|
| DuckDuckGo Lite | 156 MB | yes | plain text results |
| DuckDuckGo HTML | 163 MB | yes | |
| DuckDuckGo No AI | 270 MB | falls back to HTML | AI features off |
| DuckDuckGo, Start, Safe | 280-300 MB | falls back to HTML | Start and Safe looked the same as the main site |
| Startpage | 269 MB | no | |
| Brave Search | 270 MB | yes | |
| Mojeek | 174 MB | no | may ask you to prove you are not a robot |
| Swisscows | 271 MB | yes | shows a paid-plan offer you can cancel |
| MetaGer | 222 MB | - | asks for a paid key before any results |
| Kagi | 237 MB | no | paid service |
| Google | 489 MB | no | |
| Google, web results only | 332 MB | no | may ask you to prove you are not a robot |
| Bing | 281 MB | yes | |
| Yahoo | 329 MB | yes | |
| Ecosia | 313 MB | no | cookie notice |
| Yandex | 319 MB | no | may ask you to prove you are not a robot |
| Wiby | 191 MB | yes | small index of hand-made, old-style sites: few results, no ads |
| FrogFind | 187 MB | yes | made for old computers; Sparrow introduces itself to it as an old browser, because modern browsers get a notice instead of a search box |
| Marginalia | 220 MB | yes | small and independent sites |
| Search My Site | 232 MB | yes | personal sites and blogs their owners submitted |
| Mwmbl | 292 MB | not checked | community-run, open source; refused a plain fetch, so only seen in Sparrow |
| Teclis (Kagi small web) | 370 MB | no | the page is small but its results come from script |

Robot checks seen in testing may have been caused by the test network; where
one appeared, the memory figure is for that page. Qwant is left
out: it answered "temporarily unavailable" every time. DuckDuckGo's `.onion`
address is left out because Sparrow has no Tor support. **Custom address** takes
any URL with `%s` where the words go.

## Icons

Tabs show each site's icon (faded when the tab is unloaded). Measured with and
without them, memory differed by -3 to +2 MB, within noise, so there is no
switch. Clearing browsing data also clears the stored icons. Site icons still
load in the "hold back all images" mode.

## What it does to save memory

- Background tabs are unloaded. The number kept loaded depends on RAM: 1 up to
  768 MB, 2 up to 1.5 GB, otherwise 4. An unloaded tab (moon icon) reloads when
  you open it, and loses its scroll position and back history.
- A tab is not unloaded while you have typed into it, if you typed a password
  into it (while it stays on that site), while it plays audio or downloads, if
  it is a popup or has one open, or if you pin it. These can exceed the limit.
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

## Using it

**About Sparrow** (`sparrow:about`, linked at the bottom of the start page and from Settings,
Troubleshooting): the version, what Sparrow runs on (engine, toolkit, system, memory, screen,
drawing, sandbox), the folders where it keeps settings, data and cache, credits and the
license. Like Sparrow's other pages it opens only from Sparrow itself or the address bar, never
from a web page's link, since it shows folder names and system details.

**Shield button** (icon only; hover for details): green check = blocking, orange
slash = off for this page, grey dashes = not used here. Its menu shows how many
requests were blocked on the page, quick switches for the site, and links to the
site and blocking settings. The count can also be drawn on the icon (Settings,
Blocking). It counts blocked requests, not hidden page elements.

**Book button: simple view** (called "light view" in earlier versions, so as not to be
mistaken for the opposite of dark mode; settings files keep the old names), remembered per site. Downloaded scripts, web fonts
and frames from other sites are not loaded, and large images wait for a click.
Short scripts written into the page itself still run.

- Articles are shown as plain readable text (Mozilla Readability, falling back
  to the page's own article text if Readability would lose paragraphs).
- YouTube becomes a search box, a video list, a description with working links
  and a **Play in mpv** button. All YouTube addresses share one set of settings,
  and "mobile version" is ignored there.
- Other pages are shown without their downloaded scripts. Many will look broken;
  press the button again.

**Padlock** in the address bar, or the shield button's menu: **settings for this
site**. At the top is the connection: for HTTPS sites who the certificate was issued
to and by, the names it covers, its dates (and the days left) and its SHA-256
fingerprint; for HTTP sites a plain warning. Then what the site has stored here (page
cache, saved data, cookies, with a button to clear the first two), and the choices:
never unload, blocking, Global Privacy Control, HTTPS-only, JavaScript, simple view,
mobile version, loading embedded content from other sites, dark mode, pictures.
The window shows one line about the connection, with the certificate and stored data folded
under **Details**; the common switches come first, each with an icon, and the rest are under
**More**.
**Load embedded content** off shows a button in place of each frame from another site (its
default follows "Load embedded boxes only when clicked" and slow-connection mode; the simple
view always uses buttons). **Dark mode for this site** darkens its light pages (and the simple
view) even when dark mode is off elsewhere, or leaves it light when dark mode is on. A site with
a dark theme of its own follows the setting for all sites: the engine can only tell every site,
not one, that you prefer dark. Every one of these (except "never unload", which
belongs to a tab) has a matching default for all sites in Settings, mostly on the **Page content** page
(pictures, JavaScript, scripts from other sites, embedded boxes, fonts and video, mobile
version, simple view) and the rest under Ads and blocking, Privacy and security, and
Connection and cache. A choice made for one site wins over the default.

**Pages cannot** save a file without asking (program-type files default to
Cancel), open more than three windows at once, show more than three dialogs in
quick succession, close a tab you opened, or resend a form without asking. If
you cancel a download, that page may ask again only after you click in it.

**When a page cannot be loaded** Sparrow says why in plain words (no such site,
cannot connect, took too long, offline, untrusted certificate) with **Try again**
and **Go back**. For a certificate that cannot be trusted there is no "continue
anyway" button on purpose. Tabs get narrower as more are opened, and the zoom
level is shown when it changes. The first click in the address bar selects it
all.

The settings window and the site settings window are ordinary windows, not blocking
questions: the performance and download windows can be used and closed while they are open
(only one of the two settings windows is open at a time). The mouse wheel scrolls a settings
page and never changes a drop-down or number under the pointer. Esc closes the performance
and download windows.

**Right click** (the usual menus):

- A page: back, forward, reload, bookmark, copy address, find, print. A link:
  open in a new tab, copy (cleaned), download, and **Play link in mpv** for
  YouTube videos. Images, text fields and selected text have their own items,
  including a web search for the selection.
- A tab: new, reload, duplicate, never unload, mute (when playing), copy
  address, bookmark, close, close others, close those to the right, reopen.
- The empty tab row: new tab, reopen closed. Back and forward: recent pages.
- The address bar: Paste and go. A favorite on the start page: remove it from favorites, or remove the bookmark.

**Tracking parts are removed from addresses** (Settings, Privacy and security; per site in
the site's settings), using the rules of the CleanURLs/ClearURLs extension:
`utm_source`, `fbclid` and the like are cut from the pages you open and from the
requests pages make. Redirect links (such as `google.com/url?q=...`) are skipped
for addresses you type, paste or copy, and for links opened in a new tab. A
plain click inside a page still passes through the redirect. Sent forms are not
touched. This is done by Sparrow's page extension: the engine's content blocker
accepts rewriting rules but does not apply them (tried on WebKitGTK 2.54). The
rules come with the block lists, with a short built-in list as a fallback.

**Main menu**, in three groups: this page (find, zoom, print, play the video in mpv); what
you keep (bookmark this page, bookmarks, downloads, reopen a closed tab, new private
tab); and Sparrow itself (how Sparrow is running, settings, quit). The settings of the
current site are in the shield menu, next to blocking.

**Private tabs** (Ctrl+Shift+P, the menu, the right-click menu of the + button or of a
link): a violet address bar and a lock on the tab show them. They use a separate engine
context that keeps cookies, cache and site data in memory only: they end with the last
private tab, and tabs opened from a private tab are private too. Private tabs are not in
the saved session, not in the list of closed tabs, get no site icons, and the start page
says so. Not hidden: your provider and the sites still see you, files you download stay
on the computer, and a site setting you change is saved under the site's name. It costs a
second set of engine processes while a private tab is open.

**Privacy and security switches** (Settings, Privacy and security; each can be switched off for one site):
**HTTPS-only** opens `http://` addresses as `https://`, including pictures, frames and
redirects. Addresses on this computer or the home network, and numbers like 192.168.1.1,
are left alone. If a site has no secure version Sparrow says so and offers "open the
unencrypted version anyway" for that site until you quit. **Global Privacy Control** sends
the Sec-GPC signal and sets navigator.globalPrivacyControl. **Encrypted DNS**
(Cloudflare, Quad9, Google or an address of your own) looks names up over HTTPS through
a small helper program (Sparrow's own binary started with --doh-proxy) that listens on
127.0.0.1 only, protected by a random password, and stops when Sparrow does. It needs a
restart; if the provider cannot be reached, lookups fail rather than falling back to the
system's DNS; if the helper cannot start, Sparrow says so and uses the system's DNS. Local
addresses and the video streams mpv plays use the system's DNS.

**Middle-click autoscroll:** middle-click an empty part of a page and move the mouse; the
farther, the faster. A click, a key or the wheel stops it. Links, buttons and text fields
keep their own middle-click.

**Keys and mouse:** Ctrl+L / F6 address (Esc gives up), Ctrl+T new tab,
Ctrl+Shift+T reopen a closed tab (also by right-clicking +), Ctrl+Shift+P private tab, Ctrl+W or middle-click a tab to close,
Ctrl+Tab / Ctrl+Shift+Tab / Ctrl+1..9 switch, Ctrl+F find, Ctrl+D bookmark, Ctrl+Shift+O
bookmark manager,
Ctrl+R / F5 reload, Esc stop, Ctrl+P print, Ctrl +/-/0 zoom, F11 full screen,
Ctrl+J downloads, Shift+Esc how Sparrow is running, Ctrl+Q quit, Alt+Left/Right or the mouse side buttons back and forward.
In the find bar Enter / F3 go to the next match, Shift+Enter / Shift+F3 to the
previous one; it shows how many there are, or "Not found".
Ctrl-click or middle-click a link opens it in a background tab.

## Protection from dangerous sites

On by default (Settings, Privacy and security). Sparrow checks addresses against the phishing
and malware host lists of [malware-filter](https://gitlab.com/malware-filter)
(PhishTank, OpenPhish, URLhaus; CC BY-SA 4.0 and CC0), about 18,500 addresses in
under 500 KB, with no measurable memory cost. They are refreshed daily.

A clicked link, typed address or redirect to a listed site gets a warning page,
and nothing is sent to the site. You can go back or open it anyway for the
session. A listed frame inside a page is blocked with a short notice. New
phishing sites appear every hour: this reduces risk, it does not remove it.

## Your own block lists

Settings, Ads and blocking: add a list by web address or file, in ad-block (EasyList
style) or hosts-file format. Switch each on or off, or remove it; "Update block
lists now" refreshes them. Hosts-file entries also get the warning page.
Rules needing scripts or advanced selectors are skipped.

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

## Troubleshooting

Settings, **Troubleshooting**: preview the first-launch screen, show the video
error, the dangerous-site warning or the "page stopped" screen, run first-launch
setup again, restart, or **reset Sparrow completely** (deletes its settings,
logins, bookmarks, lists and video helper after confirmation; Downloads are
kept).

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

## Settings

The settings window has a list of pages on the left and a **search box** above it (Ctrl+F in
the window). Typing lists every setting whose name, description or section matches, with the
page and section it is in; words people use for the same thing find each other (picture and
image, RAM and memory, GPU and graphics, clear and delete...). Choosing a result (click, or
Enter for the first, Down to move into the list) opens its page, scrolls to it and marks it
for a moment. Escape empties the search, and with an empty search closes the window. The
window opens on the page used last; the shield's *Blocking settings...* opens Ads and blocking.

| Page | What is there |
|---|---|
| General | start page, reopen tabs; search engine and search shortcuts (!bangs); middle-click scrolling |
| Appearance | dark mode and darkening other sites; the count on the shield |
| Page content | pictures (click to load); JavaScript, scripts from other sites; embedded boxes, web fonts and video; mobile versions, simple view for articles, light versions of busy sites. The defaults that each site's own settings can override |
| Ads and blocking | ads and trackers, cookie notices; keeping the lists up to date; your own lists |
| Privacy and security | tracking parts in addresses, Global Privacy Control; HTTPS-only, dangerous sites; encrypted DNS; clear browsing data, empty the cache on closing |
| Speed and memory | tabs kept loaded and the memory savers; a spare page process, loading links ahead; a faster start; cores, graphics card and threads |
| Connection and cache | slow-connection mode; the page cache and refreshing it while idle |
| Video | simple view for YouTube; video quality; mpv, the video helper, light video output |
| Your data | export and import, other browsers; what Sparrow keeps on this computer (sizes by kind) |
| This computer | **Optimize**, the settings test and its results, live performance; setup suggestions |
| Troubleshooting | see the special screens again; restart, run setup again, reset |

### Dark mode

Off by default. **Dark mode** darkens the simple view and tells sites to use their
own dark theme if they have one. The browser's own bars turn dark only if your
GTK theme has a dark version (Adwaita does; HighContrast does not, and some
antiX themes may not).

**Darken all other sites too** (on once dark mode is on) inverts the colours
of pages that stay light, leaving pictures and video as they are. Limits:

- It looks odd on some sites: coloured headers change shade, boxes that were
  already dark turn light, and some logos or background pictures can look wrong.
- A page may flash light while it loads.
- Scrolling a long article took 2.7-3.3 s of processor time against 1.6-1.8 s
  without it, and about 5 MB more memory. Turn it off on a slow computer, or per
  site under This site.

### Slow-connection (dial-up) mode

Settings, Connection and cache, or per site in the site's settings. For very slow or capped
connections, and the pages stay usable (scripts still run): every picture waits
for a click, web fonts, audio and video are not downloaded, embedded boxes wait
for a click, sites that honour the "Save-Data" request send lighter pages, and
the full page cache is used (see "Page cache" below). The danger-list refresh
is weekly instead of daily and block lists are updated every two weeks by default. The simple view
button gives plain text pages on top of this. The shield menu shows how much was
downloaded for the page. The byte counts are the sizes the sites announce, or the
size of what arrived when they do not, so they are close, not exact.

### Page cache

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

### Optimize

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

### Work done ahead of time

Five more ways to be quicker, each a setting (Speed and memory, or Connection and cache for
the cache refresh), with what was measured:

| Setting | Default | What it does | Measured |
|---|---|---|---|
| Look up the search engine and bookmarks at start-up | on | Asks the engine to resolve the addresses of your search engine, start page and first bookmarks a moment after starting. Only DNS: the engine has no call for opening the connection itself without a page process, which would cost memory | the first lookup of a site took 30-215 ms here (about 90 ms typical); that is the most it can save, per site, once |
| Refresh the page cache while idle | off | Repeats Optimize's "load common sites ahead" once a week (`cache-refresh-days`), only after five quiet minutes with 700 MB free, stopping when you return; a stopped run is retried in six hours | a run loads 19 sites and downloads about 35 MB; the cache gain is in the Optimize section above |
| Read Sparrow's files into memory at login | off | Writes `~/.config/autostart/sparrow-preload.desktop`, which runs `sparrow --preload`: it asks the system to read the engine libraries, its helper programs and (with 1.5 GB or more) the prepared blocking rules into the file cache at the lowest priority, then exits. Desktops that ignore that folder need the command in their own start-up list | **not measured**: on this machine a 92 MB library reads in about 110 ms whether or not it is in the cache, so no difference could be shown. It is meant for slow disks |
| Keep a page process ready for the next tab | off | Holds one started page process, never navigated (so no blank page appears in the back history); the next tab that loads without typing takes it, and a new spare is made four seconds later. Dropped when memory runs short; not for private tabs | the spare is a 50 MB process. A link opened in a new tab showed its page in 0.07 s after switching to it, against 0.21 s: **0.14 s sooner**. A tab you open and type in gains nothing, because its process starts while you type |
| Load a link in advance when the pointer rests on it | off | After 200 ms on a link, adds `<link rel=prefetch>` (the engine's own prefetch, turned on per page; needs WebKitGTK 2.42, so it does nothing on Debian 12's 2.40). Skips action-like addresses (logout, delete, buy, ...), plain links from secure pages, touch, private tabs, slow-connection mode, the simple view and a cache that is off | a page that takes 1.5 s to arrive opened in 0.11 s after a rest on its link (one request instead of two); on Hacker News and GitHub, on a fast connection, **no measurable difference** |

(An earlier try used an ordinary fetch instead of the engine's prefetch; the engine kept
none of its answers, so the click still waited.)

### Search shortcuts (!bangs)

Type `!w linux` (or `linux !w`) in the address bar to search Wikipedia directly, `!yt cats`,
`!gh`, `!so`, `!man`, `!deb`, `!a` and about 120 others (130 in all), as in DuckDuckGo; a bang alone
(`!gh`) opens the site. The list is built into Sparrow, so nothing is looked up online and
it works offline. `!bangs` opens the full list. Your own go in Settings, General (one per
line: `!name https://example.org/search?q=%s`) and win over the built-in ones. Unknown
bangs are searched for as typed, and the whole feature can be switched off. The list includes
the small-web search engines (Wiby, FrogFind, Marginalia, Teclis, Search My Site, Mwmbl).

### Block lists stay up to date by themselves

Settings, Ads and blocking: **automatically when the browser is idle** (the default; lists older than
3 days, changeable from 1 day to a month), **every day at a time you choose** (a missed time
is made up at the next quiet moment), or only by the button. It is checked once a minute while
Sparrow runs and works quietly: no progress bar, one small message at the end. It waits while
you type, click, scroll or move the pointer (5 minutes of quiet), download, watch a video or
play audio, and while less than 700 MB of memory is free. A failed attempt is retried after an
hour. The lists are about 5 MB; rebuilding the page rules takes a few seconds of processor time.
The settings show when the lists were last made and when the next update is due.

What an update covers: the ad and tracker rules, the cookie-notice rules (compiled even
when switched off, so switching on is instant), the address-cleaning rules, and **your own
lists** (each is fetched again from its address). The phishing and malware lists follow a
shorter clock of their own, because they go stale within days: checked every hour while
Sparrow runs and downloaded when older than a day (a week in slow-connection mode), also
when automatic list updates are off. If they cannot be downloaded Sparrow says so and
tries again within the hour; the older copy stays in use meanwhile.

### Cores, threads and the graphics card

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

### How Sparrow is running

Main menu, or Shift+Esc: memory of the computer, of Sparrow as a whole (browser
window, page processes, network, video player), what each tab uses (biggest
first; tabs that share a process say "shared"), asleep tabs, processor use, load,
swap, memory pressure, data downloaded and requests blocked. "Put tab to sleep"
frees a tab's memory. It updates every two seconds while open and costs nothing
when closed. Memory is PSS (shared memory counted fairly).

### Downloads

A window opens when you agree to a download: a Sparrow carries the pages from a
globe to a folder and flies back for the next (after the old Internet Explorer
dialog; the bird is drawn from the same shapes as the icon, and also appears on
the start page and the error pages), with the progress, the amount
copied, the time left, the speed and where it goes. Several downloads are listed
together. Per download: Cancel, Open (not for files that can run programs),
Open folder, Try again (asks again), Remove from list. Ctrl+J or the arrow button
in the toolbar (shown after the first download) reopens it; it closes itself
when downloads finish unless you untick the box. Where the server does not state
the size the bar just moves and the amount copied is shown.

### Bookmarks and favorites

The star (or Ctrl+D) bookmarks the page and opens a small editor: name, folder (type a new
one), and **Favorite**. **Favorites** are the ones listed on the start page; other bookmarks
are in the manager (main menu, **All bookmarks...**, Ctrl+Shift+O, or the link on the start
page), which searches, filters by folder, toggles favorites, edits, deletes, reorders, and
imports or exports the standard HTML bookmarks file. Bookmarks from earlier versions all
count as favorites, so nothing disappears from the start page.

### Your data: export, import, and other browsers

Settings, **Your data**.

- **Export...** writes one zip file, or a folder, with a subfolder for each kind: bookmarks
  (also as HTML), settings, per-site settings, your own block lists, open tabs, cookies and
  stored site data. Everything is ticked by default. The export is not encrypted, and cookies
  in it give access to signed-in accounts: keep it private (the zip is readable only by you).
- **Import zip / Import folder** offers the kinds found in it, all ticked. What you import
  replaces what is there; the old files are kept in `before-restore` folders. Sparrow
  restarts to do it.
- **Import from another browser** finds Firefox, LibreWolf, Waterfox, Pale Moon, SeaMonkey,
  Chrome, Chromium, Brave, Edge, Vivaldi, Opera and Falkon (including common Flatpak and Snap
  locations). It adds their bookmarks (the bookmarks bar becomes favorites; addresses you
  already have are left alone) and, from the Firefox family only, cookies, so you stay signed
  in. Chrome-family cookies are encrypted for that browser and cannot be read. History and
  saved passwords are not imported: Sparrow keeps neither. Any other browser: export its
  bookmarks to HTML and import that in the bookmark manager.

### Images

Settings, Page content, **Pictures**: *Load all images*, *Hold back big images (click to load)* (icons, logos and small
pictures still load; big ones show a grey box of the same size), *Hold back all
images (click to load)*, or *Load images only when they are on screen*: each picture
loads by itself when it comes within 100 pixels of view, so nothing is downloaded for
parts of a page you never scroll to (checked with pictures at the top, middle and bottom
of a long page, background pictures included). A held-back image is not downloaded. CAPTCHAs
and QR codes need a click too. This mostly saves bandwidth; the memory saved is small or nothing.

In the two click-to-load modes, one click on a held-back picture loads it and **does nothing
else**: the page does not hear of the press or the click, so a link or script behind the picture
waits for a second click. This holds under see-through layers too. A click on something visibly
lying on top of a picture (a menu, a button, a headline) still goes to the page. If the page
gives the picture a description (`alt`, `aria-label`, `title`), the box shows it. A picture that
fails to arrive gets its box back, marked *Not loaded: try again*.

*Right-click → Click without loading the image* sends the page a click and leaves the picture
unloaded. The click is one made by a script: a site that insists on a real one ignores it (load
the picture, then click). The entry is not offered for pictures inside embedded frames.

### Memory savers

| Option (page in Settings) | Measured effect | Price |
|---|---|---|
| Tabs kept loaded (Speed and memory) | each extra tab costs a page's memory | more saves reloading on slow processors |
| Run page scripts without the compiler (Speed and memory) | about 25 MB per page | more processor time; web apps slower |
| System memory allocator (Speed and memory) | 5-15 MB less on light pages; 12 MB more on BBC News, 160 MB more on a script-heavy page | 10-40% more processor time; rarely worth it |
| Block scripts from other sites (Page content) | 60-100 MB on news pages, none on Wikipedia | comments, sign-in and payment boxes often break |
| Load embedded boxes when clicked (Page content) | about 180 MB on a page with two embedded videos | verification and map boxes need a click |
| Simple view for YouTube (Video) | search results: about 240 MB instead of 600-650 MB | no comments or subscriptions |

## Configuration files

`~/.config/sparrow/config.ini` (all optional; the menus write it for you):

    [browser]
    homepage=sparrow:home
    search-engine=ddg-lite   # or custom, using the address below
    search=https://example.org/search?q=%s
    max-live-tabs=0          # 0 = choose from RAM
    restore-session=true
    block-ads=true
    hide-annoyances=false
    lite=false               # block web fonts and video
    images=show              # show, large or none
    light-youtube=false      # "simple view for YouTube" (it was called simple view)
    dark=false
    dark-invert=true         # used only when dark=true
    light-video-output=false
    clean-urls=true          # remove tracking parts from addresses
    video-quality=480        # leave out to be asked; 0 = sound only
    user-agent=
    warm-start=true          # look up search engine and bookmark addresses at start-up
    cache-refresh=false      # refresh the page cache while idle, every cache-refresh-days (7)
    preload-login=false      # kept in step with the autostart file by the settings
    spare-process=false      # keep a page process ready (about 50 MB)
    prefetch-hover=false     # prefetch a link when the pointer rests on it
    gpu=false                # draw pages with the graphics card
    threads=false            # extra painting and script threads
    bangs=true
    bangs-custom=!name https://example.org/search?q=%s;
    mobile=true              # ask sites for their phone version (the default for all sites)
    javascript=true          # default for all sites
    light-all=false          # simple view for every article page
    suggest-light=true       # offer light versions of busy sites

    [light-versions]         # your answers: never or always, by site (cnn, npr, ...)

    [memory]
    no-jit=false
    system-allocator=false
    block-third-party-scripts=false
    click-frames=false

Per-site choices are stored in `sites.ini` next to it.

Environment variables and switches, for troubleshooting and measuring:

| | What it does |
|---|---|
| `sparrow --no-gpu` | starts once without the graphics card option |
| `sparrow --no-tuning` | the engine's own defaults: no memory or speed settings (for comparisons) |
| `SPARROW_KEEP_HUGE_PAGES=1` | leaves the system's huge memory pages alone (see "What it does to save memory") |
| `SPARROW_TIMING=1` | prints how long start-up took, step by step: engine, window, block lists, first page |
| `SPARROW_NO_SANDBOX=1` | pages without WebKit's sandbox (see "Security notes") |

## Making a weak machine cope

- Use compressed swap (zram): `sudo apt install zram-tools`. On a machine with
  under 1 GB this matters more than anything the browser can do. Keep some disk
  swap as well.
- Run a light window manager and close other programs.
- Prefer mobile or "lite" versions of heavy sites.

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

## What was measured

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

Under a hard memory limit with no swap, the sites above opened one after another in one tab:

- **Earlier measurement:** at 700 MB all loaded; at 512 MB all except YouTube, whose page ran
  out of memory (the browser kept running when only the page process was killed). With the
  simple view, YouTube search and a video page worked under the same limit.
- **December 2026** (`tests/memlimit.sh`, Wikipedia, BBC News, Guardian, Mastodon, YouTube):
  at 512 MB all loaded; at 384 MB Mastodon's page ran out of memory in every run, and YouTube
  still loaded after it.

The limit covers the browser alone. A real machine also has to fit the system
and desktop, so plan on swap or zram.

## Limits

- **Not tested** on antiX, on Debian 12, on 32-bit hardware, on real old
  hardware, or with a real bank or social media login. It uses only engine
  functions available since WebKitGTK 2.40 (Debian 12 / antiX 23).
- Debian 13 has no regular 32-bit PC install. For 32-bit machines use antiX or
  Debian 12.
- The simple view and video playback depend on how sites build their pages. A
  YouTube change can break either one. Playback was tested on a virtual display,
  not on old hardware or with sound.
- No security keys / passkeys, no video calls, no password manager, no
  extensions, no history list.
- Some sites refuse browsers they do not recognise.
- Ad blocking is simpler than uBlock Origin: rules needing scripts or advanced
  selectors are skipped, so some ads get through. YouTube's own video ads cannot be
  blocked by address, so Sparrow treats YouTube separately (see below).

## Security notes

Pages run in WebKit's sandbox, invalid certificates are refused, third-party
cookies are blocked, and permission requests (location, notifications and so
on) are denied. WebRTC is off. Only Sparrow itself can read its start page
(your bookmarks). The sandbox needs `bubblewrap` and user namespaces. If pages
never load on your system, `SPARROW_NO_SANDBOX=1 sparrow` turns it off; do not
use that for banking.

What Sparrow cannot do for you:

- Engine security holes are fixed only by your distribution's WebKitGTK
  updates. An out-of-date system is not safe for banking.
- The phishing and malware lists check pages and frames, not every image or
  script, and never contain every bad site.
- The video helper is checked against a checksum published with it. That
  catches a damaged download, not a tampered release.
- Block lists are fetched over HTTPS and are not signed.
- Nothing is encrypted on disk beyond file permissions: anyone who can use your
  account can read your cookies and bookmarks.
- This was tested by its author's own QA with hostile test pages. It has had no
  independent security audit.

## Block list credits

EasyList and EasyPrivacy (https://easylist.to), GPL 3 / CC BY-SA 3.0. Fanboy's
Annoyance List, CC BY 3.0. `make` converts them into `filters/`; the testers' zip includes
those converted copies.

Address cleaning rules (`filters/clean.rules`, converted) are from the ClearURLs
project (https://gitlab.com/ClearURLs/Rules), LGPL 3.

The sparrow icon was drawn for this project; `tools/render-icons.c` makes the
PNG sizes from the SVG.

`light/Readability*.js` is Mozilla Readability 0.6.0, Apache-2.0
(`light/LICENSE-Readability.md`).

## License

Sparrow Browser is free software: you can redistribute it and/or modify it under the terms
of the GNU General Public License as published by the Free Software Foundation, either
version 3 of the License, or (at your option) any later version. It is distributed WITHOUT
ANY WARRANTY. See `LICENSE` for the full text. The parts listed under credits above keep
their own licenses.
