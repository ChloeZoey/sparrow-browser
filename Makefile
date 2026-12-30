# Build:   Debian: sudo apt install build-essential pkg-config libwebkit2gtk-4.1-dev
#          Fedora: sudo dnf install gcc make pkgconf-pkg-config webkit2gtk4.1-devel
#          then:   make && sudo make install
PREFIX  ?= /usr/local
CFLAGS  ?= -Os -ffunction-sections -fdata-sections
PKGS     = webkit2gtk-4.1
# Guards that turn many memory mistakes into a clean stop; said here because not every
# system's compiler has them on by itself.  make HARDEN= HARDENLD= leaves them out.
HARDEN   = -fstack-protector-strong -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2
HARDENLD = -Wl,-z,relro -Wl,-z,now
WARN     = -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers

all: sparrow ext/sparrow-images.so filters/ads-0.json filters/clean.rules

# Block lists to ship with the program. Without network the build still works;
# Sparrow then downloads the lists at its first start.
filters/ads-0.json:
	-python3 tools/make-filters.py -o filters

# Rules for removing tracking parts from addresses (best effort, as above)
filters/clean.rules:
	-python3 tools/make-filters.py --clean-only filters

# Scripts as C strings, so the program needs no data files for them
portal.h: portal/sites.tsv portal/apps.tsv portal/lighter.tsv tools/make-portal.py
	python3 tools/make-portal.py > $@

%.js.h: %.js
	sed -e '/^ *\/\//d' -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e 's/.*/"&\\n"/' $< > $@

ext/sparrow-images.so: images-ext.c clean.h https.h
	mkdir -p ext
	$(CC) $(CFLAGS) $(HARDEN) $(WARN) $(CPPFLAGS) -shared -fPIC \
		$$(pkg-config --cflags webkit2gtk-web-extension-4.1) $< -o $@ \
		$(HARDENLD) $(LDFLAGS) $$(pkg-config --libs webkit2gtk-web-extension-4.1)

sparrow: sparrow.c images.js.h dark.js.h autoscroll.js.h youtube.js.h prefetch.js.h icon.js.h portal.h lighter.h bangs.h optimize.h speedups.h bookmarks.h userdata.h newer.h graphics.h clean.h system-check.h deps.h benchmark.h benchmark-ui.h menus.h errors.h perf.h pause.h site-icon.h downloads.h storage.h art.h https.h doh.h updater.h
	$(CC) $(CFLAGS) $(HARDEN) -fPIE -pie $(WARN) $(CPPFLAGS) $$(pkg-config --cflags $(PKGS)) $< -o $@ \
		$(HARDENLD) -Wl,--gc-sections -Wl,--as-needed $(LDFLAGS) $$(pkg-config --libs $(PKGS)) -lm

filters:
	python3 tools/make-filters.py -o filters

install: all install-files

# only copies what is there: the testers' package installs a program already compiled
install-files:
	install -Dm644 ext/sparrow-images.so "$(DESTDIR)$(PREFIX)"/lib/sparrow/sparrow-images.so
	install -Dm755 sparrow "$(DESTDIR)$(PREFIX)"/bin/sparrow-bin
	# the launcher checks for the libraries the program cannot start without
	sed 's|@BIN@|$(PREFIX)/bin/sparrow-bin|' tools/sparrow-launcher.sh > sparrow-launcher
	install -Dm755 sparrow-launcher "$(DESTDIR)$(PREFIX)"/bin/sparrow
	rm -f sparrow-launcher
	if [ -f filters/ads-0.json ]; then \
		rm -f "$(DESTDIR)$(PREFIX)"/share/sparrow/filters/*.json; \
		install -Dm644 -t "$(DESTDIR)$(PREFIX)"/share/sparrow/filters filters/*.json; fi
	if [ -f filters/clean.rules ]; then \
		install -Dm644 -t "$(DESTDIR)$(PREFIX)"/share/sparrow/filters filters/clean.rules; fi
	install -Dm644 tools/make-filters.py "$(DESTDIR)$(PREFIX)"/share/sparrow/make-filters.py
	install -Dm644 tools/get-ytdlp.py "$(DESTDIR)$(PREFIX)"/share/sparrow/get-ytdlp.py
	install -Dm644 tools/userdata.py "$(DESTDIR)$(PREFIX)"/share/sparrow/userdata.py
	install -Dm644 tools/update-sparrow.py "$(DESTDIR)$(PREFIX)"/share/sparrow/update-sparrow.py
	# which version is installed: read by that program and by a Sparrow that is still running
	sed -n 's/^#define SPARROW_VERSION "\(.*\)"/\1/p' sparrow.c > sparrow-version
	install -Dm644 sparrow-version "$(DESTDIR)$(PREFIX)"/share/sparrow/version
	rm -f sparrow-version
	install -Dm644 -t "$(DESTDIR)$(PREFIX)"/share/sparrow/light light/*
	# named after the application ID, which Wayland shells (Phosh, Plasma) match it by
	install -Dm644 sparrow.desktop "$(DESTDIR)$(PREFIX)"/share/applications/io.github.ChloeZoey.SparrowBrowser.desktop
	# the earlier names
	rm -f "$(DESTDIR)$(PREFIX)"/share/applications/sparrow.desktop \
		"$(DESTDIR)$(PREFIX)"/share/applications/org.sparrow.Browser.desktop \
		"$(DESTDIR)$(PREFIX)"/share/icons/hicolor/*/apps/org.sparrow.Browser.*
	for f in icons/hicolor/*/apps/io.github.ChloeZoey.SparrowBrowser.*; do \
		install -Dm644 $$f "$(DESTDIR)$(PREFIX)"/share/$$f; done
	-test -n "$(DESTDIR)" || gtk-update-icon-cache -q -t -f "$(PREFIX)"/share/icons/hicolor

uninstall:
	rm -rf "$(DESTDIR)$(PREFIX)"/bin/sparrow "$(DESTDIR)$(PREFIX)"/bin/sparrow-bin \
		"$(DESTDIR)$(PREFIX)"/share/sparrow \
		"$(DESTDIR)$(PREFIX)"/share/applications/sparrow.desktop \
		"$(DESTDIR)$(PREFIX)"/share/applications/org.sparrow.Browser.desktop \
		"$(DESTDIR)$(PREFIX)"/share/applications/io.github.ChloeZoey.SparrowBrowser.desktop \
		"$(DESTDIR)$(PREFIX)"/lib/sparrow \
		"$(DESTDIR)$(PREFIX)"/share/icons/hicolor/*/apps/org.sparrow.Browser.* \
		"$(DESTDIR)$(PREFIX)"/share/icons/hicolor/*/apps/io.github.ChloeZoey.SparrowBrowser.*
	-test -n "$(DESTDIR)" || gtk-update-icon-cache -q -t -f "$(PREFIX)"/share/icons/hicolor

clean:
	rm -rf sparrow images.js.h dark.js.h autoscroll.js.h youtube.js.h prefetch.js.h icon.js.h ext

.PHONY: all filters install install-files uninstall clean
