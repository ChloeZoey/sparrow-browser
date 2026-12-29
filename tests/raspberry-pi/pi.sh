#!/bin/bash
# Raspberry Pi OS in an emulated ARM computer (QEMU), without root. For trying the installer and
# the program; an emulated computer says nothing about speed, graphics or a board's own parts.
#
#   pi.sh setup 64|32         download and prepare (about 1 GB of downloads, 8 GB on the disk)
#   pi.sh start 64|32         start it and wait for it   (MEM=512M, PAGES=16k as on a Raspberry Pi 5)
#   pi.sh ssh   64|32 CMD     run a command on it (user tester, sudo without a password)
#   pi.sh bg    64|32 N CMD   the same for long ones: goes on by itself, output in ~/N.out there
#   pi.sh put   64|32 FILE... copy files to its home folder; "get" copies one back to here
#   pi.sh stop  64|32
#
# The Raspberry Pi's own kernels lack the drivers of QEMU's fast "virt" board, so this uses the
# files of Raspberry Pi OS with Debian's ARM kernel. (QEMU's exact raspi3b board also starts
# Raspberry Pi OS, but takes many minutes for what this does in one.)
set -e
W=${PI_DIR:-$HOME/.cache/sparrow-pi}; mkdir -p "$W"/{img,debs,k}; cmd=$1; n=${2:-64}
here=$PWD; cd "$W"; PATH=$PATH:/sbin:/usr/sbin; Q=$W/qemu/usr/bin; L=$W/qemu/usr/lib/x86_64-linux-gnu
case $n in 64) os=arm64 port=2264;; 32) os=armhf port=2232;; *) echo "64 or 32?" >&2; exit 1;; esac
O=(-q -i key -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=8)
on() { ssh "${O[@]}" -p $port tester@127.0.0.1 "$@"; }
mcopy_() { MTOOLS_SKIP_CHECK=1 "$Q/mcopy" "$@"; }

