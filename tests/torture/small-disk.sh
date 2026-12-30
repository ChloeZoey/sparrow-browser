#!/bin/bash
# Makes the disk of a small emulated computer: Debian 12 with only what Sparrow needs, a light
# window manager (Openbox) and Sparrow from release/prebuilt. No root needed. See small.sh.
#   small-disk.sh [amd64|i386]        (about 200 MB of downloads, 2 GB in ~/.cache/sparrow-vm)
set -e
ARCH=${1:-amd64}; case $ARCH in amd64) T=x86_64-linux-gnu;; i386) T=i386-linux-gnu;; *) exit 1;; esac
PROJ=${PROJ:-$(cd "$(dirname "$0")/../.." && pwd)}; D=${VM_DIR:-$HOME/.cache/sparrow-vm}; B=$D/$ARCH; S=$B/root
KEY=/usr/share/keyrings/debian-archive-keyring.gpg; mkdir -p "$D/debs"
if [ ! -x "$D/qemu/usr/bin/qemu-system-x86_64" ]; then
    (cd "$D/debs" && apt-get download $(apt-get install --simulate --no-install-recommends qemu-system-x86 qemu-utils |
        awk '/^Inst/{print $2}') busybox-static && for f in *.deb; do dpkg-deb -x "$f" "$D/qemu"; done)
