# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Fixed
- `tools/memsnap.sh`: `vmstat -m` on FreeBSD 15.1 arm64 prints Memory in bytes without a `K` **[M]** (Zero 2 W, e.g. `VCHI 7 3968 499 64,256,512,1024`), so no malloc type matched and the leak verdict judged only wired pages. Memory is now read as bytes, with an optional `K` (older format, times 1024); the bytes column stays in bytes. Host test 16 of 16 (was 11), cases in `tests/memsnap-test-formats.sh`.
- `tools/cycle-test.sh leak`: default warm-up raised from 3 to 5 cycles (`-w` unchanged). On a cold board the first 100 reloads wired +292 pages and later 100 only +30 (first-use settling; idle and play-only controls flat) **[M]**, so the default limit of 64 failed a healthy board. Host test 33 of 33 (was 31).

### Added
- `make all install deinstall` at the top: modules to `/boot/modules` (with `kldxref`), manual pages to `/usr/local/share/man/man4`, `DESTDIR` honoured; checked into a staging directory on the Pi 4.
- `man/vchiq.4`, `man/bcm2835_audio.4`: loading, hardware, sysctls, unload behaviour, limits; `mandoc -T lint -W warning` clean.
- `tools/boot-check.sh`: after a boot, checks modules, `vchiq0`, `pcm`, `/dev/vchiq` and the attach order with counts and prints the `kld_list` line; host test 22 of 22.
- `tools/memsnap.sh`: memory snapshots from `vmstat -s`, `-m` and `-z` and a before/after verdict, shared by the board tests; host test 11 of 11.
- `tools/cycle-test.sh leak`: N reloads of `bcm2835_audio` after a warm-up; fails when a matched malloc type or zone grows or wired pages grow beyond `-t`; host test now 31 of 31.
- `tools/bulk-test.c`, `tools/bulk-test-lib.c`, `tools/bulk-test.sh`: `/dev/vchiq` client for the firmware `echo` test service — bulk transmit and receive with unaligned starts and lengths up to 8 MiB, data compared, `abort` and `probe` modes, memory judged through `memsnap.sh`; host tests 51 of 51 (100 % of the lines of `bulk-test-lib.c`) and 18 of 18. Builds on the Pi 4; not yet run.
- `docs/upstream.md`: history of the code in FreeBSD and how the patches relate to the 64-bit port on main.
- `tools/melody.c`, `tools/melody-synth.c`: a tone or a short original tune on an OSS device (`melody [-d device] tone [hz] [seconds]`, `melody [-d device] tune`); S16_LE, 2 channels, 48000 Hz.
- `tools/play-test.sh`: plays on the board and compares the `dev.pcm.<unit>` counters before and after; fails when the player fails or no completions arrive; `-o jack|hdmi|auto` sets `dest`; `-l` plays tone and tune for listening.
- Host tests `tests/melody-test.c` (42 cases, 100 % of the lines of `melody-synth.c`) and `tests/play-test-test.sh` (17 cases), run by `make test`.
- `tools/cycle-test.sh`: load and unload tests with counts — `refuse` (`vchiq` must refuse `kldunload`, `kldunload -f` and `devctl detach`), `cycles` (unload, load, one `pcm` in `/dev/sndstat`, tone) and `playing` (unload while a tone plays, reload, tone). Host tests `tests/cycle-test-test.sh` (14 cases), run by `make test`.
- Pi 4 with 0001–0004 after a reboot without sound modules: `vchiq` refused 6 of 6 steps, `bcm2835_audio` passed 20 of 20 reload cycles with a tone on the jack and 5 of 5 unloads during playback.

### Changed
- Files over 200 lines split without changing behaviour: `tools/cycle-test.sh` keeps options and modes and sources `tools/cycle-test-lib.sh` (steps, cycles, leak run); `tools/bulk-test-lib.c` gives the command line to `tools/bulk-test-args.c`; `tools/bulk-test.c` keeps `main`, and the device, run, probe and abort parts are `bulk-test-vchiq.c`, `bulk-test-run.c` and `bulk-test-abort.c` with `bulk-test-client.h`. The board build command at the head of `bulk-test.c` lists all six `.c` files. Host test `tests/cycle-test-test.sh` (still 31 of 31) sources `cycle-test-stubs.sh`, `cycle-test-cases-basic.sh` and `cycle-test-cases-leak.sh`; `tests/bulk-test-test.sh` (still 51 of 51) now reports the coverage of `bulk-test-lib.c` and `bulk-test-args.c`, both 100 %. `bulk-test-client.h` includes `<sys/ioctl.h>`, which `vchiq_ioctl.h` needs for `_IOWR`. Without it the split client did not build on the board. [M] With it, `make all` and the bulk-test and melody clients build on the Pi 4 and the Zero 2 W (FreeBSD 15.1, `-Werror`), and `vchiq.ko` and `bcm2835_audio.ko` have the same SHA-256 on both boards.
- Host tests over 200 lines split the same way, counts and coverage unchanged: `boot-check-test.sh` (22 of 22) sources `boot-check-stubs.sh` and `boot-check-cases.sh`; `play-test-test.sh` (17 of 17) sources `play-test-stubs.sh` and `play-test-cases.sh`; `bulk-test-script-test.sh` (18 of 18) sources `bulk-test-script-stubs.sh` and `bulk-test-script-cases.sh`; `melody-test.c` (42 of 42, 100 %) is built with `melody-test-util.c`, `melody-test-synth.c`, `melody-test-parse.c` and `melody-test.h`; `bulk-test-test.c` (51 of 51, 100 %) with `bulk-test-test-parse.c`, `bulk-test-test-data.c` and `bulk-test-test.h`.

### Fixed
- `patches/0003-vchiq-detach.patch`: `vchi_service_close` frees its `SHIM_SERVICE_T` when a repeated close finds the vchiq service gone; `vchiq_shutdown` no longer returns retry with the instance kept; `bcm2835_audio` publishes `vchi_handle` only after the open succeeded (release store, acquire load in the callback, queue drained afterwards); `freebuffer` sysctl has its own description. Applies to 15.1 with 0001, 0002, 0004; not built or run on a board yet.
- `patches/0003-vchiq-detach.patch`: `vchiq_shutdown_internal` returns retry when `vchiq_remove_service` was interrupted by a signal, so `vchiq_shutdown` keeps the instance instead of freeing it under a service that still points to it. Applies to 15.1 with 0001, 0002, 0004; not built on a board yet.
- `patches/0004-vchiq-bulk.patch`: an aborted bulk releases its held pages and busdma memory (`abort_outstanding_bulks` cleared `remote_data` on the slave side); the tail fragment of a short receive goes to the page where the data end.
- `patches/0003-vchiq-detach.patch`: `bcm2835_audio` detach is safe whatever step of attach or `delayed_init` failed, retries a close interrupted by a signal and otherwise returns `EBUSY` with nothing freed, calls `vchi_disconnect` only for an initialised instance, frees its sysctls before the softc, and waits for `delayed_init` to finish; a failed `config_intrhook_establish` no longer leaks the softc.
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
