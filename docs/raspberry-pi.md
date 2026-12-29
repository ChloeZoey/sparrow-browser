# Raspberry Pi and other ARM boards

[Back to the README](../README.md)

Sparrow runs on 64-bit ARM systems. In the unpacked folder of the
[release](https://github.com/ChloeZoey/sparrow-browser/releases):

    sh install.sh

On Raspberry Pi OS, Debian and their relatives (version 12 or newer, 64-bit) this installs a
ready-made program. Anywhere else, or with `sh install.sh --build`, it is compiled on the board,
which needs about 210 MB of free memory and some minutes.

## Which system to choose

**Use a 64-bit system if the board can run one:** Raspberry Pi 3, 4, 5, 400, 500 and Zero 2 W.

32-bit Raspberry Pi OS also works, but its web engine is old: in December 2026 it came with
WebKitGTK 2.48.0, from early 2025, while the 64-bit one had 2.54.5 with Debian's security
updates. Pages can use holes in it that were closed elsewhere long ago. Sparrow says so in
**Settings, This computer**. A Raspberry Pi 1, 2 (its first version) or Zero (not Zero 2) can only
run 32-bit systems; do not use Sparrow for banking or unknown sites there. Sparrow has not been
tried on their older processors, and will be very slow on them if it runs.

## Memory

| Memory | What to expect |
| --- | --- |
| 512 MB (Zero 2 W, 3A+) | one page at a time, simple view for heavy sites; use Raspberry Pi OS Lite with a light desktop |
| 1 GB (3B, 3B+, some 4 and 5) | one or two pages |
| 2 GB and more | several tabs |

Raspberry Pi OS sets up compressed swap (zram) by itself, so there is nothing to add.

## Video

Videos open in `mpv`, decoded by the processor. **Settings, Video, Use this board's video
decoder** tries the H.264 decoder of boards such as the Raspberry Pi 3 and 4 instead. It is off
by default and only shown on boards: Sparrow's author has not tried it on one, and others report
that it works with some versions of `mpv` and crashes with others. Without such a decoder `mpv`
goes back to the processor by itself.

Leave **Settings, Speed and memory, graphics card** off unless you test it: on the Raspberry Pi 4
the web engine has [crashed in the graphics driver](https://bugs.launchpad.net/bugs/2062146) of some
systems. Sparrow draws pages with the processor by default, which avoids that.

The quality Sparrow suggests is a guess from the memory and the processor's speed: 360p on a
Raspberry Pi 3 with 1 GB, 480p on a 4, 720p on a 5 with 4 GB. Change it in **Settings, Video**.

## What was tested

In December 2026, with Raspberry Pi OS 13 in an emulated ARM computer (QEMU), not on a real board:

| System | Memory | Result |
| --- | --- | --- |
| 64-bit | 1 GB | installs, both compiled there and ready-made; pages, block lists, scripts and the sandbox work, on X11 and under labwc (the desktop of Raspberry Pi OS, Wayland) |
| 64-bit, 16 KB memory pages as on a Raspberry Pi 5 | 1 GB | the same pages work |
| 32-bit | 512 MB | installs (compiled there); the same pages work, one at a time, with the compressed swap Raspberry Pi OS sets up itself; Sparrow warns about the old web engine (Settings, This computer) |

Memory of Sparrow and its helpers together, one tab, after loading had finished:

| Page | 64-bit, 1 GB | 32-bit, 512 MB |
| --- | --- | --- |
| a very simple page | 141 MB | 163 MB |
| a long Wikipedia article | 259 MB | 252 MB |

An emulated computer says nothing about speed. The boards' graphics, video playing, sound and
touch screens were not tested, and neither were the systems made for other boards.

Reports from real boards are welcome: say which board, and copy the lines under "Running on"
from the **About** page (`sparrow:about`).
