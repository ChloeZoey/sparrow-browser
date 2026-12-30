# Installing and first start

[Back to the README](../README.md)

The install commands are in the [README](../README.md#install); for phones see
[Phones and postmarketOS](phones.md), and for boards such as the Raspberry Pi
[Raspberry Pi and other ARM boards](raspberry-pi.md).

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
   (see [Optimize](performance.md#optimize)).

It took about 20 seconds on a fast machine; expect minutes on an old one. Each
download can be skipped and gives up after two minutes. A download that failed,
for example with no network, is retried in the background at a later start; one
you skipped is not. You can pick a search engine on the same screen.

Installing `mpv` needs your password. Sparrow asks through `pkexec` if your
desktop has a password dialog, otherwise it opens a terminal running
`sudo apt install mpv`.

## New versions

From 0.1.6 on, Sparrow asks GitHub once a week for the number of the newest version, and shows a bar when there is one:

- **Update now** downloads it (about 3 MB), checks it, asks for your password and installs it; then restart Sparrow.
  Where there is no password dialog, and on systems where Sparrow has to be compiled (postmarketOS, Alpine, 32-bit),
  this goes on in a terminal window. Settings, bookmarks and open tabs stay.
- **What is new** opens that version's page. **Later** is quiet for three days, **Skip** until the version after it.

Nothing is downloaded or installed without a click. "Update now" is there only for a Sparrow installed with
`install.sh` or `sudo make install`; one from a package or run from its folder only tells you. To turn the reminder off, or to check at once:
**Settings, General, New versions of Sparrow**. Versions before 0.1.6 have to be updated by hand, the way they were installed.

The web engine is not part of this: it is updated with your system.

## Troubleshooting

Settings, **Troubleshooting**: preview the first-launch screen, show the video
error, the dangerous-site warning or the "page stopped" screen, run first-launch
setup again, restart, or **reset Sparrow completely** (deletes its settings,
logins, bookmarks, lists and video helper after confirmation; Downloads are
kept).
