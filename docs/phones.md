# Phones and postmarketOS

[Back to the README](../README.md)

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

What has and has not been tried is in [QA.md](../QA.md): the layout was tested on phone-sized virtual
screens, at scale 1 and 2, and the program was built and run on Alpine's own libraries
(musl); it has not been run on a real phone, or with a touch screen or an on-screen keyboard.
On ARM it has only been run on Raspberry Pi OS, in an emulated computer
([Raspberry Pi and other ARM boards](raspberry-pi.md)).
