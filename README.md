<h1 align="center">freebsd-rpi-audio</h1>

<p align="center">On-board sound for Raspberry Pi under FreeBSD, through the VideoCore firmware. <b>Sound on the Pi 4 jack works; not yet tested on the Zero 2 W.</b></p>

<p align="center">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 4 Model B, 3 Model B and Zero 2 W" src="https://img.shields.io/badge/Raspberry%20Pi-4%20B%20%C2%B7%203%20B%20%C2%B7%20Zero%202%20W-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Status: first sound on Pi 4" src="https://img.shields.io/badge/status-first%20sound%20on%20Pi%204-9A6700?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

A Raspberry Pi 4 Model B or Zero 2 W running FreeBSD 15.1 GENERIC has no sound device: `/dev/sndstat` is empty. The sources for one are in the FreeBSD tree (the VCHIQ transport to the VideoCore firmware and an audio driver on top of it), but GENERIC for arm64 does not include them and FreeBSD ships no module for them.

This repository is to make that code loadable on stock GENERIC, with no kernel rebuild, find out what it does on the two boards, and carry the fixes it needs as patches for FreeBSD.

## State

The in-tree VCHIQ code was written for 32-bit arm and does not build on arm64. The patches in [patches/](patches/) port it and fix it, applied in order:

- **0001**: shared-memory structures without pointers, 32-bit pagelists, arm64 barriers and cache maintenance, safe attach order.
- **0002**: audio messages with the 20-byte layout the firmware expects.
- **0003**: `vchiq` refuses to unload (the firmware keeps its memory; a reboot removes it); `bcm2835_audio` unloads cleanly, also when its start failed half way or a signal interrupts the close; the shim service and the vchiq instance are freed after an interrupted close or shutdown, and the service handle is published only once the open succeeded.
- **0004**: bulk transfers through busdma below 1 GiB; aborted bulks release their pages; `hw.vchiq.bulk_debug` (default 0) prints the pagelist of every bulk before it is queued and the firmware's count when it ends, and at 2 checks where a receive's data went and poisons its fragment buffer (test only); `hw.vchiq.bulk_alias` (test only, default -1) sets the top two bits of the bulk data bus addresses; `hw.vchiq.bulk_lowaddr` (test-only loader tunable, default `0x3fffffff`) lowers the limit of the bulk data tag so that bounce pages stay low; `hw.vchiq.bulk_floor` (test only, default 0) puts the data and the pagelist of every bulk in pages above a given address, and `hw.vchiq.bulk_floor_uncached` (test only, default 0) maps that data block uncached; `hw.vchiq.bulk_debug` 3 (test only) sends every transmit with page entries into a probe block whose words hold their own physical address and prints which address the firmware read, from the echo and from a search of RAM for its bytes (`hw.vchiq.bulk_probe_floor`, `_size`, `_page`, `_count`, and `_form` for the form of the entries); the page entries of every bulk take the form the firmware reads, chosen by the compatible string of the device tree node (`hw.vchiq.bulk_form`, test only, default -1, replaces it); `hw.vchiq.firmware_memory` (read-only) shows the ARM and VideoCore memory ranges the firmware reports.

With them both modules build with `-Werror` for arm64 and armv7 and play sound on the Pi 4. There `bcm2835_audio` passed 20 of 20 unload and load cycles and 5 of 5 unloads during playback, and `vchiq` refused all 6 unload attempts. The bulk transfers of 0004 are not used by the audio driver; `tools/bulk-test` exercises them: on the Zero 2 W the quick and full profiles pass, on the Pi 4 the build before the boundary fix hung the firmware at the first transfers, and the build with it hung at the first bulk after the probe passed. With the bounce pages kept low (`hw.vchiq.bulk_lowaddr=0x31dfffff`) transmits pass 4 of 4 there, but every receive returns wrong data: the firmware does not write the receive buffer, and the partial lines it writes into the fragment buffer are zeros, so the data it echoes were never read from the transmit page. With every page between 16 MiB and 768 MiB (`hw.vchiq.bulk_floor` with `hw.vchiq.bulk_lowaddr=0x2fffffff`) the firmware keeps running and the echo still fails, 0 of 12: what comes back is other memory contents that depend on the transmit page, never the data sent, and the same with the data block mapped uncached (0 of 8), so the data cache is not the cause; a run with the floor at 256 MiB ended in a reset of the board, and a search of RAM for the echoed bytes shows the firmware of this board reading other addresses than the page entry names (entry `0x8001000` read `0x10000`, entry `0x10000000` read `0x100000000`), (the review and the measurements are in `docs/background.md`). The cause was the form of the page entries: the Pi 4 firmware reads the page number shifted left by 8, and since the driver writes that form for `brcm,bcm2711-vchiq` the quick and full profiles pass on the Pi 4 as well (611 of 612 cases; one receive returned old data, cause open). The second version of the 0003 audio detach is built, not yet loaded.

