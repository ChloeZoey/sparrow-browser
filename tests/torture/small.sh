#!/bin/bash
# Sparrow on a whole small computer (QEMU, Debian 12, one Core 2 processor), to see how little memory
# is enough: everything counts here, the system and the engine's files too, as on a real one.
#   small.sh prepare             once, after small-disk.sh: prepares the block lists on its disk
#   small.sh MEMORY NAME FILE    starts it with MEMORY MB and runs FILE there (see small-guest.sh)
# SWAP=none|zram|disk, ARCH=i386, SLOWDISK=1 (an old hard disk: 120 accesses, 40 MB a second), SCREEN=800x600,
# NEW=folder (with sparrow and ext: used in place of the program on its disk), LIMIT=seconds, KEEP=1 (changes on the disk stay). Results: ~/.cache/sparrow-vm/runs/NAME/
T=$(cd "$(dirname "$0")" && pwd); D=${VM_DIR:-$HOME/.cache/sparrow-vm}; B=$D/${ARCH:-amd64}; mb=$1; n=$2; f=$3
[ "$1" = prepare ] && { mb=1500; n=prepare; f=$T/small-prepare.sh; KEEP=1; }
R=$D/runs/$n; rm -rf "$R"; mkdir -p "$R"; cp "$T/small-guest.sh" "$R/boot.sh"; cp "$f" "$R/do.sh"; cp "$D/qemu/usr/bin/busybox" "$R/"
[ -n "$NEW" ] && mkdir "$R/new" && cp -r "$NEW"/{sparrow,ext} "$R/new/"
printf 'PAGES=%q MAXWAIT=%q MAXQUIET=%q PREP=%q ' "$PAGES" "$MAXWAIT" "$MAXQUIET" "$PREP" > "$R/settings"; printf 'SWAP=%q SCREEN=%q VARS=%q ARGS=%q MB=%q\n' "${SWAP:-none}" "${SCREEN:-1024x768}" "$VARS" "$ARGS" "$mb" >> "$R/settings"
rm -f "$R/swap.img"; [ "$SWAP" = disk ] && truncate -s 1G "$R/swap.img"
slow=; [ -n "$SLOWDISK" ] && slow=,throttling.iops-total=120,throttling.bps-total=40000000
Q=$D/qemu/usr; export LD_LIBRARY_PATH=$Q/lib/x86_64-linux-gnu
timeout "${LIMIT:-900}" "$Q/bin/qemu-system-x86_64" -L "$Q/share/qemu" -L "$Q/share/seabios" -machine pc -accel tcg,thread=multi,tb-size=256 \
    -cpu ${CPU:-core2duo} -smp ${CORES:-1} -m "${mb}M" -display none -monitor none -serial "file:$R/console" -no-reboot \
    -kernel "$B/vmlinuz" -initrd "$B/initrd" -append "console=ttyS0 quiet mitigations=off panic=5" \
    $([ -z "$KEEP" ] && echo -snapshot) -drive "file=$B/disk.img,format=raw,if=virtio,cache=writeback$slow" \
    $([ "$SWAP" = disk ] && echo "-drive file=$R/swap.img,format=raw,if=virtio,cache=writeback$slow") \
    -netdev user,id=n -device virtio-net-pci,netdev=n,romfile= -device virtio-rng-pci \
    -virtfs "local,path=$R,mount_tag=share,security_model=none" 2> "$R/qemu.err"
e=$?; rm -f "$R/swap.img"; for x in "$R"/*.xwd; do [ -f "$x" ] && ffmpeg -loglevel error -y -i "$x" "${x%.xwd}.png" && rm "$x"; done
cat "$R/out" 2>/dev/null; [ $e = 0 ] || echo "computer ended with code $e (124: time was up)"
