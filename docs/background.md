# Background

Marks: **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. Boards: Raspberry Pi 4 Model B and Pi Zero 2 W, FreeBSD 15.1-RELEASE-p7 arm64, GENERIC, started from the device tree. Sources: the FreeBSD 15.1 kernel tree (`sys/`).

## What the boards show

- `/dev/sndstat` reads "No devices installed" on both boards **[M]**.
- The device tree node of the VCHIQ mailbox has no driver on either board **[M]**: `mailbox@7e00b840`, first compatible string `brcm,bcm2711-vchiq` on the Pi 4 and `brcm,bcm2836-vchiq` on the Zero 2 W.
- On the Pi 4 the node `vcsm` (`raspberrypi,bcm2835-vcsm`) has no driver either **[M]**.
- `/boot/kernel` holds no VCHIQ and no Raspberry Pi audio module **[M]** (Pi 4).
- The firmware property channel works: `/dev/vcio` exists and the firmware driver is attached on both boards **[M]**.

## What the FreeBSD sources hold

- The VCHIQ transport is in `sys/contrib/vchiq/` and is listed for arm64 in `sys/conf/files.arm64` as `optional vchiq soc_brcm_bcm2837 fdt` **[R]**.
- It attaches to `simplebus` (`vchiq_kmod.c`, `DRIVER_MODULE(vchiq, simplebus, ...)`) and matches `brcm,bcm2835-vchiq` and `brcm,bcm2711-vchiq` **[R]**. The string `brcm,bcm2836-vchiq` of the Zero 2 W is not in that table; whether the node carries `brcm,bcm2835-vchiq` as a second string is **[U]** (check: `ofwdump -p` on the node).
- The audio driver is `sys/arm/broadcom/bcm2835/bcm2835_audio.c`, listed as `optional sound vchiq fdt`; it attaches to `vchiq` and depends on `sound` **[R]**.
- The armv7 `GENERIC` has `device vchiq` and `device sound` (`sys/arm/conf/GENERIC`), and `files.bcm283x` builds the VCHIQ files and `bcm2835_audio.c` for it **[R]**. A 32-bit board such as the Pi 2 v1.1 (BCM2836) should therefore have sound on stock GENERIC without these modules; that it works is **[U]** (check: `cat /dev/sndstat` and a tone on the jack on such a board).
- With both patches applied the sources also build for armv7 with `-Werror` **[M]** (cross-build on the Pi 4: `make MACHINE=arm MACHINE_ARCH=armv7 MACHINE_CPUARCH=arm CC="cc -target armv7-unknown-freebsd15.1"`); the size assertions hold on 32-bit. That the 32-bit code still runs after the patches is **[U]** (check: a kernel built with them on a 32-bit board, tone on the jack).
- No arm64 kernel configuration under `sys/arm64/conf/` names `vchiq` **[R]**, and `sys/modules/` has no directory for it **[R]**. So the code is compiled only into a custom kernel.

## What the modules show on the Pi 4

With [patches/](../patches/) applied, both modules loaded on stock GENERIC:

- `vchiq0: <BCM2835 VCHIQ> mem 0x7e00b840-0x7e00b87b irq 72 on simplebus0`, then `vchiq: local ver 8 (min 3), remote ver 8.` and `/dev/vchiq` **[M]**.
- `pcm0: <VCHIQ audio> on vchiq0`; `/dev/sndstat` lists `pcm0: <VCHIQ audio> (play) default` **[M]**.
- With `dev.pcm.0.dest=1` a 440 Hz tone and then a melody were played; the melody was heard in headphones on the jack **[M]**. Counters after both runs: 2722 completions from the firmware, 1 underrun, no cookie mismatch **[M]**.
- After the barrier and attach-order changes in 0001 (below), the Pi 4 was rebooted and the new modules loaded; a 5 s 440 Hz tone and then the melody were played on the jack and heard **[M]**. Counters: 529 completions after the tone, 2717 after both, 0 underruns, no cookie mismatch **[M]**. One run each; whether the barriers change the underrun count is **[U]** (check: repeat runs with and without them and compare `dev.pcm.0.underruns`).
- The jack is output only: `pcm0` is listed as `(play)` **[M]** and the driver has no record channel **[R]** (`bcm2835_audio.c`).
- This was without `dtparam=audio=on` in `config.txt` **[M]**: the device tree node `bcm2835_audio` is `disabled`, but the driver attaches through `identify`, not the device tree.

## Why the code did not run on arm64

- `files.arm64` lists the VCHIQ files, but they do not compile for arm64 **[M]**: `dsb()` without an argument, `dcache_wbinv_poc`, `machine/fdt.h`, pointer-to-`int` casts **[R]**.
- Structures shared with the firmware held pointers and `long` **[R]**: `REMOTE_EVENT_T` (a `struct semaphore *`), `PAGELIST_T`, and the audio `write`/`complete` messages (`void *callback`, `void *cookie`). On LP64 they change size, so the firmware would read a different layout. The patches keep them at their 32-bit sizes and assert it at compile time.