kernels() {     # Debian's newest ARM kernels, checked against the package list
    [ -f k/Packages ] || curl -fsSL https://deb.debian.org/debian/dists/trixie/main/binary-arm64/Packages.xz | xz -d > k/Packages
    for f in arm64 arm64-16k; do
        [ -d k/$f ] && continue
        read -r file sum < <(awk -v RS= -v f="$f" '$0 ~ "(^|\n)Package: linux-image-[0-9.]+[+]deb13-" f "\n" {
            match($0,/\nFilename: [^\n]*/); a=substr($0,RSTART+11,RLENGTH-11)
            match($0,/\nSHA256: [^\n]*/); print a, substr($0,RSTART+9,RLENGTH-9) }' k/Packages | sort -V | tail -1)
        curl -fsSL -o k/$f.deb "https://deb.debian.org/debian/$file"; echo "$sum  k/$f.deb" | sha256sum -c --quiet
        dpkg-deb -x k/$f.deb k/$f.part; mv k/$f.part k/$f; rm k/$f.deb
    done
}
starter() {     # Raspberry Pi OS's own first stage, with the drivers of the virt board added
    f=$1; [ -f k/initrd-$f ] && return; T=$(echo k/$f/usr/lib/modules/*); [ -d "$T" ] || T=$(echo k/$f/lib/modules/*)
    V=${T##*/}; I=k/i-$f; rm -rf $I; mkdir -p $I/conf $I/usr/lib/modules/$V; cp $T/modules.{order,builtin,builtin.modinfo} $I/usr/lib/modules/$V/
    (cd $T && find kernel/drivers/{virtio,block/virtio_blk*,net/virtio_net*,net/net_failover*,gpu/drm,input,hid,usb,char/hw_random,char/virtio*,rtc} \
        kernel/net/{core/failover*,packet} kernel/fs/{ext4,jbd2,mbcache*,fat,nls,fuse,overlayfs} kernel/lib kernel/crypto/crc32c* kernel/arch/arm64/crypto \
        -name '*.ko*' 2>/dev/null || true) | (cd $T && cpio -o -H newc --quiet 2>/dev/null || tar cf - -T -) > k/mods.$f
    (cd $I/usr/lib/modules/$V && { tar xf "$W/k/mods.$f" 2>/dev/null || cpio -id --quiet < "$W/k/mods.$f"; }); rm k/mods.$f
    depmod -b "$W/$I/usr" $V 2>/dev/null
    printf '%s\n' virtio_pci virtio_blk virtio_net virtio_gpu virtio_input virtio_rng ext4 vfat nls_cp437 nls_ascii fuse \
        af_packet evdev hid_generic usbhid xhci_pci overlay rtc_pl031 > $I/conf/modules
    python3 -I - $I k/initramfs8 k/initrd-$f <<'P'
import os, stat, sys
top, first, out = sys.argv[1:]; a = open(first, 'rb').read(); b = bytearray(a + b'\0' * (-len(a) % 512)); ino = 1
def add(name, mode, data):
    global ino; ino += 1; name = name.encode() + b'\0'
    h = b'070701' + b''.join(b'%08X' % x for x in (ino, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(name), 0)) + name
    b.extend(h + b'\0' * (-len(h) % 4) + data + b'\0' * (-len(data) % 4))
for d, dirs, files in os.walk(top):
    dirs.sort(); r = os.path.relpath(d, top)
    if r != '.': add(r, stat.S_IFDIR | 0o755, b'')
    for f in sorted(files): add(os.path.normpath(os.path.join(r, f)), stat.S_IFREG | 0o644, open(os.path.join(d, f), 'rb').read())
add('TRAILER!!!', 0, b''); open(out, 'wb').write(b)
P
    rm -rf $I
}
setup() {
    if [ ! -x $Q/qemu-system-aarch64 ]; then    # QEMU and mtools, unpacked here
        want="qemu-system-arm qemu-system-common qemu-system-data qemu-efi-aarch64 mtools"
        (cd debs && apt-get download $( { echo $want | tr ' ' '\n'; apt-cache depends --recurse --no-recommends --no-suggests --no-conflicts \
            --no-breaks --no-replaces --no-enhances $want | grep '^[a-z0-9]' | grep -v ':i386'; } | sort -u |
            while read -r p; do dpkg -s "$p" >/dev/null 2>&1 || echo "$p"; done | grep -v '^ipxe\|^seabios') ) 2>&1 | grep -v '^Get\|^Fetched\|sandboxed' || true
        for d in debs/*.deb; do dpkg-deb -x "$d" qemu; done
    fi
    [ -f key ] || ssh-keygen -q -t ed25519 -N '' -C sparrow-test -f key
    x=$(ls img/*-$os-lite.img.xz 2>/dev/null | tail -1)
    if [ -z "$x" ]; then
        u=$(curl -fsSLI -o /dev/null -w '%{url_effective}' https://downloads.raspberrypi.com/raspios_lite_${os}_latest); x=img/${u##*/}
        curl -fL --progress-bar -o "$x.part" "$u"; echo "$(curl -fsSL "$u.sha256" | cut -d' ' -f1)  $x.part" | sha256sum -c --quiet; mv "$x.part" "$x"
    fi
    xz -dc "$x" > v$n.img; read -r fs fc rs rc < <(sfdisk -d v$n.img | sed -n 's/.*start= *\([0-9]*\), size= *\([0-9]*\).*/\1 \2/p' | tr '\n' ' '; echo)
    dd if=v$n.img of=v$n.fat bs=512 skip=$fs count=$fc status=none
    dd if=v$n.img of=v$n.ext4 bs=1M iflag=skip_bytes,count_bytes skip=$((rs*512)) count=$((rc*512)) status=none; rm v$n.img
    truncate -s 12G v$n.ext4; e2fsck -fy v$n.ext4 >/dev/null 2>&1 || true; resize2fs v$n.ext4 >/dev/null 2>&1
    printf 'proc /proc proc defaults 0 0\n/dev/vdb /boot/firmware vfat defaults 0 2\n/dev/vda / ext4 defaults,noatime 0 1\n' > fstab
    debugfs -w -R 'rm /etc/fstab' v$n.ext4 2>/dev/null; debugfs -w -R 'write fstab /etc/fstab' v$n.ext4 >/dev/null 2>&1
    printf '%s\n' '#cloud-config' "hostname: pi$n" 'users:' '  - name: tester' '    groups: users,adm,sudo,video,audio,input,render' '    shell: /bin/bash' \
        '    lock_passwd: true' '    sudo: ALL=(ALL) NOPASSWD:ALL' '    ssh_authorized_keys:' "      - $(cat key.pub)" 'ssh_pwauth: false' \
        'package_update: false' 'runcmd:' '  - systemctl enable --now ssh' > user-data
    mcopy_ -n -o -i v$n.fat user-data ::user-data; rm -f v$n.ready
    [ -f k/initramfs8 ] || mcopy_ -n -i v$n.fat ::initramfs8 k/
    kernels; starter arm64; starter arm64-16k; echo "ready: $0 start $n"
}
start() {
    k=arm64${PAGES:+-$PAGES}; cpu=cortex-a72; [ "$PAGES" ] && cpu=cortex-a76      # a Pi 4's has no 16 KB pages
    on true 2>/dev/null && { echo "already running"; return; }
    export QEMU_MODULE_DIR=$L/qemu; LD_LIBRARY_PATH=$L setsid nohup $Q/qemu-system-aarch64 -L qemu/usr/share/qemu -L qemu/usr/share/seabios \
        -M virt,gic-version=2 -accel tcg,thread=multi -cpu $cpu -smp 4 -m ${MEM:-1G} -kernel k/$k/boot/vmlinuz-* -initrd k/initrd-$k \
        -append "console=ttyAMA0 root=/dev/vda rootfstype=ext4 rootwait net.ifnames=0" \
        -drive file=v$n.ext4,format=raw,if=none,id=a,cache=unsafe -device virtio-blk-pci,drive=a,romfile= \
        -drive file=v$n.fat,format=raw,if=none,id=b,cache=unsafe -device virtio-blk-pci,drive=b,romfile= \
        -netdev user,id=n,ipv6=off,hostfwd=tcp:127.0.0.1:$port-:22 -device virtio-net-pci,netdev=n,romfile= -device virtio-rng-pci,romfile= \
        -display none -serial file:v$n.log -pidfile v$n.pid </dev/null >v$n.out 2>&1 & P=$!
    for i in $(seq 60); do on true 2>/dev/null && break; kill -0 $P 2>/dev/null || break; sleep 5; done
    on true 2>/dev/null || { echo "it did not start:"; tail -n 5 v$n.out v$n.log; exit 1; }
    if [ ! -f v$n.ready ]; then     # compressed swap, as on a real board: its drivers, for the next start
        for f in arm64 arm64-16k; do T=$(echo k/$f/usr/lib/modules/*); [ -d "$T" ] || T=$(echo k/$f/lib/modules/*)
            tar cf - -C "$T" kernel/drivers/block/{zram,loop.ko.xz} kernel/lib kernel/mm 2>/dev/null |
                on "sudo mkdir -p /usr/lib/modules/${T##*/}; sudo tar xf - -C /usr/lib/modules/${T##*/}; sudo depmod ${T##*/}" || true; done
        touch v$n.ready; echo "compressed swap works from the next start on"
    fi
    on 'grep PRETTY /etc/os-release; getconf LONG_BIT; uname -r; free -m | sed -n 2,3p'
}
case $cmd in
    setup) setup;;
    start) start;;
    ssh)   shift 2; on "$@";;
    bg)    N=$3; shift 3; on "setsid nohup bash -c $(printf %q "$*; echo ended") </dev/null >~/$N.out 2>&1 &";;
    put)   shift 2; cd "$here"; O[2]=$W/key; scp "${O[@]}" -P $port "$@" tester@127.0.0.1:;;
    get)   cd "$here"; O[2]=$W/key; scp "${O[@]}" -P $port "tester@127.0.0.1:$3" .;;
    stop)  on 'sudo systemctl poweroff' || true; for i in $(seq 30); do kill -0 $(cat v$n.pid 2>/dev/null) 2>/dev/null || break; sleep 1; done;;
    *)     sed -n '2,12p' "$here/$0" 2>/dev/null || sed -n '2,12p' "$0"; exit 1;;
esac