| Board | Sound outputs | With these modules |
| --- | --- | --- |
| Pi 4 Model B | 3.5 mm jack, HDMI | `pcm0`, a melody heard on the jack [M]; HDMI not tried |
| Pi 3 Model B | 3.5 mm jack, HDMI | `pcm0`, tone and tune played to the jack and heard by the owner, 20 of 20 reload cycles [M]; HDMI not tried |
| Pi Zero 2 W | HDMI | not tried yet; its device tree node matches the driver [M] |
| Pi 5 Model B | HDMI | out of scope: the firmware describes no VCHIQ device there and the board has no jack |

## Build and use

On the board, with the FreeBSD source tree of the running release:

```sh
make all SYSDIR=/usr/src/sys
kldload ./driver/vchiq/vchiq.ko ./driver/bcm2835_audio/bcm2835_audio.ko
sysctl dev.pcm.0.dest=1        # 0 auto, 1 headphone jack, 2 HDMI
```

Install and start at boot (as root):

```sh
make install                   # modules to /boot/modules, vchiq(4) and bcm2835_audio(4) to /usr/local/share/man
sysrc kld_list+="vchiq bcm2835_audio"
sh tools/boot-check.sh         # after the next boot, before loading anything by hand: "7 of 7 passed"
```

`make deinstall` removes what `install` put there; `DESTDIR` is honoured. Start at boot is not yet tried on a board.

Test playback (build the player first):

```sh
cc -O2 -o tools/melody tools/melody.c tools/melody-synth.c -lm
sh tools/play-test.sh -o jack   # tone, then compares the dev.pcm.0 counters
sh tools/play-test.sh -l        # tone and tune, for listening
```

Do not expect `kldunload vchiq` to work: it refuses with "Device busy" after 0003; `bcm2835_audio` can be unloaded.

Load and unload tests (as root, with both modules loaded):

```sh
sh tools/cycle-test.sh refuse                     # vchiq must refuse kldunload, -f and devctl detach
sh tools/cycle-test.sh -n 20 -o jack cycles       # unload, load, tone; 20 times
sh tools/cycle-test.sh -n 5 -o jack playing       # unload while a tone plays, then reload
sh tools/cycle-test.sh -n 100 leak                # 5 warm-up reloads (-w), then 100; malloc types, zones and wired pages must come back
```

Bulk transfers through `/dev/vchiq` (build the client from the eight `tools/bulk-test*.c` files with the `cc` line at the head of `tools/bulk-test.c`):

```sh
sh tools/bulk-test.sh probe              # does the firmware answer on the "echo" test service
sh tools/bulk-test.sh -p full -r 2 run   # sizes up to 8 MiB, unaligned offsets, data compared
sh tools/bulk-test.sh -a 5 abort         # close with a bulk pending; pages must come back
sh tools/bulk-test.sh -c 0 run           # no warm-up (default 1: the first transfer after boot grows the busdma bounce pool)
tools/bulk-test -M 64 -v -V              # client alone: print the service's messages, set the echo "verify" field
```

`make` copies the needed files out of `SYSDIR` into `driver/src` and applies `patches/*.patch` there; `SYSDIR` is not changed. Host tests: `make test` (GNU or BSD make, includes `tests/sysctl-docs-test.sh`, which compares the sysctls of the patches with `man/vchiq.4`; `all`, `install`, `deinstall` and `clean` need BSD make on the board).

## Documents

- [docs/background.md](docs/background.md): what the boards show and what the FreeBSD sources hold.
- [docs/upstream.md](docs/upstream.md): the history of this code in FreeBSD, why arm64 GENERIC lacks it, and how the patches relate to FreeBSD main.
- [docs/plan.md](docs/plan.md): steps, constraints, open questions.
- [man/](man/): `vchiq(4)` and `bcm2835_audio(4)`.
- [patches/](patches/): the changes the FreeBSD sources need, against 15.1.

## Install from the freebsd-rpi package repository

The modules of this repository are also built as the package `freebsd-rpi-audio-kmod` in the signed pkg repository of [freebsd-rpi](https://github.com/spagu/freebsd-rpi), for `FreeBSD:15:aarch64` (`kmods_<minor>` per FreeBSD minor release). On a freebsd-rpi image the repository is already configured; update the drivers, and only them, with:

```sh
freebsd-rpi-update -n    # dry run
freebsd-rpi-update       # upgrade, kldxref, names loaded modules that need a reload
```

On another system, copy `freebsd-rpi.conf` and the public key from the freebsd-rpi repository (`files/pkg/`, `files/keys/`; see docs/BUILD.md there), then `pkg install freebsd-rpi-audio-kmod`. The package kernel must match the release the modules were built for.

## Licence

BSD-2-Clause for what is written here, see [LICENSE](LICENSE). The VCHIQ sources stay in the FreeBSD tree under their own licence and are not copied into this repository.
