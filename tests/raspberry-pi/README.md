# Raspberry Pi OS in an emulated computer

`pi.sh` sets up and runs Raspberry Pi OS (Lite, 64-bit or 32-bit) in QEMU, without root; the
notes at its top list the commands. To try a release there:

    tests/raspberry-pi/pi.sh setup 64
    tests/raspberry-pi/pi.sh start 64
    tests/raspberry-pi/pi.sh put 64 release/sparrow-test-*.zip tests/raspberry-pi/try.sh
    tests/raspberry-pi/pi.sh bg 64 install 'sudo apt-get update; python3 -m zipfile -e sparrow-test-*.zip . ; cd sparrow*/ && sh install.sh'
    tests/raspberry-pi/pi.sh ssh 64 'tail -n 3 install.out'

Then on it, `try.sh` opens a page and takes a picture. Things to know:

- It is slow: the first start builds the block lists for about 7 minutes, and a long Wikipedia
  article needs about 2 minutes. Wait for the end before judging a picture or a memory figure.
- `PAGES=16k` starts it with the 16 KB memory pages of a Raspberry Pi 5.
- The desktop of Raspberry Pi OS (labwc) runs without a screen:
  `WLR_BACKENDS=headless WLR_RENDERER=pixman labwc`, and `grim` takes the picture.
- Not covered: speed, the board's graphics chip and video decoder, sound, a real screen.
