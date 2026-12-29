#!/bin/bash
# Fetches the build and test tools without root and unpacks them in ~/.cache, so that they
# survive a restart. Safe to run again; it does nothing if they are already there.
#   tests/build-env.sh            then:   . ~/.cache/sparrow-dev/env.sh && make
set -e
D="${SPARROW_DEV:-$HOME/.cache/sparrow-dev}"
if [ ! -f "$D/ready" ]; then
    rm -rf "$D"; mkdir -p "$D/debs" "$D/root"
    want="libwebkit2gtk-4.1-dev pkgconf shared-mime-info xvfb xdotool"
    pk=$( { apt-get install --simulate --no-install-recommends $want | awk '/^Inst/{print $2}'
            echo shared-mime-info; echo libxdo3; echo xdotool; echo xvfb; } | sort -u )
    (cd "$D/debs" && apt-get download $pk)
    for f in "$D"/debs/*.deb; do dpkg-deb -x "$f" "$D/root"; done
    touch "$D/ready"
fi
# library links that point at files this computer already has installed: link to the major
# version (libfoo.so.0), which stays when the system updates the library. Run every time, so an
# update that removed the old file is repaired.
python3 -I - "$D/root" <<'PY'
import os, re, sys
root = sys.argv[1]
for d, _, files in os.walk(root + '/usr/lib'):
    for f in files:
        p = os.path.join(d, f)
        if os.path.islink(p) and not os.path.exists(p):
            target = os.readlink(p)
            folder = os.path.join(d[len(root):], os.path.dirname(target))   # absolute stays absolute
            name = os.path.basename(target)
            m = re.match(r'(.*\.so\.\d+)', name)
            for t in ([m.group(1)] if m else []) + [name]:
                there = os.path.normpath(os.path.join(folder, t))
                if os.path.exists(there):
                    os.unlink(p); os.symlink(there, p); break
PY
cat > "$D/env.sh" <<END
R=$D/root
export PATH=\$R/usr/bin:\$PATH LD_LIBRARY_PATH=\$R/usr/lib/x86_64-linux-gnu
export PKG_CONFIG_LIBDIR=\$R/usr/lib/x86_64-linux-gnu/pkgconfig:\$R/usr/share/pkgconfig:\$R/usr/lib/pkgconfig
export PKG_CONFIG_SYSROOT_DIR=\$R
END
echo "ready: . $D/env.sh"
