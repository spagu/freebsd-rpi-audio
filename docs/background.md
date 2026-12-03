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

## Faults fixed in 0001

Read in `vchiq_kmod.c` **[R]**; built with `-Werror` and played on the Pi 4 **[M]**.

- **Barriers in `remote_event_signal`**: `wmb()` before `fired = 1`, a full-system `dsb(sy)` between writing `fired` and reading `armed` (the mirror of `remote_event_wait`), and `rmb()` after reading the doorbell in the interrupt handler.
- **Attach order**: the softc pointer and mutex exist before the interrupt handler; the handler polls only once `local->initialised` is set, the last step of `vchiq_init_state()`; a failed `vchiq_init()` fails the attach and releases the interrupt and both resources (before, a failure leaked the memory resource).

## Known faults in the patched code

Read in the sources after 0001 and 0002 **[R]**; none of them stopped the sound on the Pi 4.

- **Unloading `vchiq` is unsafe**: detach frees the slot memory while the kernel threads run and the firmware still writes there, and it does not detach `pcm0`. Do not `kldunload vchiq` until detach refuses with `EBUSY` or is made complete.
- **Bulk transfers** (used by `/dev/vchiq` clients, not by audio): user pages above 1 GiB are passed to the firmware unmapped on the Pi 4; cache maintenance runs on the user address; `free()` on busdma memory in error paths; transmit pages stay wired.
- `smp_mb` is `dmb st` on arm64; `msecs_to_jiffies` makes timeouts 1000 times too short.

- Bulk transfers (pagelists) are not used by the audio driver and are untested **[U]**.
- HDMI output **[U]** (check: `dest=2` with a monitor that has speakers).
- The Zero 2 W **[U]** (check: the same load; its node is `brcm,bcm2836-vchiq`, now in the table).
- Why the code is left out of GENERIC **[U]** (check: commit history of `files.arm64` and the mailing list).