## What is not known

- Bulk transfers (pagelists) are not used by the audio driver; whether they work after 0004 is **[U]** (check: a `/dev/vchiq` client that queues bulk transmit and receive with buffers above 1 GiB and unaligned start and length, comparing the data and the wired page count in `vmstat -s`).
- HDMI output **[U]** (check: `dest=2` with a monitor that has speakers).
- The Zero 2 W **[U]** (check: the same load; its node is `brcm,bcm2836-vchiq`, now in the table).
- 0004 on the board **[U]**: the Pi 4 runs a build with 0001–0004 and plays **[M]**, but the audio driver never takes the bulk path, so the 0004 code is loaded and not exercised.
- Why the code is left out of GENERIC **[U]** (check: commit history of `files.arm64` and the mailing list).

## Faults fixed in 0001

Read in `vchiq_kmod.c` **[R]**; built with `-Werror` and played on the Pi 4 **[M]**.

- **Barriers in `remote_event_signal`**: `wmb()` before `fired = 1`, a full-system `dsb(sy)` between writing `fired` and reading `armed` (the mirror of `remote_event_wait`), and `rmb()` after reading the doorbell in the interrupt handler.
- **Attach order**: the softc pointer and mutex exist before the interrupt handler; the handler polls only once `local->initialised` is set, the last step of `vchiq_init_state()`; a failed `vchiq_init()` fails the attach and releases the interrupt and both resources (before, a failure leaked the memory resource).

## Unloading (0003)

- **`vchiq` cannot be unloaded, by design** **[R]** (`vchiq_kmod.c`, `vchiq_2835_arm.c`, `vchiq_core.c`, `vchiq_arm.c`): the firmware gets the slot address over the mailbox and there is no message to take it back; the slot, recycle, sync and keepalive threads loop forever and cannot be stopped. Detach returns `EBUSY`, so `kldunload vchiq` fails with "Device busy" and nothing is torn down **[R]** (`kern/subr_bus.c`, `kern/kern_linker.c`). Pi 4 **[M]**: `kldunload vchiq` three times, `kldunload -f vchiq` once and `devctl detach vchiq0` once each fail, the console shows `vchiq0: cannot detach: the firmware keeps using the shared memory`, and `vchiq` stays loaded and keeps working (6 of 6 steps, `tools/cycle-test.sh refuse`). Removing `vchiq` takes a reboot.
- **`bcm2835_audio` unload** **[R]** (`bcm2835_audio.c` after 0003): the worker stops when idle and stops a running stream; the VCHI service is closed before `pcm_unregister`; a closed service handle is no longer released a second time; a reload reuses the existing `pcm` child instead of adding another. Before 0003 the first unload hung on the idle worker **[R]**. Pi 4 **[M]**, `tools/cycle-test.sh` after a reboot with no sound modules: 20 of 20 unload and load cycles with a 1 s tone on the jack after each (one `pcm` line in `/dev/sndstat` every time, callbacks growing); 5 of 5 unloads while a tone was playing, each followed by a reload and a tone that passed. During playback the unload went through every time and the player ended with an error (status 1) instead of blocking. No `vchi_service_close failed` and no other message from either driver besides attach and detach. A leak over the cycles is not measured **[U]** (check: wired pages in `vmstat -s` before and after 100 cycles with `vchiq` already loaded).

## Bulk transfers (0004)

Read in `vchiq_2835_arm.c` and `compat/vchi_bsd.h` after 0004 **[R]**; not run on a board.

- User pages go through one busdma tag with lowaddr `0x3fffffff`, one segment per page; pages above 1 GiB are bounced, and the pagelist holds only bus addresses returned by busdma.
- Cache maintenance is `bus_dmamap_sync` on kernel mappings, not on the user address; a receive also syncs before the transfer so a bounce page copied back in full does not carry stale data to the user.
- Error paths free busdma memory with `bus_dmamem_free`; transmit pages are unheld at completion; a zero-byte completion no longer leaks the pagelist.
- A bulk is at most 16 MiB; the shared bounce pool can grow to 4096 pages (`MAX_BPAGES` in `arm64/arm64/busdma_bounce.c`).
- `smp_mb` is `mb()` (`dmb sy`); `msecs_to_jiffies` converts milliseconds through `tvtohz`.

## Known faults in the patched code

Read in the sources after 0001 to 0004 **[R]**; none of them affects playback on the Pi 4 so far.

- `abort_outstanding_bulks` (`vchiq_core.c`) clears `remote_data` of an aborted bulk, so its pages stay held and its DMA memory leaks; whether this happens in practice is **[U]** (check: close a service with a pending bulk and watch the wired count).
- The tail-fragment offset in `free_pagelist` is unchanged and unverified for short transfers.
- `bcm2835_audio`: if `vchi_service_close` returns retry because the unloading process got a signal, the service stays open and its callback can run on freed memory; if `delayed_init` fails before `pcm_init`, detach dereferences a NULL softc; `vchi_disconnect` is called even when `vchi_initialise` failed.
