# Background

Marks: **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. Boards: Raspberry Pi 4 Model B and Pi Zero 2 W, FreeBSD 15.1-RELEASE-p7 arm64, GENERIC, started from the device tree. Sources: the FreeBSD 15.1 kernel tree (`sys/`).

## What the boards show

- `/dev/sndstat` reads "No devices installed" on both boards **[M]**.
- The device tree node of the VCHIQ mailbox has no driver on either board **[M]**: `mailbox@7e00b840`, first compatible string `brcm,bcm2711-vchiq` on the Pi 4 and `brcm,bcm2836-vchiq` on the Zero 2 W.
- On the Pi 4 the node `vcsm` (`raspberrypi,bcm2835-vcsm`, status `okay`) has no driver either **[M]**; the Zero 2 W has no `vcsm` node **[M]**.
- The Zero 2 W node lists `brcm,bcm2836-vchiq` and then `brcm,bcm2835-vchiq` **[M]** (`ofwdump -p /soc/mailbox@7e00b840`); the second string is in the stock driver's table, so the node matches without a table patch **[R]** (`vchiq_kmod.c`, `compat_data`).
- Both nodes: `reg` 0x7e00b840 size 0x3c, no `cache-line-size` (the driver keeps its default) and no `status` **[M]**. Interrupt: Pi 4 GIC SPI 34, level high, and `vmstat -i` shows `gic0,s34: vchiq0`; Zero 2 W `<0 2>` on the ARM interrupt controller (`brcm,bcm2836-armctrl-ic`) **[M]**.
- `dma-ranges` of `/soc` maps bus 0xc0000000 to CPU 0 for 1 GiB on the Pi 4 and for 0x3f000000 bytes on the Zero 2 W **[M]**: the VideoCore reaches only the first GiB, the limit 0004 uses.
- The audio node `bcm2835_audio` under the mailbox is `disabled` on the Pi 4 and absent on the Zero 2 W **[M]**; the driver attaches through `identify` and does not need it **[R]** (`bcm2835_audio.c`).
- `/boot/kernel` holds no VCHIQ and no Raspberry Pi audio module **[M]** (Pi 4).
- The firmware property channel works: `/dev/vcio` exists and the firmware driver is attached on both boards **[M]**.

## What the FreeBSD sources hold

- The VCHIQ transport is in `sys/contrib/vchiq/` and is listed for arm64 in `sys/conf/files.arm64` as `optional vchiq soc_brcm_bcm2837 fdt` **[R]**.
- It attaches to `simplebus` (`vchiq_kmod.c`, `DRIVER_MODULE(vchiq, simplebus, ...)`) and matches `broadcom,bcm2835-vchiq`, `brcm,bcm2835-vchiq` and `brcm,bcm2711-vchiq` **[R]**; 0001 adds `brcm,bcm2836-vchiq`. It has `MODULE_VERSION(vchiq, 1)` and no `MODULE_DEPEND` **[R]**.
- The audio driver is `sys/arm/broadcom/bcm2835/bcm2835_audio.c`, listed as `optional sound vchiq fdt`; it attaches to `vchiq` through `identify`, adds one `pcm` child, and has `MODULE_DEPEND` on `sound` and `vchiq` **[R]**. Its sysctls under `dev.pcm.<unit>`: `dest` (0 auto, 1 jack, 2 HDMI), and read-only `callbacks`, `submitted`, `retrieved`, `underruns`, `freebuffer`, `starved` **[R]**.
- The armv7 `GENERIC` has `device vchiq` and `device sound` (`sys/arm/conf/GENERIC`), and `files.bcm283x` builds the VCHIQ files and `bcm2835_audio.c` for it **[R]**. A 32-bit board such as the Pi 2 v1.1 (BCM2836) should therefore have sound on stock GENERIC without these modules; that it works is **[U]** (check: `cat /dev/sndstat` and a tone on the jack on such a board).
- With both patches applied the sources also build for armv7 with `-Werror` **[M]** (cross-build on the Pi 4: `make MACHINE=arm MACHINE_ARCH=armv7 MACHINE_CPUARCH=arm CC="cc -target armv7-unknown-freebsd15.1"`); the size assertions hold on 32-bit. That the 32-bit code still runs after the patches is **[U]** (check: a kernel built with them on a 32-bit board, tone on the jack).
- No arm64 kernel configuration under `sys/arm64/conf/` names `vchiq` **[R]**, and `sys/modules/` has no directory for it **[R]**. So the code is compiled only into a custom kernel. Why, and how this relates to the 64-bit port on FreeBSD main: [upstream.md](upstream.md).