fi
if [ ! -f "$B/unpacked" ]; then
    rm -rf "$B"; mkdir -p "$B/lists/partial" "$B/archives/partial" "$B/etc/parts" "$S"; : > "$B/status"
    for x in "bookworm main" "bookworm-updates main"; do echo "deb [signed-by=$KEY] http://deb.debian.org/debian $x"; done > "$B/etc/sources.list"
    echo "deb [signed-by=$KEY] http://security.debian.org/debian-security bookworm-security main" >> "$B/etc/sources.list"
    apt() { apt-get -o Dir::Etc::sourcelist="$B/etc/sources.list" -o Dir::Etc::sourceparts="$B/etc/parts" \
        -o Dir::Etc::preferences=/dev/null -o Dir::Etc::preferencesparts="$B/etc/parts" -o Dir::State="$B" \
        -o Dir::State::status="$B/status" -o Dir::State::lists="$B/lists" -o Dir::Cache="$B" \
        -o Dir::Cache::archives="$B/archives" -o APT::Architecture=$ARCH -o APT::Architectures=$ARCH "$@"; }
    apt -q update | tail -1
    list=$(apt install --simulate --no-install-recommends libwebkit2gtk-4.1-0 gstreamer1.0-plugins-base \
        gstreamer1.0-plugins-good bubblewrap xdg-dbus-proxy glib-networking ca-certificates adwaita-icon-theme \
        librsvg2-common fonts-dejavu-core shared-mime-info python3-minimal python3 xvfb xkb-data x11-xkb-utils openbox xdotool dbus \
        bash coreutils grep sed mawk procps util-linux libc-bin | awk '/^Inst/{print $2}')
    (cd "$B/archives" && apt -q download $list | tail -1)
    for d in lib lib64 lib32 bin sbin; do mkdir -p "$S/usr/$d"; ln -s "usr/$d" "$S/$d"; done
    for f in "$B"/archives/*.deb; do dpkg-deb --fsys-tarfile "$f" | tar -x --keep-directory-symlink --no-same-owner -C "$S"; done
    echo "$list" | wc -l; rm -rf "$B/archives" "$B/lists"; touch "$B/unpacked"
fi
# what the packages' own scripts would do
ln -sfn dash "$S/usr/bin/sh"; [ -e "$S/usr/bin/dash" ] || ln -sfn bash "$S/usr/bin/sh"
mkdir -p "$S"/{proc,sys,dev,run,tmp,share,home/u,etc/ssl/certs,mods}; [ -e "$S/usr/bin/awk" ] || ln -s mawk "$S/usr/bin/awk"
printf 'root:x:0:0:root:/root:/bin/bash\nu:x:1000:1000::/home/u:/bin/bash\nmessagebus:x:100:100::/:/bin/false\n' > "$S/etc/passwd"
printf 'root:x:0:\nu:x:1000:\nmessagebus:x:100:\n' > "$S/etc/group"
printf 'nameserver 10.0.2.3\n' > "$S/etc/resolv.conf"; printf '127.0.0.1 localhost small\n' > "$S/etc/hosts"
printf 'hosts: files dns\npasswd: files\ngroup: files\n' > "$S/etc/nsswitch.conf"; echo small > "$S/etc/hostname"
echo 0123456789abcdef0123456789abcdef > "$S/etc/machine-id"
find "$S/usr/share/ca-certificates" -name '*.crt' -exec cat {} + > "$S/etc/ssl/certs/ca-certificates.crt"
bwrap --unshare-user --uid 0 --gid 0 --bind "$S" / --dev /dev --proc /proc --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin sh -c "
    ldconfig; update-mime-database /usr/share/mime; glib-compile-schemas /usr/share/glib-2.0/schemas 2>/dev/null ||
        /usr/lib/$T/glib-2.0/glib-compile-schemas /usr/share/glib-2.0/schemas
    /usr/lib/$T/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders --update-cache
    /usr/lib/$T/libgtk-3-0/gtk-query-immodules-3.0 --update-cache 2>/dev/null; gtk-update-icon-cache -q /usr/share/icons/Adwaita 2>/dev/null
    gio-querymodules /usr/lib/$T/gio/modules 2>/dev/null || /usr/lib/$T/glib-2.0/gio-querymodules /usr/lib/$T/gio/modules; fc-cache -s"
# the kernel of this computer, and a small first stage
V=${KERNEL:-$(uname -r)}; I=$B/first; rm -rf "$I"; mkdir -p "$I"/{bin,m,proc,sys,dev,new}
cp "$D/qemu/usr/bin/busybox" "$I/bin/"; ln -sf busybox "$I/bin/sh"
mods() { for m in "$@"; do /sbin/modprobe -S "$V" --show-depends "$m" 2>/dev/null | awk '/^insmod/{print $2}'; done | awk '!s[$0]++'; }
put() { local to=$1 n=${3:-10}; for k in $2; do f=$(basename "$k"); case $k in *.xz) xz -dc "$k" > "$to/$n-${f%.xz}";; *) cp "$k" "$to/$n-$f";; esac; n=$((n+1)); done; }
put "$I/m" "$(mods virtio_pci virtio_blk ext4 virtio_net 9pnet_virtio 9p virtio_rng)"
rm -f "$S"/mods/*; put "$S/mods" "$(mods lz4 lz4_compress lzo_rle zstd zram fuse)"
cat > "$I/init" <<'X'
#!/bin/sh
B=/bin/busybox; $B mount -t proc p /proc; $B mount -t sysfs s /sys; $B mount -t devtmpfs d /dev
for m in /m/*; do $B insmod $m 2>/dev/null; done
for i in 1 2 3 4 5 6 7 8 9; do [ -b /dev/vda ] && break; $B sleep 1; done
$B mount -t ext4 -o noatime /dev/vda /new; $B mkdir -p /new/share; $B mount -t 9p -o trans=virtio,version=9p2000.L share /new/share
$B ifconfig lo up; $B ifconfig eth0 10.0.2.15 netmask 255.255.255.0 up; $B route add default gw 10.0.2.2
for d in proc sys dev; do $B mount --move /$d /new/$d; done
exec $B switch_root /new /bin/bash /share/boot.sh
X
chmod +x "$I/init"; (cd "$I" && find . | cpio -o -H newc --quiet | gzip -1 > "$B/initrd"); cp "/boot/vmlinuz-$V" "$B/vmlinuz"
rm -rf "$S/opt/sparrow"; mkdir -p "$S/opt/sparrow"
case $ARCH in amd64) cp -r "$PROJ"/release/prebuilt/{sparrow,ext} "$S/opt/sparrow/";; *) cp -r "$B"/build/{sparrow,ext} "$S/opt/sparrow/" 2>/dev/null || echo "no program for $ARCH yet";; esac
cp -r "$PROJ"/{filters,tools,icons} "$S/opt/sparrow/"
[ -d "$B/home" ] && { rm -rf "$S/home/u"; cp -r "$B/home" "$S/home/u"; }      # a prepared profile (small.sh prepare)
rm -f "$B/disk.img"; truncate -s 3G "$B/disk.img"; /sbin/mke2fs -q -t ext4 -O ^has_journal -E root_owner=0:0 -d "$S" "$B/disk.img"
echo "disk ready: $B/disk.img ($(du -m "$B/disk.img" | cut -f1) MB)"
