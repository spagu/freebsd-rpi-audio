# Plan

Goal: a `pcm` device on a Raspberry Pi 4 Model B and a Pi Zero 2 W under FreeBSD 15.1, from modules loaded on stock GENERIC. The Pi 3 B and the Pi 2 B (armv7, 15.2) are measured boards as well.

State: both modules build with `-Werror` on the Pi 4, the Pi 3 B and the Zero 2 W and play sound on the jack of the Pi 4 and the Pi 3 B; `bcm2835_audio` survives 20 of 20 reload cycles and `vchiq` refuses to unload. On the Zero 2 W bulk transfers pass and HDMI plays by its counters. On the Pi 2 B the jack plays with a kernel built with the patches; the stock armv7 kernel cuts tones short (issue #3, cause found). HDMI has not been listened to on any board. The facts are in [background.md](background.md).

## Constraints set by the project owner

- **No kernel rebuild.** Loadable modules for stock GENERIC.
- **The FreeBSD sources are built, not copied.** The modules are compiled from the kernel tree on the board (`SYSDIR`); this repository holds the module Makefiles, the test scripts and patches.
- **Linux is left out.** Neither its code nor its sources are used, not even as a reference. Facts about the hardware come from the manufacturers' documents, the board's firmware (its sources and the tables it hands to the system), the FreeBSD tree and measurement on the board.
- **Fixes are patches for FreeBSD.** A change the in-tree code needs is kept as a patch file against the 15.1 tree, with the reason and the test that shows it, kept current against the tree and documented in [upstream.md](upstream.md). Sending them upstream is up to the owner and is not part of finishing the project.
- **One capability per step**, built on the board, run there, judged by what the board shows, with a count and a denominator.
- **Unverified statements carry [U]** and the check that would settle them.

## Parts

| Module | Built from | Depends on |
| --- | --- | --- |
| `vchiq` | `sys/contrib/vchiq/` | nothing |
| `bcm2835_audio` | `sys/arm/broadcom/bcm2835/bcm2835_audio.c` | `vchiq`, `sound` |
| `bcm2835_i2s` | `driver/bcm2835_i2s/` (own code, issue #1, [i2s.md](i2s.md)) | `sound` (`audio_soc`), `bcm_dma` in GENERIC |
| `bcm2835_pwmaudio` | `driver/bcm2835_pwmaudio/` (own code, issue #2, [pwm-audio.md](pwm-audio.md)) | `sound`, `bcm_dma`, `bcm2835_clkman` (armv7: `bcm283x_clkman`) |

The module names follow the driver names in the tree, so that a later import into `sys/modules/` changes nothing for the user.

## Order of work

| Phase | Result |
| --- | --- |
| 0. Reconnaissance (done: [background.md](background.md), [upstream.md](upstream.md)) | documents only: build flags and options the code expects, the device tree nodes on both boards in full, history of the code on arm64, every **[U]** in [background.md](background.md) settled or given a probe |
| 1. `vchiq` builds as a module | `vchiq.ko` compiles with `-Werror` on the Zero 2 W and on the Pi 4 |
| 2. `vchiq` loads on the Zero 2 W | attach message, `/dev/vchiq`, firmware version read; `vchiq` refuses to unload (`tools/cycle-test.sh refuse`, 6 of 6) and `bcm2835_audio` passes 20 of 20 reload cycles (`tools/cycle-test.sh cycles`) |
| 3. Sound on the Zero 2 W | a `pcm` line in `/dev/sndstat`, a tone on HDMI, volume, 20 cycles with playback stopped and 5 while it runs (`tools/cycle-test.sh cycles`, `playing`); done by counters, not listened to |
| 4. Pi 4 | the same on HDMI and on the jack, output selection |
| 5. Start at boot | `kld_list`, order relative to `sound`, a cold boot and a restart (`make all install`, man pages and `tools/boot-check.sh` are in place; Pi 3 B and Zero 2 W: 3 of 3 restarts each with `kld_list` pass `boot-check.sh`; a boot from power-off, `loader.conf` and the Pi 4 are not done) |
| 6. Release 0.1.0 (done) | install target, manual pages, test table ([test-matrix.md](test-matrix.md)), patches current against 15.1 and documented in [upstream.md](upstream.md) (sending them is not a release condition) |
| 7. Release 0.2.0 (done) | `bcm2835_i2s` and `bcm2835_pwmaudio` build and install with the other two; both measured on the Pi 3 B, neither listened to ([test-matrix.md](test-matrix.md)) |
| 8. Release 0.3.0 (done) | Pi 2 B and Zero 2 W measured; `bcm2835_pwmaudio` volume and Pi 2 B support; `bcm2835_i2s` on a chain of control blocks; the cause of issue #3 found; nothing listened to except the Pi 2 B stock kernel ([test-matrix.md](test-matrix.md)) |

The Zero 2 W goes first: it is the board the in-tree code is nearest to, and loads there need no consent.

## Working assumptions

| Assumption | Why it matters | Settled in |
| --- | --- | --- |
| The in-tree VCHIQ code compiles as a module outside the kernel build | otherwise the first step is a port, not a Makefile | 1 |
| The VCHIQ node of the Zero 2 W matches the driver's table through a second compatible string | otherwise the driver needs a one-line patch before it probes | settled: it does, `brcm,bcm2835-vchiq` **[M]** |
| Unloading `vchiq` is safe | the reload test depends on it; firmware services may hold memory | settled: it is not; 0003 refuses it, Pi 4 **[M]** |
| The firmware's audio service answers the driver's protocol | otherwise the audio driver needs real work | 3 |
| On the Pi 4 the code copes with memory above 1 GiB | the transport shares memory with the firmware | 4 |

## Out of scope

- The Pi 5: no jack, and its UEFI firmware describes no VCHIQ device to the system **[M]**; the vendor publishes no register description of BCM2712 for HDMI audio **[R]**, and the I2S blocks of the RP1 chip belong to a RP1 driver project.
- Camera and video decoding, which use the same transport.
- Sound through a GPU driver; FreeBSD has none for these boards.
- I2S sound cards on the 40-pin header.

## Decisions

- A repository of its own: the work is building and testing in-tree code, with a different audience from the chip drivers.
