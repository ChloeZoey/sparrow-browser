<p align="center">
  <img src="icons/hicolor/scalable/apps/io.github.ChloeZoey.SparrowBrowser.svg" width="128" height="128" alt="Sparrow Browser icon">
</p>

# Sparrow Browser

A small web browser for old computers, for Debian, antiX and similar.

It is not a new engine. Sparrow is a thin C program on top of the distribution's
WebKitGTK, so security fixes for the engine arrive with your normal system
updates. **Keep the system updated, especially if you use it for banking.**

**This project is vibecoded:** the code was written by an AI assistant (Claude), directed and
tested by its author. It has its own test suite (`tests/`) but has had no independent review or
security audit, so read the code before relying on it for anything important.

## What it does

- **Uses little memory:** background tabs are unloaded, and the whole browser used 100-170 MB
  less than with the engine's own settings on the pages tested
  ([measurements](docs/measurements.md)).
- **Blocks ads and trackers**, warns about known phishing and malware sites, removes tracking
  parts from addresses and prefers HTTPS.
- **Simple view:** articles as plain text, YouTube as a plain list with videos played in `mpv`.
- **Private tabs, bookmarks, downloads,** and import from other browsers.
- **Fits phones:** a layout for small touch screens, and it builds on postmarketOS.

## System requirements

| | Absolute minimum | Recommended |
|---|---|---|
| **Memory** | 256 MB with compressed swap (zram) and nothing but a window manager: light sites, one at a time | 1 GB, or 2 GB with a full desktop such as GNOME or KDE |
| **Processor** | one 64-bit core: a PC from about 2006 (Core 2), or 64-bit ARM (Raspberry Pi 3) | two cores or more |
| **Disk** | 150 MB for Sparrow and its block lists, and the web engine if it is not there yet; a whole small Debian with Sparrow takes 1.2 GB | 1 GB free |
| **Screen** | 800x600, or 360x720 on a phone | 1024x768 or larger |
| **System** | Debian 12, antiX 23, or postmarketOS / Alpine, with WebKitGTK 4.1 | the same, kept up to date |

With 512 MB nearly any site opens, one at a time. With 256 MB heavy news sites and video sites do not,
and without the compressed swap ads are not blocked. The memory figures were measured on small emulated
computers, not on real old ones ([details](docs/measurements.md#how-little-memory-is-enough)). The
recommended column is an estimate from them.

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

Raspberry Pi and other ARM boards: see [Raspberry Pi and other ARM boards](docs/raspberry-pi.md).
postmarketOS and Alpine: see [Phones and postmarketOS](docs/phones.md).

Then run `sparrow`, or pick it from the menu. It also runs straight from the
build folder with `./sparrow`.

Sparrow tells you when there is a new version, and can install it for you.

Something missing, or the first start? See [Installing and first start](docs/install.md).

## Documentation

| | |
|---|---|
| [Installing and first start](docs/install.md) | missing parts, what the first start does, troubleshooting |
| [Using Sparrow](docs/using.md) | buttons, menus, keys, private tabs, downloads, bookmarks, your data |
| [Settings](docs/settings.md) | every settings page, dark mode, pictures, slow connections, `config.ini` |
| [Search and light sites](docs/search.md) | search engines, `!bangs`, light versions of busy sites |
| [Video and YouTube](docs/video.md) | playing videos in `mpv`, YouTube ads |
| [Blocking ads and dangerous sites](docs/blocking.md) | block lists, your own lists, updates |
| [Speed and memory](docs/performance.md) | what saves memory, the page cache, the graphics card, testing your computer |
| [What was measured](docs/measurements.md) | memory and speed figures, and what was tried and dropped |
| [Phones and postmarketOS](docs/phones.md) | installing on a phone, the phone layout |
| [Raspberry Pi and other ARM boards](docs/raspberry-pi.md) | which system to choose, memory, video, what was tested |
| [Security notes and limits](docs/security.md) | what Sparrow protects against, what it cannot do |

For development: [tests](tests/README.md), [QA notes](QA.md) and the [QA report](QA-REPORT.md).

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
