# Using Sparrow

[Back to the README](../README.md)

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
quick succession, close a tab you opened, or resend a form without asking. Closing a tab or
quitting asks first if you typed into a page that warns about unsaved changes. If
you cancel a download, that page may ask again only after you click in it.

**When a page cannot be loaded** Sparrow says why in plain words (no such site,
cannot connect, took too long, offline, untrusted certificate) with **Try again**
and **Go back**. For a certificate that cannot be trusted there is no "continue
anyway" button on purpose. Tabs get narrower as more are opened, and the zoom
level is shown when it changes. The first click in the address bar selects it
all.

**The address bar** suggests bookmarks and pages from any part of the name's start: "exam" finds
`https://www.example.org/`. Choosing a suggestion opens it. Words are searched for; `nas:8080`,
`router/`, `[::1]:8080` and `name:password@host` are opened as addresses, never searched for.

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
restart; if the helper program is killed it is started again; if the provider cannot be reached, lookups fail rather than falling back to the
system's DNS; if the helper cannot start, Sparrow says so and uses the system's DNS. Local
addresses, home routers' own names (such as `fritz.box`) and the video streams mpv plays use the
system's DNS. If the helper stops for good while Sparrow runs, no site opens until a restart,
rather than going back to unencrypted DNS.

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

## Pages that misbehave

A page cannot hold you in it. Without you clicking or typing in the page:
- it can ask to print once, and to download again only if you did not refuse;
- one click starts at most one other program (such as for mail) and opens at most three tabs;
- messages that follow each other closely are hidden after the third, and one with far too much text at once.

A download or print question from a tab in the background does not come up over the page you are
reading: a download waits until you go to its tab, printing is refused. The question names the site the
file comes from. A link for a program Sparrow does not open (`magnet:`, `zoommtg:`) leaves the page as it is
and says so.

**A page that needs more memory than there is** can make the whole computer stand still for minutes. When
that has gone on for half a minute, Sparrow pauses the page in front: a bar above it asks whether to stop it or let
it go on. Nothing in it is lost meanwhile, and tabs, menus and other programs answer again. Settings,
Speed and memory, "Pause a page when the memory runs out" turns this off.

**If Sparrow ended soon after its last start** (a page can need more memory than there is), the next start
shows your tabs without loading any: click one to load it. If Sparrow is running but hangs, starting it
again offers after half a minute to end it and start anew.

## Printing

**Ctrl+P**, or "Print" in the menu, opens the print window. While no printer is chosen in its list, the other pages of
that window are grey. "Pages per side" can be used only if the printer arranges the pages itself: the web engine
crashes when it has to do it (seen in WebKitGTK 2.54.3).

## Downloads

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

## Bookmarks and favorites

The star (or Ctrl+D) bookmarks the page and opens a small editor: name, folder (type a new
one), and **Favorite**. **Favorites** are the ones listed on the start page; other bookmarks
are in the manager (main menu, **All bookmarks...**, Ctrl+Shift+O, or the link on the start
page), which searches, filters by folder, toggles favorites, edits, deletes, reorders, and
imports or exports the standard HTML bookmarks file. Bookmarks from earlier versions all
count as favorites, so nothing disappears from the start page.

## Your data: export, import, and other browsers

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

## Icons

Tabs show each site's icon (faded when the tab is unloaded). Measured with and
without them, memory differed by -3 to +2 MB, within noise, so there is no
switch. Clearing browsing data also clears the stored icons. Site icons still
load in the "hold back all images" mode. They are
fetched without cookies and drawn by the page's own process in the sandbox. Left out are
icons above 1024x1024 or 512 KB, SVG ones, and those on another server that does not
allow reading them; the site's `/favicon.ico` is tried then.
