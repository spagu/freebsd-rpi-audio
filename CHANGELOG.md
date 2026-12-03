# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Added
- `tools/melody.c`, `tools/melody-synth.c`: a tone or a short original tune on an OSS device (`melody [-d device] tone [hz] [seconds]`, `melody [-d device] tune`); S16_LE, 2 channels, 48000 Hz.
- `tools/play-test.sh`: plays on the board and compares the `dev.pcm.<unit>` counters before and after; fails when the player fails or no completions arrive; `-o jack|hdmi|auto` sets `dest`; `-l` plays tone and tune for listening.
- Host tests `tests/melody-test.c` (42 cases, 100 % of the lines of `melody-synth.c`) and `tests/play-test-test.sh` (17 cases), run by `make test`.
- `tools/cycle-test.sh`: load and unload tests with counts — `refuse` (`vchiq` must refuse `kldunload`, `kldunload -f` and `devctl detach`), `cycles` (unload, load, one `pcm` in `/dev/sndstat`, tone) and `playing` (unload while a tone plays, reload, tone). Host tests `tests/cycle-test-test.sh` (14 cases), run by `make test`.
- Pi 4 with 0001–0004 after a reboot without sound modules: `vchiq` refused 6 of 6 steps, `bcm2835_audio` passed 20 of 20 reload cycles with a tone on the jack and 5 of 5 unloads during playback.

### Fixed
- `patches/0003-vchiq-detach.patch`: `vchiq` refuses detach with `EBUSY`, so `kldunload vchiq` fails instead of freeing slot memory the firmware and kernel threads still use. `bcm2835_audio` detach no longer hangs on an idle worker, stops playback and closes the VCHI service before the channels go away, no longer releases a freed service handle, and does not add a second `pcm` child on reload.
- `patches/0004-vchiq-bulk.patch`: bulk transfers give the VideoCore only busdma addresses below 1 GiB (bouncing pages above it), cache maintenance runs through `bus_dmamap_sync` on kernel mappings, error paths free busdma memory with busdma, transmit pages are released; `smp_mb` is a full barrier and `msecs_to_jiffies` counts milliseconds. Built for arm64 and armv7, not run on a board.
- `patches/0001-vchiq-arm64.patch`: barriers in `remote_event_signal` (`wmb()` before `fired`, `dsb(sy)` before reading `armed`) and `rmb()` after the doorbell read; attach sets up the softc and mutex before the interrupt, ignores doorbells before the shared state is initialised, and fails cleanly when `vchiq_init()` fails. Pi 4: tone and melody heard on the jack, 0 underruns.

### Added
- `driver/`: Makefiles for `vchiq.ko` and `bcm2835_audio.ko`, built from the FreeBSD tree in `SYSDIR` with the flags of `files.arm64`.
- `tools/prepare-src.sh`: copies the sources out of `SYSDIR` and applies `patches/`; rebuilds the copy only when the tree, a patch or the script changes. Host tests in `tests/prepare-src-test.sh` (`make test`, 11 of 11).
- `patches/0001-vchiq-arm64.patch`: VCHIQ on arm64 — `REMOTE_EVENT_T` without a pointer (12 bytes shared with the VideoCore, checked by `_Static_assert`), `PAGELIST_T` with 32-bit fields, `dsb(sy)`, `cpu_dcache_wbinv_range`, DMA memory below 1 GiB, 64-byte cache line, `brcm,bcm2836-vchiq` matched, pointer-safe casts and log formats.
- `patches/0002-bcm2835_audio-arm64.patch`: audio messages with 32-bit `callback`/`cookie` (20-byte message, checked by `_Static_assert`); the completion no longer turns the cookie back into a pointer.
- Pi 4: `vchiq0` attaches, firmware answers protocol version 8, `pcm0` appears, a melody plays on the headphone jack.
- Repository created.
- [docs/background.md](docs/background.md): the boards have no sound device; the VCHIQ transport and the audio driver are in the FreeBSD 15.1 tree for arm64 but not in GENERIC and not built as modules.
- [docs/plan.md](docs/plan.md): build the in-tree code as modules, steps on the Zero 2 W and the Pi 4, constraints, working assumptions.
