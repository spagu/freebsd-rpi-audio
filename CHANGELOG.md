# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Fixed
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
