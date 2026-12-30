# Sparrow tests

Everything here is kept with the project, so a restart does not lose it.

Runs work in `~/.cache/sparrow-test-runs` (not `/tmp`, which they once filled), remove their
profiles when done, and replace the previous run of the same kind.

## After a restart
Nothing to do by hand. To build:

    tests/build-env.sh && . ~/.cache/sparrow-dev/env.sh && make

The build and test tools are unpacked (no root) in `~/.cache/sparrow-dev`. If that folder is
deleted, `build-env.sh` fetches it again.

## Regression suite
    tests/run-regression.sh              # all of them, about 25 minutes
    tests/run-regression.sh t1 t2        # some of them

Runs on its own virtual screen with throwaway profiles. Needs ports 8765 and 8770, and the
network for a few tests (a bad certificate, YouTube). The result is `regression-output.txt` in
the work folder it names. The tests print what happened rather than pass or fail: compare with
`regression/reference-output.txt`, the last complete run printed in full, from before several
later features (the `i2` section was added on 2026-12-03). Memory figures, process numbers and live web pages differ between runs.

The `s` tests are about security and faults found in reviews; `s12` to `s22` cover disguised names,
typed files, error kinds, uploads, what mpv is started with, block lists that were interrupted
or cut short, a damaged cookie file, moving site data to another profile, being ended by
the system, popups, pages being printed, where windows open (also with large
text), the buttons of "How Sparrow is running", starts under bad conditions (damaged files, no home
folder, a Sparrow that hangs), what a page may do with one click, pausing a page when memory runs out, and sites' icons.

