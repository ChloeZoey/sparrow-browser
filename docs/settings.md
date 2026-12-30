# Settings

[Back to the README](../README.md)

The settings window has a list of pages on the left and a **search box** above it (Ctrl+F in
the window). Typing lists every setting whose name, description or section matches, with the
page and section it is in; words people use for the same thing find each other (picture and
image, RAM and memory, GPU and graphics, clear and delete...). Choosing a result (click, or
Enter for the first, Down to move into the list) opens its page, scrolls to it and marks it
for a moment. Escape empties the search, and with an empty search closes the window. The
window opens on the page used last; the shield's *Blocking settings...* opens Ads and blocking.

| Page | What is there |
|---|---|
| General | start page, reopen tabs; search engine and search shortcuts (!bangs); middle-click scrolling; reminder of new versions |
| Appearance | dark mode and darkening other sites; the count on the shield |
| Page content | pictures (click to load); JavaScript, scripts from other sites; embedded boxes, web fonts and video; mobile versions, simple view for articles, light versions of busy sites. The defaults that each site's own settings can override |
| Ads and blocking | ads and trackers, cookie notices; keeping the lists up to date; your own lists |
| Privacy and security | tracking parts in addresses, Global Privacy Control; HTTPS-only, dangerous sites; encrypted DNS; clear browsing data, empty the cache on closing |
| Speed and memory | tabs kept loaded and the memory savers; a spare page process, loading links ahead; a faster start; cores, graphics card and threads |
| Connection and cache | slow-connection mode; the page cache and refreshing it while idle |
| Video | simple view for YouTube; video quality; mpv, the video helper, light video output; a board's own video decoder (ARM boards only) |
| Your data | export and import, other browsers; what Sparrow keeps on this computer (sizes by kind) |
| This computer | **Optimize**, the settings test and its results, live performance; setup suggestions |
| Troubleshooting | see the special screens again; restart, run setup again, reset |

## Dark mode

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

## Images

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

## Slow-connection (dial-up) mode

Settings, Connection and cache, or per site in the site's settings. For very slow or capped
connections, and the pages stay usable (scripts still run): every picture waits
for a click, web fonts, audio and video are not downloaded, embedded boxes wait
for a click, sites that honour the "Save-Data" request send lighter pages, and
the full page cache is used (see [Page cache](performance.md#page-cache)). The danger-list refresh
is weekly instead of daily and block lists are updated every two weeks by default. The simple view
button gives plain text pages on top of this. The shield menu shows how much was
downloaded for the page. The byte counts are the sizes the sites announce, or the
size of what arrived when they do not, so they are close, not exact.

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
    board-video-decoder=false
    clean-urls=true          # remove tracking parts from addresses
    video-quality=480        # leave out to be asked; 0 = sound only
    user-agent=
    warm-start=true          # look up search engine and bookmark addresses at start-up
                             # (not with encrypted DNS: it would use the system's)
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
| `SPARROW_KEEP_HUGE_PAGES=1` | leaves the system's huge memory pages alone (see [What it does to save memory](performance.md#what-it-does-to-save-memory)) |
| `SPARROW_TIMING=1` | prints how long start-up took, step by step: engine, window, block lists, first page |
| `SPARROW_NO_SANDBOX=1` | pages without WebKit's sandbox (see [Security notes](security.md)) |