## What the modules show on the Pi 4

With [patches/](../patches/) applied, both modules loaded on stock GENERIC:

- `vchiq0: <BCM2835 VCHIQ> mem 0x7e00b840-0x7e00b87b irq 72 on simplebus0` (72 is the kernel's interrupt number; that it maps to SPI 34 is **[U]**, check: `devinfo -rv | grep -A4 vchiq0`), then `vchiq: local ver 8 (min 3), remote ver 8.` and `/dev/vchiq` **[M]**.
- `pcm0: <VCHIQ audio> on vchiq0`; `/dev/sndstat` lists `pcm0: <VCHIQ audio> (play) default` **[M]**.
- With `dev.pcm.0.dest=1` a 440 Hz tone and then a melody were played; the melody was heard in headphones on the jack **[M]**. Counters after both runs: 2722 completions from the firmware, 1 underrun, no cookie mismatch **[M]**.
- After the barrier and attach-order changes in 0001 (below), the Pi 4 was rebooted and the new modules loaded; a 5 s 440 Hz tone and then the melody were played on the jack and heard **[M]**. Counters: 529 completions after the tone, 2717 after both, 0 underruns, no cookie mismatch **[M]**. One run each; whether the barriers change the underrun count is **[U]** (check: repeat runs with and without them and compare `dev.pcm.0.underruns`).
- The jack is output only: `pcm0` is listed as `(play)` **[M]** and the driver has no record channel **[R]** (`bcm2835_audio.c`).
- This was without `dtparam=audio=on` in `config.txt` **[M]**: the device tree node `bcm2835_audio` is `disabled`, but the driver attaches through `identify`, not the device tree.

## Why the code did not run on arm64

- `files.arm64` lists the VCHIQ files, but they do not compile for arm64 **[M]**: `dsb()` without an argument, `dcache_wbinv_poc`, `machine/fdt.h`, pointer-to-`int` casts **[R]**.
- Structures shared with the firmware held pointers and `long` **[R]**: `REMOTE_EVENT_T` (a `struct semaphore *`), `PAGELIST_T`, and the audio `write`/`complete` messages (`void *callback`, `void *cookie`). On LP64 they change size, so the firmware would read a different layout. The patches keep them at their 32-bit sizes and assert it at compile time.

## What is not known

- Bulk transfers (pagelists) are not used by the audio driver; after 0004 they work on the Zero 2 W **[M]** (section "Bulk transfers (0004)"); on the Pi 4 **[U]** (check: `tools/bulk-test.sh probe`, then `-p full -r 2 run` and `abort`, with modules built from this tree).
- Whether the stock firmware offers the `echo` test service that `bulk-test` talks to **[U]** (check: `tools/bulk-test.sh probe`; the protocol is read in the vendor's BSD-licensed `vchiq_test.c`/`.h` **[R]**). Without it no bulk round trip can be made without extra hardware.
- HDMI output **[U]** (check: `dest=2` with a monitor that has speakers).
- The Zero 2 W **[U]** (check: the same load; its node matches, see above).
- 0004 on the board **[U]**: the Pi 4 runs a build with 0001–0004 and plays **[M]**, but the audio driver never takes the bulk path, so the 0004 code is loaded and not exercised.
- Start at boot through `kld_list` and through `loader.conf` **[U]** (check: `sysrc kld_list+="vchiq bcm2835_audio"`, cold boot and restart, `tools/boot-check.sh` before any manual load).

## Faults fixed in 0001

Read in `vchiq_kmod.c` **[R]**; built with `-Werror` and played on the Pi 4 **[M]**.

- **Barriers in `remote_event_signal`**: `wmb()` before `fired = 1`, a full-system `dsb(sy)` between writing `fired` and reading `armed` (the mirror of `remote_event_wait`), and `rmb()` after reading the doorbell in the interrupt handler.
- **Attach order**: the softc pointer and mutex exist before the interrupt handler; the handler polls only once `local->initialised` is set, the last step of `vchiq_init_state()`; a failed `vchiq_init()` fails the attach and releases the interrupt and both resources (before, a failure leaked the memory resource).

## Unloading (0003)

- **`vchiq` cannot be unloaded, by design** **[R]** (`vchiq_kmod.c`, `vchiq_2835_arm.c`, `vchiq_core.c`, `vchiq_arm.c`): the firmware gets the slot address over the mailbox and there is no message to take it back; the slot, recycle, sync and keepalive threads loop forever and cannot be stopped. Detach returns `EBUSY`, so `kldunload vchiq` fails with "Device busy" and nothing is torn down **[R]** (`kern/subr_bus.c`, `kern/kern_linker.c`). Pi 4 **[M]**: `kldunload vchiq` three times, `kldunload -f vchiq` once and `devctl detach vchiq0` once each fail, the console shows `vchiq0: cannot detach: the firmware keeps using the shared memory`, and `vchiq` stays loaded and keeps working (6 of 6 steps, `tools/cycle-test.sh refuse`). Removing `vchiq` takes a reboot.
- **`bcm2835_audio` unload** **[R]** (`bcm2835_audio.c` after 0003): the worker stops when idle and stops a running stream; the VCHI service is closed before `pcm_unregister`; a closed service handle is no longer released a second time; a reload reuses the existing `pcm` child instead of adding another. Before 0003 the first unload hung on the idle worker **[R]**. Pi 4 **[M]**, `tools/cycle-test.sh` after a reboot with no sound modules: 20 of 20 unload and load cycles with a 1 s tone on the jack after each (one `pcm` line in `/dev/sndstat` every time, callbacks growing); 5 of 5 unloads while a tone was playing, each followed by a reload and a tone that passed. During playback the unload went through every time and the player ended with an error (status 1) instead of blocking. No `vchi_service_close failed` and no other message from either driver besides attach and detach. A leak over the cycles is not measured **[U]** (check: `tools/cycle-test.sh -n 100 leak` with `vchiq` already loaded; the malloc type names come from `vmstat -m`, which prints Memory in bytes on 15.1 **[M]**; `-z` names are still **[R]**; the default warm-up is 5 reloads, since a cold board wires about +292 pages in its first 100 **[M]**).
- **`bcm2835_audio` detach in partial states** **[R]** (after the second version of 0003; built for arm64 and armv7 **[M]**, not loaded): detach works whatever step of attach or `delayed_init` failed. It drains the init hook and waits for `delayed_init` to finish, frees the driver's own sysctl context first, stops the worker, closes the service and disconnects only an instance that `vchi_initialise` set up, unregisters `pcm` only if it was registered. A close interrupted by a signal is retried every 10 ms for about 5 s; if it still fails, detach returns `EBUSY` and frees nothing. Behaviour on the board in these states **[U]** (check: a build that fails each step on purpose; a signal to `kldunload` during the close).
- Detach sends no `VC_AUDIO_MSG_TYPE_CLOSE` to the firmware, as in the original **[R]**; the effect is **[U]** (check: reload after a forced unload, Pi 4).

## Bulk transfers (0004)

Read in `vchiq_2835_arm.c`, `vchiq_core.c` and `compat/vchi_bsd.h` after 0004 **[R]**; built for arm64 and armv7 **[M]**. Run on the Zero 2 W **[M]**: `bulk-test.sh -p quick run` 40 of 40, `-p full -r 2 run` 336 of 336, `-a 5 abort` 5 of 5, `cycle-test.sh -n 20 cycles` 20 of 20, no `cannot load DMA map` in dmesg. The Pi 4 is not covered by this run.

- User pages go through one busdma tag with lowaddr `0x3fffffff`, `maxsegsz` and `boundary` of one page, so one segment per page; pages above 1 GiB are bounced, and the pagelist holds only bus addresses returned by busdma.
- Cache maintenance is `bus_dmamap_sync` on kernel mappings, not on the user address; a receive also syncs before the transfer so a bounce page copied back in full does not carry stale data to the user.
- Error paths free busdma memory with `bus_dmamem_free`; transmit pages are unheld at completion; a zero-byte completion no longer leaks the pagelist.
- A bulk is at most 16 MiB; the shared bounce pool can grow to 4096 pages (`MAX_BPAGES` in `arm64/arm64/busdma_bounce.c`).
- `smp_mb` is `mb()` (`dmb sy`); `msecs_to_jiffies` converts milliseconds through `tvtohz`.
- An aborted bulk is released: `abort_outstanding_bulks` clears `remote_data` only on the master side; on our side (slave) it holds the `BULKINFO_T`, which `vchiq_complete_bulk` frees once and then clears, so abort and normal completion cannot free it twice.
- The tail fragment of a short receive goes to the page where the data end, `pages[(offset + actual) / PAGE_SIZE]`, not to the last page of the pagelist; for `actual == length` the index is the same as before. That the firmware writes the tail relative to `actual` is **[U]** (check: a short echo with data ending on an earlier page).
- Held user pages are wired (`vm_page_unhold_pages` is `vm_page_unwire`, `vm_page.c`), so a leak shows in "pages wired down" **[R]**. Which pages lie above 1 GiB cannot be chosen from userland; a growing `total_bounced` of the busdma zone with lowaddr `0x3fffffff` (`hw.busdma.zone1` on the Pi 4 **[M]**) shows bouncing, but that zone is shared with other devices.
- Why the boundary: `_bus_dmamap_addseg` (`sys/kern/subr_busdma_bounce.c`, lines 478-481) merges a chunk into the previous segment when the physical addresses are adjacent, the sum fits `maxsegsz` and no boundary is crossed **[R]**. With `maxsegsz` of one page and no boundary, a buffer of at most one page that straddles two physically adjacent pages (offset + size <= 4096 + offset, e.g. 61 bytes at 4093, or 4096 at offset 3) came back as one segment; the callback expected two and failed with `EFBIG` **[R]**. Measured before the fix on the Zero 2 W: 31 of 40 quick cases, the 9 failing ones exactly of that shape, `cannot load DMA map for bulk data (27)` **[M]**. A buffer larger than one page never merges, because each following segment is a full page. The boundary of `PAGE_SIZE` makes `vm_addr_bound_ok` refuse the merge **[R]**; 40 of 40 afterwards **[M]**. The arithmetic lives in busdma, not in this repository, so there is no host test; the on-board quick profile covers the shapes.
- Wired growth **[M]**: about 13 MB after probe and 16.6 MB (+4260 pages) after the first run, not returned until reboot. It is the busdma bounce pool, not a leak: `bounce_bus_dmamap_create` adds up to `atop(maxsize) + 1` pages, capped by `MAX_BPAGES` 4096 (`busdma_bounce.c` 430-440), with `contigmalloc`; they are only added to the zone (`total_bpages++`, `subr_busdma_bounce.c:299`) and no code removes them, even after the tag is destroyed **[R]**. `hw.busdma.zone1.total_bpages` stays 4096 across further runs **[M]**. The size follows `VCHIQ_BULK_MAXSIZE` (16 MiB); a smaller maximum would shrink the reservation. `bulk-test.sh` therefore fails its wired check on the first run after boot (+4260 against 64); a warm-up run before the snapshot is **[U]** as the fix (not done). Later wired changes of +40 to +2000 pages between runs were not tied to the pool **[U]** (check: `memsnap.sh` around an idle interval).
- The first bulk transfer after boot grows the busdma bounce pool of that zone once, in `bounce_bus_dmamap_create` (up to `atop(maxsize) + 1` pages, at most `MAX_BPAGES`, never freed) **[R]**; on the Zero 2 W `hw.busdma.zone1.total_bpages` goes from 0 to 4096 and wired pages grow by +4260 in that run **[M]**. That is a pool, not a leak, so `tools/bulk-test.sh` runs an unmeasured warm-up first (`-c`, default 1). Zero 2 W after a reboot, first `-p quick run`: pool 4096 before and after, 40 of 40 transfers, wired +117 and +143 (two boots) against the limit of 64, so the check still fails there; the second run is +3 **[M]**. Two warm-ups give the same +117, and idle wired pages vary by about 100 in the first minutes after boot **[M]**; the cause of the remainder is **[U]** (check: `-w 256` on the first run, and the same run after 10 minutes idle).

## Known faults in the patched code

Read in the sources after 0001 to 0004 **[R]**; none of them affects playback on the Pi 4 so far.

- In the sound core, a failed `pcm_register` leaves the lock and condition variable from `pcm_init`, and a mixer created before it stays with its device node, because `pcm_unregister` is skipped.

## Faults fixed in 0003

Built into the patch, read in the sources **[R]**; the host cannot build the kernel code, so the board build and a reload run are **[U]** (check: `make` on the board, `tools/cycle-test.sh -n 100 leak`, `tools/boot-check.sh`).

- `vchi_service_close` (`vchiq_shim.c`): when a close that returned retry is repeated and the vchiq service is already gone, the call fails; the shim now looks the service up with `find_service_by_handle` and frees its `SHIM_SERVICE_T` and queue when it no longer exists. A service that still exists is left to its owner. A caller that gets retry and never calls again still keeps the structure.
- `vchiq_shutdown` (`vchiq_kern_lib.c`): takes `state->mutex` without the signal wait, so a signal while it waits for the mutex no longer returns retry with the instance kept (the later retry from a service removal is the next item). The retry loop in `bcm2835_audio` detach stays as a safeguard.
- `bcm2835_audio`: `vchi_service_open` fills a local handle; the handle goes into `sc->vchi_handle` with a release store only after a successful open, the callback reads it once with an acquire load and returns when it is not set, and `delayed_init` takes every queued message after publishing. A callback before the store no longer dequeues on an invalid handle, and no message is lost. The shim writes its handle before the open finishes, so a callback was possible but a plain store was unordered.
- `vchiq_shutdown_internal` (`vchiq_core.c`): it ignored the retry that `vchiq_remove_service` returns when a signal interrupts `down_interruptible(&service->remove_event)`, returned success, and `vchiq_shutdown` freed the instance while the service, still being removed by the slot handler thread, pointed to it (`service->instance`, used by `next_service_by_instance`, the bulk notify and `vchiq_blocking_bulk_transfer`). It now returns retry and the instance is kept for the next call. Reachable only when an instance still owns a service at disconnect and a signal is pending: `bcm2835_audio` closes its service before `vchi_disconnect`, so a normal detach finds none, but a failed close or the keepalive instance (`vchiq_release_instance`) can. A caller that does not retry now keeps the instance instead of leaving a dangling service. A repeated removal of a service that is half removed is **[U]** (check: `tools/cycle-test.sh -n 100 leak` and a reload with a signal sent during detach).
- `dev.pcm.<unit>.freebuffer`: the unit of `available_space` is bytes **[R]** (`bcm2835_audio.c`: starts at `VCHIQ_AUDIO_BUFFER_SIZE`, 10 packets of `VCHIQ_AUDIO_PACKET_SIZE` 4000; the worker takes `count` from `sndbuf_getready` and subtracts it, the COMPLETE callback adds the firmware count), so the description is right. It read "callbacks total" (copied) and the initial value was passed as the integer argument; it now reads "free space in the playback buffer, bytes".