These scripts were recovered from the work logs after a restart deleted the originals.
Newer features (most of the bookmarks window, data export and import, graphics settings, the built-in
test's window) have no test here.

**Differences from the reference that are expected** (checked 2026-12-03, same on Debian 12):

- titles of live YouTube pages and videos, memory figures, process numbers and CPU lines
- `i1`: `logo.svg` listed once where the reference lists it twice (cause not looked into)
- `t7`: "compiled annoy sets" with the option off depends on what is already in the shared cache
- `s19` to `s22`: not in the reference yet, so every line shows. In `s19` Sparrow is killed on purpose, and a page
  process may then print CRITICAL lines (`process:2`). With `ON=` every start has a system of its own: a note is
  left (1), and the second start knows nothing of the first
- `s16` run without `t4` before it meets the first start's preparation: its first two lines differ
- `t1`, `t2` need the network for "blocker on"
- `sf3`: one line is worded differently
- pages that cannot be opened are titled "Can't open page" (error pages came later)
- `s12` with ON=debian12 or alpine: "load error 3" (offline) where the network is cut off; the
  reference has 0 (no such name), from a system whose network manager could be asked
- `s8` lists the page processes of other test runs going on at the same time
- `t1`: expired.badssl.com refuses some connections by itself ("Can't open page")
- `yt2`: the tracking part `&feature=youtu.be` is removed from the address (address cleaning)

Anything else is worth a look. A difference can be a fault in these recovered scripts: the
first recovery lost a shared cache setting, two input files and five edits that answer prompts.

## Debian 12 and the testers' zip
    ON=debian12 tests/run-regression.sh     the suite, on release/prebuilt and Debian 12's libraries
    tests/package.sh                        the zip: install.sh and a start on Debian 12
    ON=debian12 tests/run-regression.sh windows   opens Settings and the other windows
    SCREEN=800x600 tests/run-regression.sh settings   every settings page on a small screen, and
                                            searches (DARK=1 for dark mode, PAGES="0 2" for some)

Both need `release/make-zip.py` (or `build-prebuilt.sh`) run first, or they test an old program.

## Torture tests
    tests/torture/pages.sh [group...]       about 190 hostile pages and broken servers
    tests/torture/broken.sh [part]          damaged files, full disks, killed processes, odd systems
    tests/torture/fuzz.sh [seconds]         random input for everything that reads text from outside
    tests/torture/monkey.sh SECONDS SEED    random clicking and typing in Sparrow's own windows
    tests/torture/endure.sh                 long use: memory, processor, disk writes over hours of tabs
    tests/torture/small.sh MB NAME SCRIPT   a whole small computer (QEMU, no hardware help needed)

Each runs in a cage (`cage.sh`, bubblewrap): an empty home in memory, a read-only system, no network,
no way to your own profile or screen, a limit on memory. Nothing is asserted: read what they print.
`build.sh` makes a version with the compiler's memory checks; use it with `BIN=`. Copy the program somewhere
else first if you go on building. The small computer needs `small-disk.sh` once (200 MB of downloads)
and `small.sh prepare`; it is about 27 times slower than the computer it runs on, so compare its times
only with its own run at 1024 MB.

## Graphics card
    tests/gpu/run.sh check | bench | start

Opens windows on the real screen. See the notes at the top of `run.sh`.

## New tests
Put them here, not in `/tmp` or a scratch folder.

## Missing dependencies and the launcher
    tests/deps/run.sh
    tests/update/helper.sh                  downloading and installing a new version: damaged, forged and hostile answers
    tests/update/window.sh [part...]        its bar, from the reminder to the restarted new version (parts: parts.sh)

About a minute, on a virtual screen, against pretend Debian, Fedora and postmarketOS systems with a pretend
password prompt: it installs nothing. Prints the commands that would have run.

## Icon sizes
    tests/icons.sh                 # with KDE's Breeze icons
    THEME=Adwaita tests/icons.sh

Takes pictures of the toolbar, menus and site settings on a virtual screen; look at them.

## Speed and memory
    tests/perf.sh [program]                 start-up time, memory and processor time, per page
    NET=1 RUNS=5 tests/perf.sh              ... also on Wikipedia, BBC News and lite.cnn.com
    EXTRA_CONFIG=$'[memory]\nsystem-allocator=true' tests/perf.sh    with a setting changed
    LIMIT=512M tests/memlimit.sh            real sites under a hard memory limit, no swap

`perf.sh` prints medians of several starts; compare two programs (or a program with and
without `--no-tuning`) in the same session, since the machine's load moves every figure. Its
work folders stay in `~/.cache/sparrow-test-runs/perf.*`: delete them when done. `memlimit.sh`
needs a systemd user session (it runs the browser in a scope with `MemoryMax`).

## About page
    tests/run-regression.sh about           sparrow:about typed, from Settings, and refused to
                                            a web page's link (with a control link that works)
    SCREEN=360x720 DARK=1 tests/run-regression.sh about     phone size, dark mode

## Phones (the compact layout)
    SCREEN=360x720 tests/run-regression.sh phone
    SCREEN=720x1440 GDK_SCALE=2 tests/run-regression.sh phone     a phone at scale 2

Bottom bar, tab list, long press on Back, the menu, settings (list, page, search, Escape) and
the other windows on a phone-sized screen. "too wide" or "too tall" lines name a window that
does not fit; look at the `p-*.png` pictures. No window manager runs, so keys are sent to a
window by name. Touch itself is not tested: the long press is a held mouse button.

## Alpine and postmarketOS
    tests/alpine-env.sh                     makes an Alpine 3.25 root (no root needed) in
                                            ~/.cache/sparrow-alpine; ALPINE=v3.24 for the older one
    tests/alpine-env.sh build               builds Sparrow there, on musl
    ON=alpine tests/run-regression.sh       the suite, running that program on Alpine's libraries
    tests/alpine-env.sh run sh -c '...'     anything else inside it (the project is at /src)
    tests/wayland.sh                        Sparrow and mpv under phoc (Phosh's compositor),
                                            headless at 720x1440, scale 2; pictures with grim
    ALPINE_ARCH=aarch64 tests/alpine-env.sh && tests/alpine-env.sh cross
                                            compiles and links for ARM (nothing ARM is run)

Only the browser runs on Alpine; the test tools (xdotool, the test servers) stay on this
system. The program runs without its sandbox there, as with `ON=debian12`. Each root takes
about 1.3 GB in `~/.cache/sparrow-alpine`; delete a folder there to start it afresh.
