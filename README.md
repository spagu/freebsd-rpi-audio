> **This repository has moved.** The code is now in [`drivers/audio` of spagu/freebsd-rpi-drivers](https://github.com/spagu/freebsd-rpi-drivers/tree/main/drivers/audio). New work and releases happen there; this repository stays for its history.

<h1 align="center">freebsd-rpi-audio</h1>

<p align="center">On-board sound for Raspberry Pi under FreeBSD, through the VideoCore firmware. <b>Release 0.3.0: sound on the jack of the Pi 4, the Pi 3 B and (with a kernel built with the patches) the Pi 2 B. The Zero 2 W loads the modules and plays to HDMI. The jack through PWM without the firmware has a volume control and runs on the Pi 3 B and the Pi 2 B; the I2S driver runs its self-tests on four boards.</b></p>

<p align="center">
  <img alt="FreeBSD 15.1 and 15.2, arm64 and armv7" src="https://img.shields.io/badge/FreeBSD-15.1%20%C2%B7%2015.2%20%C2%B7%20arm64%20%C2%B7%20armv7-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 4 Model B, 3 Model B, 2 Model B and Zero 2 W" src="https://img.shields.io/badge/Raspberry%20Pi-4%20B%20%C2%B7%203%20B%20%C2%B7%202%20B%20%C2%B7%20Zero%202%20W-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Version 0.3.0" src="https://img.shields.io/badge/version-0.3.0-1A7F37?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

A Raspberry Pi 4 Model B or Zero 2 W running FreeBSD 15.1 GENERIC (arm64) has no sound device: `/dev/sndstat` is empty. The sources for one are in the FreeBSD tree (the VCHIQ transport to the VideoCore firmware and an audio driver on top of it), but GENERIC for arm64 does not include them and FreeBSD ships no module for them.

This repository is to make that code loadable on stock GENERIC, with no kernel rebuild, find out what it does on the boards, and carry the fixes it needs as patches for FreeBSD.

## State

The in-tree VCHIQ code was written for 32-bit arm and does not build on arm64. The patches in [patches/](patches/) port it and fix it, applied in order:

- **0001**: shared-memory structures without pointers, 32-bit pagelists, arm64 barriers and cache maintenance, safe attach order.
- **0002**: audio messages with the 20-byte layout the firmware expects.
- **0003**: `vchiq` refuses to unload (the firmware keeps its memory; a reboot removes it); `bcm2835_audio` unloads cleanly, also when its start failed half way or a signal interrupts the close; the shim service and the vchiq instance are freed after an interrupted close or shutdown, and the service handle is published only once the open succeeded.
- **0004**: bulk transfers through busdma below 1 GiB; aborted bulks release their pages; `hw.vchiq.bulk_debug` (default 0) prints the pagelist of every bulk before it is queued and the firmware's count when it ends, and at 2 checks where a receive's data went and poisons its fragment buffer (test only); `hw.vchiq.bulk_alias` (test only, default -1) sets the top two bits of the bulk data entries; `hw.vchiq.bulk_lowaddr` (test-only loader tunable, default `0x3fffffff`) lowers the limit of the bulk data tag so that bounce pages stay low; `hw.vchiq.bulk_floor` (test only, default 0) puts the data and the pagelist of every bulk in pages above a given address, and `hw.vchiq.bulk_floor_uncached` (test only, default 0) maps that data block uncached; `hw.vchiq.bulk_debug` 3 (test only) sends every transmit with page entries into a probe block whose words hold their own physical address and prints which address the firmware read, from the echo and from a search of RAM for its bytes (`hw.vchiq.bulk_probe_floor`, `_size`, `_page`, `_count`, and `_form` for the form of the entries); the page entries of every bulk take the form the firmware reads, chosen by the compatible string of the device tree node (`hw.vchiq.bulk_form`, test only, default -1, replaces it); `hw.vchiq.firmware_memory` (read-only) shows the ARM and VideoCore memory ranges the firmware reports.

With them both modules build with `-Werror` for arm64 and armv7 and play sound on the Pi 4 and the Pi 3 B. On both boards `bcm2835_audio` passes 20 of 20 unload and load cycles and 5 of 5 unloads during playback, and `vchiq` refuses all 6 unload attempts. The bulk transfers of 0004 are not used by the audio driver; `tools/bulk-test` exercises them, and its quick, full and abort profiles pass on the Pi 4, the Pi 3 B, the Zero 2 W and the Pi 2 B. The Pi 4 firmware reads page entries in its own form (page number shifted left by 8, no window bits), which the driver writes for `brcm,bcm2711-vchiq`. Every run with its counts is in [docs/test-matrix.md](docs/test-matrix.md); how the Pi 4 form was found is in [docs/background.md](docs/background.md).

On the Pi 2 B the armv7 GENERIC kernel already contains both drivers, so the modules cannot replace them. That kernel's `bcm2835_audio` cuts tones short with `EAGAIN` (issue #3): the doorbell to the VideoCore needs a barrier that patch 0001 adds. With a kernel built with the patches the jack plays every tone.

| Board | Sound outputs | With these modules |
| --- | --- | --- |
| Pi 4 Model B | 3.5 mm jack, HDMI | `pcm0`, a melody heard on the jack; HDMI not tried |
| Pi 3 Model B | 3.5 mm jack, HDMI | `pcm0`, tone and tune heard on the jack; HDMI not tried |
| Pi 2 Model B v1.1 | 3.5 mm jack, HDMI | jack works with a kernel built with the patches; the stock armv7 kernel cuts tones short with `EAGAIN` (issue #3); HDMI plays with that kernel, not listened to |
| Pi Zero 2 W | HDMI | modules build and load, bulk transfers pass, HDMI output plays by its counters but has not been listened to, start at boot works |
| Pi 3 Model B and Pi 2 Model B, without the firmware | 3.5 mm jack | `bcm2835_pwmaudio`: PWM block fed by DMA, volume control; not listened to yet ([docs/pwm-audio.md](docs/pwm-audio.md)) |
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
make install                   # modules to /boot/modules, their man pages to /usr/local/share/man
echo 'kld_list="${kld_list} vchiq bcm2835_audio"' >> /etc/rc.conf
sh tools/boot-check.sh         # after the next boot, before loading anything by hand; prints the rc.conf line for any module missing
```

`make deinstall` removes what `install` put there; `DESTDIR` is honoured. Start at boot through `kld_list` works on the Pi 4, the Pi 3 B and the Zero 2 W. A boot from power-off and `loader.conf` are not tried. Give `SYSDIR` the sources of the running release, for `make all` and for `make install`: modules built from another release do not load (`symbol sndbuf_getbuf undefined`).

Test playback (build the player first):

```sh
cc -O2 -o tools/melody tools/melody.c tools/melody-synth.c -lm
sh tools/play-test.sh -o jack   # tone, then compares the dev.pcm.0 counters
sh tools/play-test.sh -l        # tone and tune, for listening
```

Jack without the firmware (Pi 3 B and Pi 2 B, no `config.txt` change). The module refuses to attach ("PWM block in use") once the firmware has enabled a PWM channel. The first tone to the jack through `bcm2835_audio` does that, and only a restart frees the block again; loading `bcm2835_audio` alone does not. On the Pi 3 B start without `bcm2835_audio` in `kld_list`. On the Pi 2 B the kernel contains `bcm2835_audio`, so start once with `nextboot -e hint.pcm.0.disabled=1`; the PWM device is then `pcm1`. Find the unit N in `/dev/sndstat`.

```sh
kldload ./driver/bcm2835_pwmaudio/bcm2835_pwmaudio.ko
sh tools/play-test.sh -u N -d /dev/dspN -l   # turn the headphones down first
mixer -f /dev/mixerN vol=0.5                 # volume 0 to 1, or left:right such as 0:1
```

Each load starts at volume 75.

Do not expect `kldunload vchiq` to work: it refuses with "Device busy" after 0003; `bcm2835_audio` can be unloaded.

Load and unload tests (as root, with both modules loaded):

```sh
sh tools/cycle-test.sh refuse                     # vchiq must refuse kldunload, -f and devctl detach
sh tools/cycle-test.sh -n 20 -o jack cycles       # unload, load, tone; 20 times
sh tools/cycle-test.sh -n 5 -o jack playing       # unload while a tone plays, then reload
sh tools/cycle-test.sh -n 100 leak                # 5 warm-up reloads (-w), then 100; malloc types, zones and wired pages must come back
sh tools/cycle-test.sh -m bcm2835_pwmaudio -u 1 -w 25 -n 100 leak   # the same for another module (-m)
```

Bulk transfers through `/dev/vchiq` (build the client from the eight `tools/bulk-test*.c` files with the `cc` line at the head of `tools/bulk-test.c`):

```sh
sh tools/bulk-test.sh probe              # does the firmware answer on the "echo" test service
sh tools/bulk-test.sh -p full -r 2 run   # sizes up to 8 MiB, unaligned offsets, data compared
sh tools/bulk-test.sh -p aligned run     # starts and lengths in multiples of 64 bytes, no bounce pages
sh tools/bulk-test.sh -a 5 abort         # close with a bulk pending; pages must come back
sh tools/bulk-test.sh -c 0 run           # no warm-up (default 1: the first transfer after boot grows the busdma bounce pool)
tools/bulk-test -M 64 -o 3 -v -V               # client alone: print the service's messages, set the echo "verify" field
```

`make` copies the needed files out of `SYSDIR` into `driver/src` and applies `patches/*.patch` there; `SYSDIR` is not changed. Host tests: `make test` (GNU or BSD make, includes `tests/sysctl-docs-test.sh`, which compares the sysctls of the patches with `man/vchiq.4`; `all`, `install`, `deinstall` and `clean` need BSD make on the board).

## PCM/I2S (`bcm2835_i2s`)

A third module, our own code, drives the SoC's PCM/I2S block with DMA as the CPU side of a `simple-audio-card` link, for I2S DACs on the header (issue #1). The DMA ring is a chain of control blocks shared with `bcm2835_pwmaudio`. The module builds and attaches on the Pi 3 B, the Zero 2 W and the Pi 2 B (with the test tunable, since the stock device tree disables the node; on the Zero 2 W also after `dtparam=i2s=on`) and passes its self-tests without wiring at 48, 96 and 192 kHz. The Pi 2 B kernel has no `audio_soc`, so there it forms no `pcm` device from a sound card node. Playback through a DAC, recording and PDM microphones are not done; details and owner steps (loop-back jumper, `dtparam=i2s=on`, overlay) in [docs/i2s.md](docs/i2s.md).

```sh
kenv hw.bcm2835_i2s.attach_disabled=1          # test only, stock device tree
kldload ./driver/bcm2835_i2s/bcm2835_i2s.ko
sh tools/i2s-test.sh -n 10 selftest            # no wiring
sh tools/i2s-test.sh -n 5 loopback             # jumper header pin 40 to pin 38
```

## Documents

- [docs/background.md](docs/background.md): what the boards show and what the FreeBSD sources hold.
- [docs/upstream.md](docs/upstream.md): the history of this code in FreeBSD, why arm64 GENERIC lacks it, and how the patches relate to FreeBSD main.
- [docs/test-matrix.md](docs/test-matrix.md): what was run on which board for 0.3.0, with counts.
- [docs/plan.md](docs/plan.md): steps, constraints, open questions.
- [docs/i2s.md](docs/i2s.md): the PCM/I2S block, its clock, DMA, PDM input, `audio_dai`, and the design of `bcm2835_i2s`.
- [docs/pwm-audio.md](docs/pwm-audio.md): the Pi 3 B and Pi 2 B jack through the PWM block and DMA, without the firmware: pins, registers, design, runs.
- [man/](man/): `vchiq(4)`, `bcm2835_audio(4)`, `bcm2835_i2s(4)` and `bcm2835_pwmaudio(4)`.
- [patches/](patches/): the changes the FreeBSD sources need, against 15.1. [patches/compat/](patches/compat/) holds what a 15.2 tree needs first so that they apply.

## Install from the freebsd-rpi package repository

The modules of this repository are also built as the package `freebsd-rpi-audio-kmod` in the signed pkg repository of [freebsd-rpi](https://github.com/spagu/freebsd-rpi), for `FreeBSD:15:aarch64` (`kmods_<minor>` per FreeBSD minor release). On a freebsd-rpi image the repository is already configured; update the drivers, and only them, with:

```sh
freebsd-rpi-update -n    # dry run
freebsd-rpi-update       # upgrade, kldxref, names loaded modules that need a reload
```

On another system, copy `freebsd-rpi.conf` and the public key from the freebsd-rpi repository (`files/pkg/`, `files/keys/`; see docs/BUILD.md there), then `pkg install freebsd-rpi-audio-kmod`. The package kernel must match the release the modules were built for.

## Licence

BSD-2-Clause for what is written here, see [LICENSE](LICENSE). The VCHIQ sources stay in the FreeBSD tree under their own licence and are not copied into this repository.
