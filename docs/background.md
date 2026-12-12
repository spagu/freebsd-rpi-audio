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

## What the modules show on the Pi 3 B

Raspberry Pi 3 Model B Rev 1.2 (BCM2837), FreeBSD 15.1 GENERIC, modules built on the board from `bd51637` with no change for this board.

- Before loading: `/dev/sndstat` reads "No devices installed"; the node `mailbox@7e00b840` lists `brcm,bcm2836-vchiq` then `brcm,bcm2835-vchiq`, `reg` 0x7e00b840 size 0x3c, `interrupts` `<0 2>` **[M]** (`ofwdump -p /soc/mailbox@7e00b840`), the same as on the Zero 2 W.
- `make all SYSDIR=/usr/src/sys` builds both modules; `kldload` of both returns 0 **[M]**.
- `vchiq0: <BCM2835 VCHIQ> mem 0x7e00b840-0x7e00b87b irq 54 on simplebus0`, `vchiq: local ver 8 (min 3), remote ver 8.`, `pcm0: <VCHIQ audio> on vchiq0`; `/dev/sndstat` lists `pcm0: <VCHIQ audio> (play) default` **[M]**.
- `play-test.sh -o jack`: PASS, `fmt=0x10 ch=2 rate=48000`, callbacks +329, underruns +0, submitted +668000, retrieved +630040 **[M]**.
- `cycle-test.sh`: `refuse` 6 of 6, `-n 20 -o jack cycles` 20 of 20, `-n 5 -o jack playing` 5 of 5 **[M]**.
- `cycle-test.sh -n 100 leak`, run twice in a row: 100 of 100 cycles each time, malloc types `VCHI`, `busdma`, `bounce` and the zones flat, but wired pages +311 and then +155 against the limit of 64, so the verdict failed both times (108 of 109 checks) **[M]**. The board ran Wi-Fi and Bluetooth modules of other work during the runs and no idle or play-only control was taken, so whether the growth belongs to the reloads is **[U]** (check: `memsnap.sh` around the same time span idle, then around play-only runs, then a third and fourth `leak` run to see whether the delta keeps falling as it did on the cold board of the 0.1 warm-up measurement).
- The owner heard the sound on the jack **[M]**: `melody tune` and `melody tone 440 40` with `dest=1` and the mixer at 100; over the four plays callbacks reached 6101 with 1 underrun. At the default volume of 75 the first 7-second tune was not noticed. The mixer shows a left and a right value, but `bcmmix_set` keeps the left one only and the firmware gets one volume for both channels **[R]** (`bcm2835_audio.c`). HDMI (`dest=2`) was not tried.
- Start at boot, modules built from `e0aaa16` **[M]**: `make install` puts `vchiq.ko` and `bcm2835_audio.ko` into `/boot/modules` and both manual pages into `/usr/local/share/man/man4` (`man -w` finds them); with `kld_list="cywfm vchiq bcm2835_audio"` in `/etc/rc.conf` 3 of 3 restarts (`shutdown -r`) brought both modules up with nothing loaded by hand, `tools/boot-check.sh` 7 of 7 each time, `vchiq0` at dmesg line 256 and `pcm0` at line 260 in all three; after the third restart `boot-check.sh -p` 8 of 8 (tone: callbacks +129, underruns +0). `sound` is part of GENERIC, so `kld_list` needs no entry for it **[R]** (`boot-check.sh`, check "sound loaded"). The board was not powered off between the boots, and `loader.conf` was not tried.

## Why the code did not run on arm64

- `files.arm64` lists the VCHIQ files, but they do not compile for arm64 **[M]**: `dsb()` without an argument, `dcache_wbinv_poc`, `machine/fdt.h`, pointer-to-`int` casts **[R]**.
- Structures shared with the firmware held pointers and `long` **[R]**: `REMOTE_EVENT_T` (a `struct semaphore *`), `PAGELIST_T`, and the audio `write`/`complete` messages (`void *callback`, `void *cookie`). On LP64 they change size, so the firmware would read a different layout. The patches keep them at their 32-bit sizes and assert it at compile time.

## What is not known

- Bulk transfers (pagelists) are not used by the audio driver; after 0004 they work on the Zero 2 W **[M]** (section "Bulk transfers (0004)"). On the Pi 4 the build before the boundary fix hung the firmware at the first transfers of the quick profile **[M]**; the build with the fix hung at the first bulk after a passing probe **[M]** (section "The Pi 4 wedge of 6f4fdf8"); with `hw.vchiq.bulk_debug` one bulk passed and the second, whose bounce page lay at `0x3b366000` just below the VideoCore's memory, hung **[M]** (section "The Pi 4 run with `hw.vchiq.bulk_debug`"). With the data limit lowered to `0x31dfffff` every transmit and receive ends with a done message carrying the full count, but no receive has delivered its data **[M]**; the firmware writes the partial lines of a receive into the fragment buffer, but as zeros, while every data page lies below 1 MiB (section "The fragment buffer and the `verify` field") **[M]**; with the default limit a bulk whose bounce page lies above `0x31e00000` stops the firmware, at offset 0 too **[M]** (section "The Pi 4 runs with the count of the done message"). With every page above 16 MiB (`hw.vchiq.bulk_floor`) the first receive of the Pi 4 stopped the firmware; its data block lay at `0x31d87000`, between the firmware's `alloc-ranges` limit `0x30000000` and `0x31e00000`, so whether the echo works with every page above 16 MiB is still open **[M]** (section "Bulk data above a floor"); with the data limit `0x2fffffff` and the same floor the firmware keeps running and still returns no transmitted byte: its echo holds other memory contents that depend on the transmit page (a `0xdeadbeef` fill, zeros, `ff`, part of a symbol name), and a run with the floor at 256 MiB ended in a reset of the board **[M]** (section "The Pi 4 runs with the limit `0x2fffffff` and the floor"). Neither the data cache nor old contents of the transmit page explain it: with the block mapped uncached the echo is `00` while RAM at the entry's address holds the data, 0 of 248 bytes **[M]**; with page entries into a block whose words hold their own address (`bulk_debug` 3) the Zero 2 W reads every entry at the address in its low 30 bits, while the Pi 4 reads other RAM for all five entries tried (EL3 code, device tree strings, a kernel translation table, kernel data) and stops at the first transmit with an entry at `0x2c000000` **[M]**; the rule from entry to address on the Pi 4 was then measured (page number shifted left by 8, section "The entry form of the Pi 4 firmware"), and with entries of that form on the normal path bulk transfers pass on the Pi 4, 611 of 612 cases **[M]** (section "Bulk on the Pi 4 with entries of its form").
- Whether the stock firmware offers the `echo` test service that `bulk-test` talks to **[U]** (check: `tools/bulk-test.sh probe`; the protocol is read in the vendor's BSD-licensed `vchiq_test.c`/`.h` **[R]**). Without it no bulk round trip can be made without extra hardware.
- HDMI output **[U]** (check: `dest=2` with a monitor that has speakers).
- The Zero 2 W **[U]** (check: the same load; its node matches, see above).
- 0004 on the board **[U]**: the Pi 4 runs a build with 0001–0004 and plays **[M]**, but the audio driver never takes the bulk path, so the 0004 code is loaded and not exercised.
- Start at boot through `kld_list` works on the Pi 3 B over restarts **[M]** (section "What the modules show on the Pi 3 B"). A boot from power-off, the Pi 4 and the Zero 2 W **[U]** (check: `sysrc kld_list+="vchiq bcm2835_audio"`, power off and on, `tools/boot-check.sh` before any manual load). Start through `loader.conf` **[U]** (check: `vchiq_load="YES"` and `bcm2835_audio_load="YES"` with the serial console attached, then the same script).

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
- The client (`tools/bulk-test*.c`) queues bulks in callback mode and waits for the completion with a timed wait (`bulk-test-wait.c`, host-tested), because the blocking mode waits inside the driver and its alarm limited only the ioctl, not a close. A timeout in a configuration reply, a bulk or a close leaves the service open and stops the run (see the Pi 4 section below).
- Held user pages are wired (`vm_page_unhold_pages` is `vm_page_unwire`, `vm_page.c`), so a leak shows in "pages wired down" **[R]**. Which pages lie above 1 GiB cannot be chosen from userland; a growing `total_bounced` of the busdma zone with lowaddr `0x3fffffff` (`hw.busdma.zone1` on the Pi 4 **[M]**) shows bouncing, but that zone is shared with other devices.
- Why the boundary: `_bus_dmamap_addseg` (`sys/kern/subr_busdma_bounce.c`, lines 478-481) merges a chunk into the previous segment when the physical addresses are adjacent, the sum fits `maxsegsz` and no boundary is crossed **[R]**. With `maxsegsz` of one page and no boundary, a buffer of at most one page that straddles two physically adjacent pages (offset + size <= 4096 + offset, e.g. 61 bytes at 4093, or 4096 at offset 3) came back as one segment; the callback expected two and failed with `EFBIG` **[R]**. Measured before the fix on the Zero 2 W: 31 of 40 quick cases, the 9 failing ones exactly of that shape, `cannot load DMA map for bulk data (27)` **[M]**. A buffer larger than one page never merges, because each following segment is a full page. The boundary of `PAGE_SIZE` makes `vm_addr_bound_ok` refuse the merge **[R]**; 40 of 40 afterwards **[M]**. The arithmetic lives in busdma, not in this repository, so there is no host test; the on-board quick profile covers the shapes.
- Wired growth **[M]**: about 13 MB after probe and 16.6 MB (+4260 pages) after the first run, not returned until reboot. It is the busdma bounce pool, not a leak: `bounce_bus_dmamap_create` adds up to `atop(maxsize) + 1` pages, capped by `MAX_BPAGES` 4096 (`busdma_bounce.c` 430-440), with `contigmalloc`; they are only added to the zone (`total_bpages++`, `subr_busdma_bounce.c:299`) and no code removes them, even after the tag is destroyed **[R]**. `hw.busdma.zone1.total_bpages` stays 4096 across further runs **[M]**. The size follows `VCHIQ_BULK_MAXSIZE` (16 MiB); a smaller maximum would shrink the reservation. `bulk-test.sh` therefore fails its wired check on the first run after boot (+4260 against 64); a warm-up run before the snapshot is **[U]** as the fix (not done). Later wired changes of +40 to +2000 pages between runs were not tied to the pool **[U]** (check: `memsnap.sh` around an idle interval).
- The first bulk transfer after boot grows the busdma bounce pool of that zone once, in `bounce_bus_dmamap_create` (up to `atop(maxsize) + 1` pages, at most `MAX_BPAGES`, never freed) **[R]**; on the Zero 2 W `hw.busdma.zone1.total_bpages` goes from 0 to 4096 and wired pages grow by +4260 in that run **[M]**. That is a pool, not a leak, so `tools/bulk-test.sh` runs an unmeasured warm-up first (`-c`, default 1). Zero 2 W after a reboot, first `-p quick run`: pool 4096 before and after, 40 of 40 transfers, wired +117 and +143 (two boots) against the limit of 64, so the check still fails there; the second run is +3 **[M]**. Two warm-ups give the same +117, and idle wired pages vary by about 100 in the first minutes after boot **[M]**; the cause of the remainder is **[U]** (check: `-w 256` on the first run, and the same run after 10 minutes idle).

### The data tag limit (`hw.vchiq.bulk_lowaddr`)

A test-only loader tunable of 0004, read-only sysctl, default `0x3fffffff` (`VCHIQ_DMA_LOWADDR`, so the default build behaves as before). It is the `lowaddr` of the busdma tag of bulk data only; the pagelist tags and the slots tag keep `VCHIQ_DMA_LOWADDR`. The tag is created once at attach, so the value is read at module load (`kenv` before `kldload`). A value above `0x3fffffff` or below `0x1000000` is replaced by the default with a console line, and the sysctl then shows the default; a value that differs from the default prints `vchiq: bulk data lowaddr 0x... (test tunable)` once at attach. The callback check `ds_addr + ds_len - 1 > VCHIQ_DMA_LOWADDR` stays valid, since the limit is never above it.

busdma facts **[R]** (releng/15.1 `sys/kern/subr_busdma_bounce.c`, `sys/arm64/arm64/busdma_bounce.c`): `alloc_bounce_zone` reuses an existing zone only when the tag's alignment fits and `lowaddr >= zone->lowaddr` (lines 173-181), so a tag with a lower `lowaddr` than every zone gets a zone of its own (`hw.busdma.zoneN`, `lowaddrid` = its `lowaddr`); a tag with a higher `lowaddr`, such as the pagelist tags created later, reuses the lower zone. Its pages come from `contigmalloc(..., 0ul, bz->lowaddr, PAGE_SIZE, 0)` (`alloc_bounce_pages`, lines 285-290), so they lie below the zone's `lowaddr`. `bounce_bus_dmamap_create` (arm64) allocates the zone and grows its pool when the map is created. The armv7 file `sys/arm/arm/busdma_machdep.c` was not read for this **[U]** (check: read `alloc_bounce_zone` there).

Zero 2 W **[M]** (three boots, `vchiq.ko` and `bcm2835_audio.ko` built on the board with `-Werror` from this tree, loaded from the build directory):
- Default, no `kenv`: sysctl `1073741823` (`0x3fffffff`), no extra line at attach, `-M 1 -x` 4 of 4, `-p quick run` 40 of 40 transfers, `hw.busdma.zone1.lowaddr` `0x3fffffff`, `total_bpages` 4096. The wired check of `bulk-test.sh` failed (+126 pages against 64), the known first-run growth, so the script ended "3 of 4 passed" with all 40 transfers passing.
- `kenv hw.vchiq.bulk_lowaddr=0x31dfffff`: sysctl `836763647`, attach line `vchiq: bulk data lowaddr 0x31dfffff (test tunable)`, `-M 1 -x` 4 of 4, quick 40 of 40 (same wired failure, +138), a separate zone `hw.busdma.zone1.lowaddr` `0x31dfffff` with `total_bpages` 4096 next to `zone0` (`0xffffffff`, 3 pages). With `bulk_debug` on during the quick run, 138 of 138 page entries that busdma bounced decode to a bounce page that ends at or below `0x31dfffff` (highest end `0xd3c8fff`).
- Invalid `0x7fffffff`: console line `vchiq: hw.vchiq.bulk_lowaddr 0x7fffffff is outside 0x1000000..0x3fffffff, using 0x3fffffff`, sysctl `1073741823`, zone `0x3fffffff`, `-M 1 -x` 4 of 4.
- Limit of this check: the Zero has about 443 MB of RAM, all below `0x31dfffff`, so the run proves the plumbing (tunable, zone, bounce pages low), not that a page the Zero could not reach is moved. Bounce happens on the Zero for user pages far below the limit (e.g. user page `0x1a4aa000`, bounce page `0xd2f6000`); why is explained in the section "Why busdma bounces pages far below lowaddr" below. The `bulk-test.sh` line "bounce pages used in the 1 GiB zone" read the zone with the default limit and so read 0 when the data zone was lower; the script now reads `hw.vchiq.bulk_lowaddr` and takes the zone whose `lowaddr` equals it (the line then says "in the zone with lowaddr 0x..."), which is **[U]** on a board (check: run with the tunable set, the line must show the zone's `total_bounced` change).

### The Pi 4 hang of the quick profile (before the boundary fix)

Measured on the Pi 4 with the build before the boundary fix **[M]**: `probe` 3 of 3, then `bulk-test.sh -p quick run` hung at its first transfers. The client's main thread sat in `vchiq_close_service` (`down_interruptible` on `remove_event`), the completion thread in its own wait; the 10 s limit of the client never fired; `kill -INT` left the process in state `DE`; wired pages +~100 MB, `VCHI` in use 7 to 11. About 50 s later the property mailbox timed out (`mbox0: timeout waiting for message on chan 8`, `response channel mismatch`) and the board needed a power cycle. The Zero 2 W with the same build and sequence returned 9 EFBIG as `EIO` and went on. What the code of the patched tree (0001 to 0004 on releng/15.1) allows, read in the sources **[R]**:

- **The waits that cannot end.** `vchiq_close_service` waits for the firmware to answer the close, with no limit (`vchiq_core.c:3200`); only a signal ends the wait. At the exit of a process `vchiq_close` waits for every service of the instance with a plain `down(&service->remove_event)` (`vchiq_arm.c:1284`), which ignores signals: this is the `DE` state, and it lasts as long as the firmware does not answer the close. The old client had no limit on its close (the alarm covered only the bulk ioctl) and ran its transfers in blocking mode, so no limit of the client could have fired in a close. This explains why the process hung and could not be killed; it does not explain why the firmware stopped answering. Not changed in the kernel: giving up the wait would free the instance under a service the slot handler still uses, the same hazard as in the `vchiq_shutdown_internal` fault of 0003.
- **A bulk that fails to map is never queued.** `create_pagelist` unwinds in reverse order and returns an error before `vchiq_bulk_transfer` reaches `queue_message` (`vchiq_core.c:3368`, the `unlock_error_exit` path); `vchiq_prepare_bulk_data` frees the `BULKINFO_T`; the caller returns `VCHIQ_ERROR` (`EIO`), and in blocking mode `vchiq_ioctl` frees its waiter. EFBIG, which the boundary fix removes, takes this path, so after the fix it is not an error source for page-straddling buffers. A failure of `queue_message` before the message is published (no slot, signal) goes to `cancel_bulk_error_exit` (`vchiq_core.c:3440`), which frees the pagelist: nothing was sent, so the firmware cannot use it.
- **No failure after the message is published frees memory.** After `queue_message` succeeds (`vchiq_core.c:3405`) the function has no error exit. The bulk is released by `BULK_RX_DONE`/`BULK_TX_DONE`, or, on our side (slave), by `abort_outstanding_bulks` only after the firmware's `CLOSE` arrived (`vchiq_core.c:2989`; our own close does not abort, `vchiq_core.c:2942` needs `is_master || close_recvd`). The firmware, as master, performs a transfer in `resolve_bulks` when it holds both halves and sends the done message afterwards, so no DMA is running when it has answered the close (the master side is **[U]**: it is firmware, not read). A signal during the wait (`down_interruptible(&bulk_waiter->event)`, `vchiq_core.c:3430`) leaves the bulk queued with its pages held, and the ioctl returns `EINTR`; they are released later by the done message or by the abort. This is the safe direction, at the price of wired pages for as long as the firmware does not answer.
- **The tail index came from the firmware.** `free_pagelist` indexed `pages[(offset + actual) / PAGE_SIZE]` with the `actual` of the done message. A count above the length would read past the page array; `actual` is now limited to the length of the pagelist (`vchiq_2835_arm.c:717`). Not the cause of the hang (it needs a wrong firmware count), but it was the one place where firmware data indexed kernel memory.
- **Address translation.** `bcm283x_armc_to_vcbus` maps only ARM addresses below 1 GiB on the BCM2711 (to `0xC0000000`) and returns any other address unchanged (`bcm2835_vcbus.c:240`) **[R]**, so a page above 1 GiB would have gone to the VideoCore as a low address. The patched code cannot reach that: the data tag has lowaddr `0x3fffffff`, busdma bounces what lies above, and the callback refuses a segment whose end is above it (`vchiq_2835_arm.c:493`) **[R]**. The pagelist and the fragments come from tags with the same lowaddr. Whether the pages busdma picked as bounce pages lie below 1 GiB on the Pi 4 is **[R]** (`contigmalloc` with `high` = lowaddr, `subr_busdma_bounce.c:290`) but not measured.
- **Cache order.** Data is synced before the pagelist (`PREREAD|PREWRITE` for a receive, `PREWRITE` for a transmit), both before `queue_message`, which ends in `wmb()`; the done side syncs `POSTREAD|POSTWRITE` before the fragments are copied over the partial lines **[R]**. With `PREREAD|PREWRITE` busdma runs only the `PREWRITE` branch for bounce pages (copy and write back, `busdma_bounce.c:1049`); the stale lines it leaves are invalidated by the `POSTREAD` step. This is also what the Zero 2 W exercised; it differs on the Pi 4 only in that more user pages lie above 1 GiB, so more transfers bounce.
- **Fragments.** The fragment size of the kernel is `2 * g_cache_line_size` = 128 bytes on arm64 (`vchiq_2835_arm.c:177`) and the firmware finds a fragment by `PAGELIST_READ_WITH_FRAGMENTS + index`; that the firmware of the Pi 4 uses the same fragment size and the same head and tail rule as the firmware of the Zero 2 W **[U]** (check: a short unaligned receive on the Pi 4, step 4 below). Only a receive with an unaligned start or end uses fragments; the transmit steps of the procedure do not.
- **What the code does not decide.** Nothing in the kernel path above queues a bulk with a wrong address, and the Zero 2 W ran the same sequence (EIO from the map, then close) without a hang. The firmware of the Pi 4 is a different build; whether it stops answering when a service with a pending request of its own (the echo service has queued its receive after the configuration message) is closed, or when a bulk request is never sent, is **[U]**. The procedure below is therefore built so that the first steps close a service with nothing pending.

### Bulk test on the Pi 4, procedure (not run yet)

For the owner and the tester, after a power cycle; loading modules on the Pi 4 needs the owner's approval in that session. Build `vchiq.ko` and `bulk-test` from this tree (the client builds from the eight `tools/bulk-test*.c` files, see the head of `tools/bulk-test.c`). `-t` limits every wait of the client (configuration reply, end of a bulk, close); on a timeout the client leaves the service open, prints `stopped: ...` and exits 1. Every step runs in the background under an external limit and is watched; none of it changes `/etc/rc.conf`, `/boot/loader.conf` or `/boot/modules`.

1. Before: `tools/boot-check.sh`; `dmesg | tail -n 20`; `sysctl hw.busdma | grep -E 'lowaddr|total_bpages'`; `vmstat -m | grep -i -E 'vchi|vcpagelist'`; `vmstat -s | grep wired`.
2. Probe: `timeout -k 5 60 sh tools/bulk-test.sh -t 5 probe`. Expect `probe: 1 of 1` and `probe: 3 of 3` was **[M]**. Then `dmesg | grep -c 'mbox0'`: no new line.
3. One small transmit with nothing pending at the close: `timeout -k 5 60 ./bulk-test -m run -p quick -M 1 -x -t 5 -v > /tmp/bt.out 2>&1 &`, then every 2 s `tail -n 3 /tmp/bt.out; dmesg | tail -n 3 | grep mbox0` until the process ends or 50 s have passed. `-M 1` leaves the four cases of one byte (offsets 0, 3, 63, 4093, one page each), `-x` sends only (no echo). Expect `run: 4 of 4 passed`. A hang here, with the firmware stopping on a single one-page transmit, points to the address or cache side (list above), not to the close.
4. The same with the echo: drop `-x` (receive follows; an unaligned receive uses fragments). `run: 4 of 4 passed`.
5. Escalate one step at a time, each as in step 3 (without `-x`, then with it if a step fails, to tell receive from transmit): `-M 64` (12 cases), `-M 100`, `-M 4097` (adds the shapes that straddle a page boundary, the ones that gave EFBIG), `-M 65541` (several pages), the quick profile without `-M` (40 cases, up to 1 MiB), then `-p full -r 2` (336 cases, up to 8 MiB). The external limit is cases x 2 x `-t` plus 20 s. After every step: `dmesg | grep mbox0` shows nothing new, `vmstat -m | grep -i vchi` and the wired count have not grown beyond the bounce pool of the first run (about +4260 pages once, **[M]** on the Zero 2 W).
6. Last: `tools/bulk-test.sh -a 5 abort` (closes a service with a bulk pending, the sequence that is **[U]** on this firmware), then `tools/cycle-test.sh -n 20 cycles`.
7. Stop at the first failure or at the first `mbox0` line. A process stuck in `DE` is not freed by `kill -9`: its close waits for the firmware (`vchiq_arm.c:1284`), so the board needs a power cycle, which only the owner does. Keep the output files and `dmesg` for the report.

### The Pi 4 wedge of 6f4fdf8 (build with the boundary fix)

Measured on the Pi 4 (BCM2711, more than 1 GiB of RAM), after a clean power cycle **[M]**: audio works (`refuse` 6 of 6, `cycles` 20 of 20, `playing` 5 of 5), `bulk-test.sh probe` 3 of 3 (the echo service opens and answers the configuration message). The first bulk, `bulk-test -m run -p quick -M 1 -x -t 5 -v` (one byte at offset 0, one page, transmit only), timed out after 5 s; then `mbox0: timeout waiting for message on chan 8` and `response channel mismatch` repeated (the VideoCore no longer answers the property channel) and the board did not reboot. Before the run `hw.busdma.zone1.total_bpages` was 5; wired pages grew by 4446 during it, which is the bounce pool growing (4091 pages to reach 4096) **[M]**. The same build on the Zero 2 W passes (quick 40 of 40, full 336 of 336, abort 5 of 5) **[M]**. A timeout, not a failed map, means the pagelist was built and the message was queued (a failed map returns `EIO` before the queue, see the section above).

Review of what the VideoCore receives, Pi 4 against Zero 2 W **[R]** (patched tree: 0001 to 0004 on releng/15.1):

- **Translation.** `PHYS_TO_VCBUS` is `bcm283x_armc_to_vcbus` (`bcm2835_vcbus.h:77`, `bcm2835_vcbus.c:218`). For the Pi 4 the root compatible `brcm,bcm2711` selects `bcm2838_memmap` (`bcm2835_vcbus.c:117`, `:169`): ARM `0` to `0x3fffffff` maps to bus `0xC0000000` (`BCM2838_VCBUS_SDRAM_BASE` is `BCM2835_VCBUS_SDRAM_UNCACHED`, `bcm2835_vcbus.h:53`), the Zero 2 W (`brcm,bcm2837`) uses the same base. That is the `dma-ranges` of `/soc` measured on the board (bus `0xc0000000` to CPU 0, 1 GiB) **[M]**, so the translation matches the device tree; the tree code does not read `dma-ranges`, it has the table, and the two agree. An address outside the table is returned unchanged (`:234-238`), so a page above 1 GiB would reach the firmware as a low address; 0004 cannot produce one (next two items).
- **Data pages.** One tag for all bulks, lowaddr `0x3fffffff`, alignment 1, boundary one page (`vchiq_2835_arm.c:249`). busdma bounces what lies above lowaddr, and the callback refuses a segment whose last byte is above it (`vchiq_2835_arm.c:559`), so every page entry is below 1 GiB and translated by the same function as the pagelist. Bounce pages come from `contigmalloc(..., 0, bz->lowaddr, PAGE_SIZE, 0)` (`subr_busdma_bounce.c:285-289`), below lowaddr too. On a Zero 2 W (512 MB, nothing above lowaddr) a 1-byte buffer is bounced as well: `cacheline_bounce` (`busdma_bounce.c:185`) bounces any buffer whose start or length is not a cache line multiple, whatever its address **[R]**. So bouncing is exercised on the Zero, but there the user page is always below 1 GiB; a page above 1 GiB is the case only the Pi 4 has, and it uses the same code path (`must_bounce`, `add_bounce_page`).
- **Pagelist memory.** `bus_dmamem_alloc` on a tag with lowaddr `0x3fffffff`, alignment `PAGE_SIZE`, `BUS_DMA_COHERENT` (`vchiq_2835_arm.c:625`, `:641`). On a non-coherent tag that is uncacheable memory (`busdma_bounce.c:516-523`), and it takes `kmem_alloc_attr_domainset(..., 0, lowaddr, attr)` (`:582`), so the pagelist lies below 1 GiB on both boards (Zero reference values below: phys `0x9b49000`, `0x1ac8c000`). Its bus address comes from `vchiq_dmamap_cb` (`vchiq_2835_arm.c:151-159`), `PHYS_TO_VCBUS(segs[0].ds_addr)`, the same function as the data; the pagelist is not above the window and its offset is the same as the data's. The pagelist is an own allocation per bulk, never a bounce page (memory from `bus_dmamem_alloc` does not bounce, `busdma_bounce.c:210`).
- **Entry and message format.** `addrs[]` holds `bus address | (run - 1)` with the run count in the low 12 bits (`pagelist_load_cb`), a 32-bit word with the page number in bits 31 to 12; the window `0xC0000000` to `0xFFFFFFFF` fits. The message payload is `{ (int)bus address of the pagelist, size }` (`vchiq_core.c:3398`); `bulk->data` is the pagelist bus address, set in `vchiq_prepare_bulk_data`. Nothing is truncated: no address is above `0xFFFFFFFF`.
- **Pool size.** Zone 1 existed on the Pi 4 with 5 pages (another device with the same lowaddr); our tag reuses it (`alloc_bounce_zone` takes any zone whose lowaddr is not above ours, `subr_busdma_bounce.c:172-178`) and the first map add up to `maxpages - total` = 4091 pages (`busdma_bounce.c:432-445`). The wired growth of 4446 fits that; had `contigmalloc` failed for part of them the map would fail with `ENOMEM` and the bulk would not have been queued.

**Result of the review: no address, bit-width or translation fault was found in the path to the firmware for BCM2711; no fix was made.** What is left, none of it decided by the code **[U]**: the Pi 4 firmware's behaviour on a bulk to the echo service (it may expect something the Zero's firmware does not, for example the service's own configuration size), a page above 1 GiB reaching the firmware through the bounce page, cache or alias behaviour of the `0xC0000000` window on BCM2711, or a firmware that stops for a reason that is not an address (for example a transmit with no matching receive). The review cannot tell these apart; a measurement can.

**Debug sysctl** `hw.vchiq.bulk_debug` (0 by default, also a loader tunable; `patches/0004`): when 1, `vchiq_prepare_bulk_data` prints before the message is queued (so the lines are in the console and `dmesg` even if the VideoCore dies right after): `vchiq bulk: tx|rx pagelist phys P bus B (in|ABOVE the low GiB) length L type T offset O pages N; message data D size S`, then per entry (at most 16) `addrs[i] raw R: bus B phys P (user page U), n pages, k bounced`. `phys` is the entry decoded back to an ARM address, `user page` the page of the user buffer, `bounced` the pages for which they differ. When the bulk ends, `vchiq_complete_bulk` prints before `free_pagelist`: `vchiq bulk: done rx|tx pagelist bus B length L actual A (BULK_RX_DONE|BULK_TX_DONE|aborted, no done message)`. `actual` is the count from the done message (`vchiq_core.c` stores `*(int *)header->data` in `bulk->actual` on `VCHIQ_MSG_BULK_RX_DONE` for a local receive and `VCHIQ_MSG_BULK_TX_DONE` for a local transmit) **[R]**; -1 (`VCHIQ_BULK_ACTUAL_ABORTED`) means no done message arrived. `B` matches the `bus` of the header line of the same bulk.

Reference values, Zero 2 W (build with the debug code, sysctl on) **[M]**: `-M 1 -x` 4 of 4, `-M 1` 4 of 4, `bulk-test.sh -p quick run` 40 of 40 transfers (146 bulk headers in the run, no `ABOVE`, no `cannot load`, no `mbox0` line). Examples: a 1-byte transmit at offset 0: pagelist phys `0x1ac8c000` bus `0xdac8c000` (= phys + `0xC0000000`), length 1, type 0, offset 0, one page, message data `0xdac8c000` size 1; entry `raw 0xca6f7000: bus 0xca6f7000 phys 0xa6f7000 (user page ...), 1 pages, 1 bounced`; a receive has type 2 (`PAGELIST_READ_WITH_FRAGMENTS`) when its start or end is not on a cache line, and its pagelist phys is again below `0x40000000`. A 1 MiB bulk at offset 4093: 258 pages, first and last entry bounced (partial cache line), the 256 pages between not (`user page` equals `phys`); of 773 page entries printed in the quick run 210 were bounced. The pool of the 1 GiB zone is 4096 after the first bulk, as before.

### The Pi 4 run with `hw.vchiq.bulk_debug` (build fea93dd)

Measured on the Pi 4 (8 GB, booted through UEFI), on a fresh power cycle, modules loaded from the build directory, sysctl on, no console attached; the script wrote `dmesg` to disk every 2 s **[M]**:

- `bulk-test.sh -t 5 probe`: 3 of 3, bounce pool of the 1 GiB zone 5 before and after.
- `bulk-test -m run -p quick -M 1 -x -t 5 -v`: **1 of 2**, then `stopped: the firmware did not answer in 5 s`. The client ended in state `DE` (`sema cv`), as the procedure expects after a timeout.
- Bulk 1, 1 byte, offset 0, passed: `pagelist phys 0xc3000 bus 0xc00c3000 (in the low GiB) ... type 0 offset 0 pages 1; message data 0xc00c3000 size 1`, entry `raw 0xc00e1000: bus 0xc00e1000 phys 0xe1000 (user page 0x10fe16000), 1 pages, 1 bounced`.
- Bulk 2, 1 byte, offset 3, hung: `pagelist phys 0x7e01000 bus 0xc7e01000 (in the low GiB) ... type 0 offset 3 pages 1; message data 0xc7e01000 size 1`, entry `raw 0xfb366000: bus 0xfb366000 phys 0x3b366000 (user page 0x10fe18000), 1 pages, 1 bounced`. Within the next seconds `mbox0: timeout waiting for message on chan 8`, `response channel mismatch` and `bcm2835_cpufreq0: can't set clock rate` repeated (25 `mbox0` lines). ssh over Wi-Fi kept working; the VideoCore did not recover.
- After the hang: zone 1 `total_bpages` 4096, `active_bpages` 1 (the page of bulk 2, still held).

Every check of the previous procedure holds for both bulks: pagelist below `0x40000000`, `bus` = `phys + 0xC0000000`, message data equal to the pagelist bus address, entry below `0xC0000000 + 0x40000000`, user page above 1 GiB and bounced. So the translation is right, and what differs between the passing and the hanging bulk is the bounce page and the offset.

Memory map of this board **[M]**: `/memory@0` starts with `0` to `0x3b400000` (the rest of the first GiB is the VideoCore's); `vm.phys_segs` ends the first GiB with `0x39f47000`–`0x3b350000` and `0x3b360000`–`0x3b400000`, a 64 KiB hole between them. The bounce page of bulk 2 (`0x3b366000`) lies in the last 640 KiB segment, just below the VideoCore's memory; the page of bulk 1 is near the bottom of RAM. On the Zero 2 W the reference bounce page was `0xa6f7000`, also far from the top.

Two explanations remain, and one sample of each cannot tell them apart **[U]**:

1. **Address.** The firmware of this board cannot use (or overwrites, or guards) the RAM directly below its own region, so a bulk whose page lies there never completes. Check: keep the bounce pages away from the top of the low GiB (for example a lower `lowaddr` of the data tag, `0x31dfffff`, the end of the large segment) and repeat `-M 1 -x`: offsets 3, 63 and 4093 pass if this is the cause.
2. **Offset.** The firmware of the Pi 4 stops on a transmit whose start is not cache-line aligned (offset 3), which the Zero's firmware accepts. Check: the same run with the bounce pages kept low; if offset 3 still hangs while its page is low, the offset is the cause.

### The Pi 4 run with `hw.vchiq.bulk_lowaddr=0x31dfffff` (build 7b0ef84)

Measured on the Pi 4 after a power cycle, `kenv hw.vchiq.bulk_lowaddr=0x31dfffff` and `kenv hw.vchiq.bulk_debug=1` before `kldload` of `vchiq.ko` from the build directory (`bcm2835_audio.ko` not loaded) **[M]**:

- Attach: `vchiq: bulk data lowaddr 0x31dfffff (test tunable)`, sysctl `836763647`. The first bulk created a zone of its own, `hw.busdma.zone3.lowaddr` `0x31dfffff` with `total_bpages` 4096, next to zone 1 (`0x3fffffff`, 5 pages) and zone 2 (`0x3c000fff`, 190 pages, another device).
- `bulk-test.sh -t 5 probe`: 3 of 3.
- `bulk-test -m run -p quick -M 1 -x -t 5 -v`: **4 of 4**, no `mbox0` line. Bounce pages `0xe337000`, `0xa5f6000`, `0xca8a000`, `0xca0a000`, all far below `0x31dfffff`; offset 3 passed with its bounce page low. Explanation 1 of the previous section (a page next to the VideoCore's region) fits; offset 3 alone (explanation 2) does not. One transmit per offset, so this is a sample, not proof.
- Echo (step 4 of the procedure, receive after transmit): `-M 1` **0 of 4**, `-M 4096` **0 of 24**, `-M 64` **3 of 12**. Every receive completed: no timeout, no `mbox0` line, no `ABOVE`, no `cannot load`. The data were wrong. The three that passed are 1-byte cases whose expected byte is `ff`, a value the failing cases also returned, so they count as chance, not as working receives.
- What came back (client with the byte dump, see `bulkDiffBytes`): the aligned 64-byte receive at offset 0 (type 1, no fragments) returned the poison `5a` unchanged; receives with fragments (type 2) returned `ff ff ...`, `00 00 ...` or unrelated bytes such as `03 00 f9 00`.
- `/dev/mem` after the `-M 64` run, the bounce pages of the 64-byte case at offset 0: the transmit page `0xe2b8000` holds the transmitted pattern; the receive page `0xe23f000` holds `5a` in its first 64 bytes. busdma `POSTREAD` invalidates the bounce page before it copies, so the copy read RAM, and RAM held the poison that `PREWRITE` had put there. The firmware did not write the receive bounce page before the done message. Whether it wrote somewhere else, wrote later, or sent nothing (done with `actual` 0) is **[U]**. Check: `bulk_debug` now prints `actual` of the done message (`vchiq bulk: done ...`); repeat `-M 64`.
- All user pages of this run were above `0x31dfffff`, so every page entry was a bounce page. The default `0x3fffffff` would bounce them too (on this board they lie above 1 GiB). The receive fault therefore does not come from the lower limit itself; whether it also happens with the default limit is **[U]**, since vchiq cannot be unloaded and the check needs another power cycle.

**Caution, measured:** reading `/dev/mem` past the end of a `vm.phys_segs` segment (a scan that read 1 MiB blocks over `0x7ef0000`–`0x7f10000`, a gap between segments) reset the Pi 4 at once, with no panic line in `/var/log/messages`. A scan of memory on this board must stay inside `vm.phys_segs`.

No change was made to 0004 for the limit: the transmit side holds with low bounce pages, but no receive has worked on the Pi 4 yet, so the default stays `0x3fffffff` until a receive passes.

### The Pi 4 runs with the count of the done message (build 8d8b2fd)

`hw.vchiq.bulk_debug` now also prints `vchiq bulk: done ...` with the count of the done message. Two runs on the Pi 4, each after a power cycle, `vchiq.ko` from the build directory, `bcm2835_audio.ko` not loaded, `bulk-test -m run -p quick -M 64 -t 5 -v` **[M]**:

- **With `kenv hw.vchiq.bulk_lowaddr=0x31dfffff`**: 0 of 12 passed, the same data as before (64 bytes at offset 0, type 1: `5a` poison; type 2 receives: `00`). The firmware did not stop: 24 of 24 bulks ended with a done message, no `mbox0` timeout, no `ABOVE`, no `cannot load`. Every count is the full length: 12 of 12 transmits `BULK_TX_DONE` with `actual` = length (1, 61, 64), and 12 of 12 receives `BULK_RX_DONE` with `actual` = length. Example, 64 bytes at offset 0: transmit bounce page `0xd4000`, receive bounce page `0xd5000` (user pages above 4 GiB, both bounced); the receive reported `actual 64`. So the firmware reports every receive as complete with every byte, while the receive bounce page keeps what `PREWRITE` put there (the previous run's `/dev/mem` reading). The firmware did not send `actual` 0; it said it wrote, and the page did not change. Where the bytes went is **[U]**.
- **Without `kenv`** (default `0x3fffffff`): 0 of 1, `stopped: the firmware did not answer in 5 s`. The first bulk, a 1-byte transmit at offset 0, got bounce page `0x39f45000` and no done line followed; `mbox0: timeout waiting for message on chan 8` and `response channel mismatch` repeated (23 timeouts), the client stayed in `DE` (`sema cv`), zone 1 (`0x3fffffff`) held 1 active page of 4096. The receive question for the default limit stays **[U]**: the firmware stopped before the first receive.
- `vm.phys_segs` of that boot: `0x7f10000`–`0x31e00000` is the last large segment of the first GiB; above it RAM comes in small pieces up to `0x3b400000` (`0x3398a000`–`0x39f2d000`, a few pages near `0x39f3x000`, `0x39f44000`–`0x39f46000`, `0x39f47000`–`0x3b350000`, `0x3b360000`–`0x3b400000`). The page that stopped the firmware, `0x39f45000`, lies in the two-page segment `0x39f44000`–`0x39f46000`; the earlier one, `0x3b366000`, in the last segment. Both are above `0x31e00000`; no bulk of these runs whose pages were below it stopped the firmware (offsets 0, 3, 63, 4093); the section "Bulk data above a floor" has the first bulk with a page below it that did. Offset 0 stopped it here, which again rules out the offset as the cause.

What follows from the two runs **[M]**, and what is left **[U]**:

1. A transmit or receive with a page between `0x31e00000` and `0x3b400000` stops the Pi 4's firmware (two of two such bulks), and with the pages of those runs, all far below `0x31e00000`, it does not (no bulk of the two runs with `0x31dfffff` stopped it: `-M 1 -x`, `-M 1`, `-M 4096` and `-M 64` before, 24 of 24 here); a block just below `0x31e00000` did stop it (section "Bulk data above a floor"). `0x31e00000` is where the loader put the kernel, not a firmware bound (next section).
2. A receive with low pages completes with the full count but the data do not reach the bounce page; they do not reach any other RAM the ARM manages either, through any window (next section) **[M]**. Why is not explained yet **[U]**. Candidates the code can check: the fragment and cache-line handling of the receive types 1 and 2 on BCM2711, the alias the firmware writes through (`0xC0000000` versus an uncached window), or a receive the firmware runs into a different address than the pagelist holds. Check: `/dev/mem` within `vm.phys_segs` around the receive bounce page and the pagelist right after a `BULK_RX_DONE`, with the client stopped before `POSTREAD`.

### Where the received data go (Pi 4, builds ec15c34 and edaf31a)

`hw.vchiq.bulk_debug` 2 checks a receive in `free_pagelist`, before busdma syncs it: the pagelist as it is then, the first 16 bytes of the first data page read from RAM (its cache lines invalidated, the page is a bounce page) at once and again 200 ms later, and a scan of RAM for the first 16 bytes of the last transmit. The scan reads `phys_avail`: every byte below 1 GiB, and above 1 GiB the receive's page offset in every page. `hw.vchiq.bulk_alias` sets the top two bits of the data page addresses (default: the `0xC0000000` window) and is read for every bulk. Pi 4, `kenv hw.vchiq.bulk_lowaddr=0x31dfffff` and `hw.vchiq.bulk_debug=2` before `kldload` of `vchiq.ko` from the build directory, `bulk-test -m run -p quick -M 64 -t 30 -v` **[M]**:

- Boot 1 (`ec15c34`), the board up 17 minutes and nothing loaded: `vm.phys_segs` the same as on the boot of the previous sections (`0x7f10000`–`0x31e00000`, then `0x3398a000`), so `0x31e00000` held over two boots with the same files.
- Default window: **0 of 12**. All 24 bulks ended with a done message whose count is the full length; no `mbox0` line. In 12 of 12 receives the pagelist after done is unchanged (length, type, offset, `addrs[0]`), and the receive bounce page holds the poison `5a` at done and 200 ms later. Of the 7 receives with a head of 16 bytes or more, each scan found the transmitted bytes only on that bulk's transmit bounce page.
- Same load, `hw.vchiq.bulk_alias` 1, 2 and 0 in turn (no reboot): 0 of 12, 2 of 12, 4 of 12, and no stop. Every pass is a 1-byte receive whose expected byte `ff` was already in the fragment buffer; the 64-byte receive at offset 0 (type 1, no fragments) is `5a` with every window. With window 2 the receives with fragments returned `ff ff ...` instead of `00 ...`. That the firmware wrote those `ff` is **[U]**; with the default window it writes `00` into poisoned fragment buffers (section "The fragment buffer and the `verify` field"), window 2 was not repeated with the poison.
- Boot 2 (`edaf31a`, warm reboot, default window, scan above 1 GiB as well): **0 of 12**, the bounce pages `5a` again. For each scanned receive the scan found the transmit bounce page, the transmit user page (above 4 GiB, at the expected offset) and up to two pages that are none of them. Each of those (`0x42003`, `0x4403f`, `0x4a000`, `0x4c003`, `0x4e03f`, `0x7f2803f`, `0x7f30003`, `0x7f3203f`) is a bounce page of a bulk of the boot before, which the warm reboot left in RAM; the test uses the same seed for a case in every run.

What follows **[M]**: on the Pi 4 the firmware answers a receive with `BULK_RX_DONE` and the full count but does not write the echo into the receive page, not later (200 ms), not anywhere else in the RAM the ARM manages (`phys_avail` below 1 GiB, and at the page offset above it), and not through any of the four windows of the bus address. It does not change the pagelist either. What it does with the transmit is not known: the transmitted bytes were on the transmit page and the firmware reported reading all of them. Left open then: whether the Pi 4 firmware's echo service echoes at all, or writes into memory `phys_avail` leaves out. Answered in the next section **[M]**: it echoes, and writes the partial lines into the fragment buffer, but they hold zeros; the `verify` field changes nothing. A receive from a service other than echo was not tried **[U]**.

### The fragment buffer and the `verify` field (Pi 4 and Zero 2 W)

Under `bulk_debug` 2 a receive with partial cache lines now gets its fragment buffer (two lines of 64 bytes in the slot memory, coherent) filled with `a5` before it is queued, and `bulk_debug_rx` prints for each line how many of its 64 bytes are no longer `a5`, then the 64 bytes themselves. The client prints every message the service sends (`-v`), and `-V` sets the `verify` field of the echo configuration (`patches/0004`, `tools/bulk-test*.c`) **[R]**. Same build on both boards (`vchiq.ko` SHA-256 `3c3425d7...86dd2`), `bulk-test -m run -p quick -M 64 -t 30 -v`, then the same with `-V`; Pi 4 after a warm reboot with `hw.vchiq.bulk_lowaddr=0x31dfffff`, the default window **[M]**:

| | Zero 2 W | Pi 4 |
|---|---|---|
| cases passed, without and with `-V` | 12 of 12, 12 of 12 | 0 of 12, 0 of 12 |
| reply to the configuration message | 1 byte `00`, 12 of 12, both passes | the same |
| fragment lines printed per pass | 22 | 22 |
| bytes changed per line, in order | the partial lines of each case | the same counts in 20 of 22 lines |
| what the changed bytes hold | the echo (`ff` for the 1-byte cases, the pattern) | `00`, 22 of 22 lines |
| receive pages at done (`5a` poison) | not read (the cases pass) | `5a`, 24 of 24 |

- The two Pi 4 lines that differ are the tails of the 64-byte cases at offsets 63 and 4093 (63 and 61 changed against 62 and 60): a pattern byte that happens to be `a5` counts as unchanged on the Zero 2 W, a `00` cannot **[R]**. That those bytes are `a5` is **[M]** with the lines printed in full (section "Bulk data above a floor").
- `verify` changed nothing visible on either board: the same reply, the same results. What the service does with it is **[U]**.
- Every page of these runs on the Pi 4 lies at the bottom of RAM: the transmit pagelist at `0xc3000` (24 of 24), the data bounce pages from `0xc4000` to `0xfa000`; the receive pagelist lies at `0x7fdd000` (24 of 24) **[M]**. On the Zero 2 W the bounce pages lie near `0xfec5000` (section "Why busdma bounces pages far below lowaddr") **[M]**.

What follows **[M]**: the Pi 4 firmware answers, reads the receive pagelist (it picks the fragment buffer the pagelist type names and writes exactly the partial lines), and writes through the fragment address it got from slot zero. So the receive is carried out; what it delivers is zeros. It does not write the receive bounce page, and the echo it sends back holds no transmitted byte. Inferred **[R]**: the transmit already brought zeros, so the firmware does not read the data the ARM put on the transmit page; the receive page, which it does not write either, is an address of the same kind. Pages it does use (slot memory, the receive pagelist at `0x7fdd000`) work; every data page and the transmit pagelist lie below 1 MiB. Whether the low first MiB is what fails, or the data page entries as such, is **[U]**; the test-only data path that copies through pages above 16 MiB is built, and its first Pi 4 run is in the next section.

### Bulk data above a floor (`hw.vchiq.bulk_floor`)

Test-only sysctl and loader tunable of 0004, read-write, default 0 (the normal busdma path), read for every bulk **[R]** (`patches/0004`, `vchiq_2835_arm.c`). Any other value is a physical address: the bulk then takes one contiguous block (`kmem_alloc_contig`) at or above the floor and below `hw.vchiq.bulk_lowaddr`, copies the user data into it (for a receive too), gives the firmware the pages of that block with the same page offset, pagelist type and fragments as the normal path, and copies a receive back when it ends. The pagelist comes from the same range, uncached as busdma gives it; the helper `bulk_data_bus` builds the page entries with the same window bits as the normal path. A value below 16 MiB or not below `bulk_lowaddr` is printed and reset to 0. The allocation uses `M_NOWAIT`: one reclaim pass, then failure. `create_pagelist` returns `-ENOMEM`, `vchiq_prepare_bulk_data` turns it into `VCHIQ_ERROR` and the ioctl returns `EIO` to userland, with the kernel line `no bulk data memory above hw.vchiq.bulk_floor` **[R]** (`vchiq_arm.c`). It exists to answer the open check of the previous section: does the echo work when no page the firmware gets lies in the lowest memory.

Zero 2 W, control, build with `M_WAITOK`, `bulk_debug` 2, `bulk-test -m run -p quick -M 64 -t 30 -v` **[M]**:
- Floor 0: 12 of 12. Floor `0x1000000`: 12 of 12; 24 of 24 bulks print the floor line, 24 done lines and 22 fragment lines. Of the 72 addresses handed to the firmware (pagelist, data, `addrs[0]` of 24 bulks) none is below `0x1000000`: pagelists from `0x65c4000` to `0x1a195000`, the data block `0x1087e000` in 24 of 24 (the freed block is reused).
- Fragment lines now print all 64 bytes of the line. That settles the `a5` question of the previous section: the tails of the 64-byte cases at offsets 63 and 4093 read "62 of 64" and "60 of 64" changed because one pattern byte equals the poison (fragment index 49 at offset 63, index 19 at offset 4093); the pattern recomputed on the host with the client's seeds matches all 63 of 63 and 61 of 61 tail bytes. At offset 3 the counts are head 61 plus tail 3, with no `a5` byte.

A fault of the first build **[M]** (Zero 2 W, `M_WAITOK`): the full profile with the floor never ended. The client spun in the kernel in the 4 MiB + 1 case (1025 pages) for 36 minutes (35:47 of CPU) and could not be killed; DTrace over 5 s counted 5074 calls each of `kmem_alloc_contig_pages`, `vm_page_reclaim_contig_domain_ext` and `vm_wait_doms`; `vm.phys_free` had no free block of 2 MiB or more; the board needed a reboot. Cause **[R]** (releng/15.1 `sys/vm/vm_domainset.c` `vm_domainset_iter_policy`, `sys/vm/vm_page.c` `vm_wait_doms`, `sys/vm/vm_kern.c` `kmem_alloc_contig_domainset`): with `M_WAITOK` the iterator never returns `ENOMEM`; `vm_wait_doms` returns at once while free pages are above the minimum; and a domain is dropped only when no physical segment in the range is large enough, not when the range is fragmented. With `M_NOWAIT` each pass does the same reclaim work (`tries` is 1 in `kmem_alloc_contig_domain`) and a failure is returned.

Zero 2 W, build with `M_NOWAIT`, `bulk_debug` 0, `tools/bulk-test.sh -t 30` **[M]**:
- Floor 0, quick: 40 of 40 (script 4 of 4). Floor `0x1000000`, quick: 40 of 40 (4 of 4).
- Floor `0x1000000`, full: 152 of 168 (script 3 of 4). The 16 failures are all 8 offsets of the sizes 4 MiB + 1 and 8 MiB + 7: `Input/output error` in the client and `no bulk data memory above hw.vchiq.bulk_floor` in the kernel. The run ended without a hang; the 152 smaller cases passed, 1 MiB + 13 included. That no block of 1025 or 2049 contiguous pages was free above the floor is read from that message; the free list at those moments was not recorded **[U]**.
- Floor `0x1000000`, abort: 5 of 5 (4 of 4). Floor 0, full, afterwards: 168 of 168 (4 of 4).
- In every run the malloc type `VCHI` went from 3 to 3 and `vcpagelist` from 0 to 0, and the memory verdict was PASS. Bounce pages used in the 1 GiB zone: 0 in the three floor runs, 114 and 480 in the two floor-0 runs. So the floor path frees its block and its pagelist, and it bypasses the busdma bounce pool.

Pi 4, `kenv hw.vchiq.bulk_lowaddr=0x31dfffff` and `hw.vchiq.bulk_debug=2`, warm reboot, build with `M_WAITOK`, `vchiq.ko` from the build directory, `bcm2835_audio.ko` not loaded, `bulk-test -m run -p quick -M 64 -t 30 -v` with the floor `0x1000000` **[M]**:
- **0 of 12.** Only case 1 (1 byte, offset 0) started. Its transmit ended with `BULK_TX_DONE`, `actual` 1 of 1. Its receive got no done line; the client stopped after 30 s (`stopped: the firmware did not answer in 30 s`) and the receive buffer held the poison `5a`. No fragment line and no page dump, since no receive completed.
- Pages handed to the firmware: transmit pagelist `0x7ec0000`, receive pagelist `0x7f20000`, the data block `0x31d87000` for both (one page, the freed block reused). Nothing is below 16 MiB.
- After the receive, 126 `mbox0` lines (`timeout waiting for message on chan 8`, `response channel mismatch`), from the cpufreq property calls: the firmware stopped answering. That the receive stopped it follows from the order of events **[R]**, not from a direct measurement.
- `vm.phys_segs` of that boot again had `0x7f10000`–`0x31e00000` as the last large segment of the first GiB.
- A warm reboot (`shutdown -r now`) afterwards did not bring the board back: no ping, no ssh, a silent serial console. It needed a power cycle. The runs with floor 0 and a repeat with the floor were not done.

What follows. The question of this section, whether the echo works when every page lies above 16 MiB, is not answered **[U]**. The contiguous allocator took the data block from the top of its range, `0x31d87000`: above `0x30000000` (the `alloc-ranges` limit of the firmware's device tree, section "Where `0x31e00000` comes from") and below `0x31e00000`. So this is the first bulk with a page below `0x31e00000` that stopped the firmware; the statement of the section on the done message, that no bulk with pages below `0x31e00000` stopped it, holds only for the pages of those runs, which lay far lower. It fits `0x30000000` as the bound, as one sample, not as proof **[U]**. Check: the same run with `hw.vchiq.bulk_lowaddr` below `0x30000000` (for example `0x2fffffff`) together with the floor, so that every page lies between 16 MiB and 768 MiB. The receive bounce page `0xe23f000` of an earlier run already lay above 16 MiB and kept its poison, so data pages above 16 MiB alone did not make a receive work; what the floor adds is the transmit pagelist and the certainty that every page the firmware gets is above the floor.

### Where `0x31e00000` comes from (Pi 4)

Read on the Pi 4 without loading anything new (sysctl, `kenv`, `ofwdump`, `kldstat`) and in the 15.1 sources:

- The board boots through U-Boot 2021.07 as UEFI (`kenv`: `smbios.bios.vendor="U-Boot"`, `efi-version="2.80"`) **[M]**. With an EFI memory map `initarm` takes the RAM ranges from that map, not from `/memory@0` (`sys/arm64/arm64/machdep.c`, `efi_map_add_entries`, then `fdt_foreach_reserved_mem`) **[R]**.
- `loader.efi` on arm64 allocates a 64 MiB staging area with `AllocateMaxAddress` below 2^48 and rounds its start up to 2 MiB; the kernel is loaded there (`stand/efi/loader/copy.c`, `efi_copy_init`, releng/15.1) **[R]**. `pmap_bootstrap` then excludes from the VM the range from the kernel's physical start to the end of its early allocations (page tables, dpcpu, msgbuf; `sys/arm64/arm64/pmap.c`) **[R]**.
- The hole `0x31e00000`–`0x3398a000` in `vm.phys_segs` (same boot as above) **[M]** is 2 MiB aligned at the bottom and 27.5 MiB long. The kernel and the modules the loader preloaded end `0x1af2e08` bytes after `KERNBASE` (`kldstat`: `nullfs.ko` at `+0x1ac9000`, size `0x29e08`) **[M]**; `0x31e00000 + 0x1af3000 = 0x338f3000`, and the remaining 604 KiB up to `0x3398a000` fits the loader metadata, the DTB and the early allocations **[R]**. So `0x31e00000` is the kernel's physical load address on this boot: it follows from where U-Boot finds 64 MiB free, and would move with a different U-Boot, staging size or set of preloaded modules **[R]**; it stayed the same on the next boot with the same files **[M]** (next section, boot 1).
- The device tree the board firmware passes **[M]**: `/soc` `dma-ranges` maps bus `0xc0000000` to ARM `0x0`, size `0x40000000`, and the VCHIQ node (`brcm,bcm2711-vchiq`) sits under `/soc`, so the whole first GiB, the region up to `0x3b400000` included, is addressable through `0xC0000000` as far as the tree says. `/reserved-memory/linux,cma` has no `reg`, `size 0x4000000` and `alloc-ranges 0x0 0x30000000`: the firmware asks for a 64 MiB contiguous pool below 768 MiB. FreeBSD ignores that node (`fdt_foreach_reserved_mem` reads `reg` only) **[R]**. Why the firmware wants it below `0x30000000` is not written anywhere we read **[U]**.
- FreeBSD 15.1 does not ask the firmware for its memory split: no use of the mailbox tags `GET_ARM_MEMORY`/`GET_VC_MEMORY` in `sys/arm/broadcom/bcm2835` **[R]**. Their answer on this board **[M]** (`hw.vchiq.firmware_memory` of 0004, section "What the firmware reads for a transmit"): ARM `0x0`–`0x3b400000`, VideoCore `0x3b400000`–`0x40000000`.

What follows: the two pages that stopped the firmware (`0x39f45000`, `0x3b366000`) lie above the kernel, in the top 120 MiB below the VideoCore's memory, among the holes U-Boot keeps for itself (`0x39f2d000`–`0x39f47000`, `0x3b350000`–`0x3b360000`) **[M]**. The first page that stopped the firmware with a page below `0x31e00000` is `0x31d87000` (section "Bulk data above a floor"). So the real bound lies somewhere between the highest page that worked (the bounce pages of the earlier runs, far below `0x30000000`) and `0x31d87000` **[M]**; the firmware's own `alloc-ranges` limit `0x30000000` is the only bound the firmware states and lies below every page that failed **[M]**. A fixed `0x31dfffff` in 0004 would be an accident of this boot; `0x30000000` from the device tree is the candidate, to be checked with `hw.vchiq.bulk_lowaddr` `0x2fffffff` (same section).

### The Pi 4 runs with the limit `0x2fffffff` and the floor (build a3379b2)

The check the two sections above ask for. Pi 4 after a power cycle, `kenv hw.vchiq.bulk_lowaddr=0x2fffffff` and `hw.vchiq.bulk_debug=2`, `vchiq.ko` of `a3379b2` (the `M_NOWAIT` build) from the build directory, `bcm2835_audio.ko` not loaded, default window, `bulk-test -m run -p quick -M 64 -t 30 -v`; three runs in one load, the floor set by `sysctl` before each **[M]**:

| | floor `0x1000000` | floor 0 | floor `0x10000000` |
|---|---|---|---|
| cases passed | 0 of 12 | 0 of 12 | not known: the board reset in case 9 |
| bulks with a done line and the full count | 24 of 24 | 24 of 24 | 18 of 18 queued |
| `mbox0` lines | 0 | 0 | 0 |
| pagelist | `0x7f2d000`, 24 of 24 | `0x7f2d000`, 24 of 24 | a new block for every bulk: `0x10000000`, `0x11000000`, ... `0x21000000` |
| data pages | `0x7f2e000`, 24 of 24 | bounce pages `0xc3000`–`0xdb000`, and `0x7f2e000`, `0x7f2f000` in the first two cases | the page after each pagelist (`0x10001000` ... `0x21001000`) |
| receive page at done and 200 ms later | `5a`, 12 of 12 | `5a`, 12 of 12 | `5a`, 9 of 9 (200 ms later; two of the lines at done are cut in the system log) |
| fragment lines | 22, same counts as before | 22 | 16 (8 receives) |

- `vm.phys_segs` before the load: `0x7f10000`–`0x31e00000` again, so the pagelist and the data block of the first run lie 29 and 30 pages above the start of that segment, far below `0x30000000`. After the first two runs the firmware still answered property calls (`dev.cpu.0.freq` read, no `mbox0` line).
- What the fragment lines hold depends on the page of the transmit before the receive, not on the receive page:
  - transmit page `0x7f2e000` (every line with changed bytes of the first run) or `0x7f2f000` (case 2 of the second): the bytes `ef be ad de` repeated, placed by address (a line that starts at an address 3 mod 4 starts with `de`, at 1 mod 4 with `be`), so a memory image of the word `0xdeadbeef`;
  - transmit bounce page below 1 MiB (second run): `00`, as in every earlier run;
  - transmit pages of the third run: `00` (`0x10001000`, `0x14001000`, `0x16001000`, 1 byte each; `0x18001000`, line cut in the log after the first byte), `ff` (`0x12001000`, 1 byte; `0x1e002000`, 61 of 61 bytes), 61 bytes of binary data (`0x1a001000`), and for `0x1c001000` at offset 63 the head byte `4e` and the 60 tail bytes `5clang6interp8CompilerINS0_15ByteCodeEmitterEE23VisitCXXBool`: together 61 consecutive bytes of a C++ symbol name of the compiler, which had run on the board minutes earlier to build the module.
- In no line is there a byte of the transmitted pattern. The scan of `bulk_debug` 2 found the pattern only where the ARM had put it: the transmit user page, in the second and third runs also the transmit page, in the third a bounce page of the run before (in the first run the receive reuses the transmit page and the poison overwrites it).
- Third run: the last kernel lines are those of case 9 (64 bytes, offset 0, receive type 1, data page `0x21001000`): `BULK_RX_DONE` with 64 of 64, the page `5a` at done and 200 ms later, one scan line. 39 s after that line the kernel was booting again. No panic line and no `mbox0` line reached the log, `/` was not unmounted cleanly, the client's output file and the saved kernel lines of the second run were lost with it (the lines above come from the system log). What reset the board is **[U]**. The board came back by itself; no power cycle was needed. The floors `0x20000000` and `0x2f000000` planned next were not run.
- In the third run every `kmem_alloc_contig` call returned a block 16 MiB above the one before, although each block is freed when its bulk ends; with the floor at 16 MiB the same block was reused 24 of 24 times **[M]**. Why is **[U]** (check: `vm.phys_free` before and after one bulk with the floor at 256 MiB, on the Zero 2 W).

What follows.
1. With every page between 16 MiB and 768 MiB the firmware does not stop (48 of 48 bulks in the first two runs), so the question of the section "Bulk data above a floor" is answered: the echo does not work with every page above 16 MiB either, 0 of 12 **[M]**. Pages below 1 MiB are not the cause.
2. `0x30000000` as a bound is not tested by these runs: no page lay near it **[M]**. The reset of the third run happened with pages between `0x10000000` and `0x21001000`, all below it, so "below `0x30000000`" does not make a bulk safe **[M]**.
3. The firmware echoes memory contents, not zeros: what it returns for a transmit page looks like what that page, or some other page, held before the driver wrote the data (a compiler symbol name can only come from RAM the ARM used) **[R]**. Two readings, neither checked **[U]**:
   - the firmware reads the right page but RAM does not hold the driver's data when it reads, although the floor path writes the block back and drops it from the cache (`cpu_dcache_wbinv_range`) and the normal path syncs through busdma. For it: the pagelist, mapped uncached and one page below the data block, is read correctly (type, length, fragment buffer). Against it: the same code passes on the Zero 2 W.
   - the firmware resolves the data page entries to other pages than the ARM means, while it resolves the pagelist address correctly.
   Check, both in one build: take the floor block without `M_ZERO`, save its first line before the data are copied in and print it next to the fragment line of the receive (equal means the firmware saw the old contents of the same page); and a switch that maps the floor data block `VM_MEMATTR_UNCACHEABLE` like the pagelist (an echo that then passes means the cache). Run it with `-M 61`: no receive of that profile has a full cache line, so the firmware writes only the fragment buffer. Done in the section "What the firmware reads for a transmit".
4. A receive with full lines makes the firmware write somewhere: not into the receive page and not into any RAM the scan reads (section "Where the received data go"). The reset of the third run came right after the first such receive of that run (type 1). That the two are connected is **[U]**; until the target is known, a Pi 4 run should avoid receives with full cache lines.

### What the firmware reads for a transmit (Pi 4 and Zero 2 W)

The check of point 3 above, in one build of 0004 **[R]** (`patches/0004`, `vchiq_2835_arm.c`):
- Under `hw.vchiq.bulk_debug` 2 the data block of `hw.vchiq.bulk_floor` is taken without `M_ZERO`. For a transmit the driver keeps the first 64 bytes the block holds at the place of the data before it copies the data in, prints them (`tx floor block phys ... held before the copy`), and keeps the first 64 bytes of the data. After the fragment lines of the receive that follows it prints, for the head and the tail line, how many of the echoed bytes equal the old contents and how many the data (`N of M bytes equal what the transmit block held before the copy, K of M the data copied into it`). Only the bytes of the transfer are copied back to the user.
- `hw.vchiq.bulk_floor_uncached` (test only, read-write and loader tunable, default 0): the data block is mapped `VM_MEMATTR_UNCACHEABLE`, which on arm64 is normal non-cacheable memory (`sys/arm64/include/vm.h`, `locore.S`), as the pagelist always is. The driver's reads and writes of the block then go to RAM.
- `hw.vchiq.firmware_memory` (read-only): the answer of the firmware to the mailbox property tags `GET_ARM_MEMORY` (`0x00010005`) and `GET_VC_MEMORY` (`0x00010006`), asked through `bcm2835_mbox_property` on every read. The tag numbers and the base and size words are the vendor's description of the property interface; `bcm2835_mbox_prop.h` does not define them.

`bulk-test -m run -p quick -M 61 -t 30 -v` everywhere: with at most 61 bytes no receive has a full cache line, so the firmware writes the fragment buffer only (point 4 above).

Zero 2 W, control, `bulk_debug` 2, `vchiq.ko` SHA-256 `10b3b15e...76ea3`, one load **[M]**:

| | floor 0 | floor `0x1000000`, cached | floor `0x1000000`, uncached |
|---|---|---|---|
| cases passed, `-M 61` | 8 of 8 | 8 of 8 | 8 of 8 |
| cases passed, `-M 64` | not run | 12 of 12 | 12 of 12 |
| echoed bytes equal to the data, `-M 61` and `-M 64` | not compared (no block) | 248 of 248, 440 of 440 | 248 of 248, 440 of 440 |
| echoed bytes equal to the old contents | | 0 of 248, 0 of 440 | 0 of 248, 0 of 440 |
| transmits whose block held a non-zero byte before the copy | | 4 of 8, 12 of 12 | 8 of 8, 8 of 12 |

- `hw.vchiq.firmware_memory`: `arm base 0 size 0x1c000000, vc base 0x1c000000 size 0x4000000` **[M]**: 448 MiB for the ARM, 64 MiB for the VideoCore.
- Same load, `bulk_debug` 0, floor `0x1000000` uncached, `tools/bulk-test.sh -t 30` **[M]**: quick 40 of 40 in the client, script 3 of 4: wired pages +122 against the limit 64, no malloc type or zone grew. Full: 167 of 168 (4 MiB + 1 at offset 0: `no bulk data memory above hw.vchiq.bulk_floor`), wired +20. Floor 0, full, afterwards: 168 of 168, script 4 of 4. Then three quick client runs with the uncached block and three with the cached one, 40 of 40 each: wired +9, +8, +12 and +5, +9, +1; `VCHI` 3 and `vcpagelist` 0 in use at the end. So the uncached block is freed like the cached one; the +122 of the first measured run is not repeated. Its cause is **[U]**; a candidate is page table pages of the direct map, which `pmap_change_attr` splits where an uncached block lies (check: `vm.pmap.l2.demotions` before and after one such run).

Pi 4, the same sources built on the board (`vchiq.ko` SHA-256 `8acfacca...83111`; the build path differs), `kenv hw.vchiq.bulk_lowaddr=0x2fffffff` and `hw.vchiq.bulk_debug=2`, `bcm2835_audio.ko` not loaded, default window, three runs in one load **[M]**:

| | floor `0x1000000`, cached | floor `0x1000000`, uncached | floor 0 |
|---|---|---|---|
| cases passed | 0 of 8 | 0 of 8 | 0 of 8 |
| bulks with a done line and the full count | 16 of 16 | 16 of 16 | 16 of 16 |
| `mbox0` lines after the run | 0 | 0 | 0 |
| pagelist, transmit and receive | `0x7e80000`, `0x7f40000` | the same | `0xc3000`, `0x7fcd000` |
| data pages | `0x7e81000`, `0x7e82000` (transmit), `0x7f41000`, `0x7f42000` (receive) | the same | bounce pages from `0xc4000` |
| fragment lines with changed bytes, all of them `00` | 10 of 10 | 10 of 10 | 10 of 10 |
| transmits whose block held a non-zero byte before the copy | 3 of 8 | 8 of 8 | no block |
| echoed bytes equal to the old contents | 186 of 248 | 0 of 248 | not compared |
| echoed bytes equal to the data | 0 of 248 | 0 of 248 | not compared |

- `hw.vchiq.firmware_memory`: `arm base 0 size 0x3b400000, vc base 0x3b400000 size 0x4c00000` **[M]**. The ARM range ends where the last segment of the first GiB in `vm.phys_segs` ends (`0x3b400000`), so the firmware names no bound at `0x30000000` or `0x31e00000` here; this answers the open check of the section "Where `0x31e00000` comes from".
- The 186 equal bytes of the cached run are `00` in the echo against `00` in the block. Where the block held other bytes the echo did not follow them: before the transmit of 61 bytes at offset 3 the block read `9d 86 e8 c3 ...`, the pattern the transmit of the case before had put on that page, and the echo was 61 bytes of `00` (2 of 61 equal, the two `00` at the end of the old line).
- In the uncached run the driver read the block from RAM: 8 of 8 transmits found non-zero bytes there (patterns of earlier bulks), then wrote the data to RAM. The echo was `00` in every byte.
- After the three runs the firmware answered property calls (`dev.cpu.0.freq`), and a warm reboot brought the board back without a power cycle.

What follows.
1. The data cache is not the cause **[M]**: with the block mapped uncached the echo is the same `00`, 0 of 248, while the same build passes on the Zero 2 W with either mapping.
2. The firmware does not see the old contents of the page either **[M]**: the bytes an earlier bulk wrote and flushed, which the ARM reads back from RAM, are not what the firmware returns. So both readings of point 3 above in their first form (RAM not yet holding the data) are out.
3. What remains **[R]**: for a data page entry the firmware reads memory other than the RAM at the physical address in the entry's low 30 bits, although it reads the pagelist itself at the address the message carries (type, length and fragment buffer are right in 48 of 48 bulks). What it reads there depended on the entry in the runs of the section above (a `0xdeadbeef` fill for `0x7f2e000`, a symbol name for `0x1c001000`) and is `00` for the pages of these runs. How the firmware of this board decodes a data page entry is **[U]**.
4. Check for that, by measurement: fill a large range of free pages, each with its own physical address in every 32-bit word, send a 61-byte transmit whose entry points into the range, and read the address the echo returns in the fragment lines. Entries of several values (low and high pages, the count bits zero and non-zero) give the mapping from entry to the page read.

### The entry probe (`hw.vchiq.bulk_debug` 3)

The instrument for point 4 above **[R]** (`patches/0004`, `vchiq_2835_arm.c`):
- The first transmit under `bulk_debug` 3 takes one contiguous block (`kmem_alloc_contig`, `M_NOWAIT`) of `hw.vchiq.bulk_probe_size` bytes between `hw.vchiq.bulk_probe_floor` and `hw.vchiq.bulk_lowaddr`, maps it uncached and writes into every 32-bit word that word's own physical address. The allocator chooses the place, so the line `probe block phys A..B` is the only source of the address. Without a block the transmit is refused with `EIO` and a console line.
- Every transmit then carries page entries into that block in place of its data, with the offset of the user buffer: `hw.vchiq.bulk_probe_page` is the page of the block the first entry names, `hw.vchiq.bulk_probe_count` the low 12 bits of that entry (-1: the number of following pages, as the normal path writes it), `hw.vchiq.bulk_alias` the top two bits. `hw.vchiq.bulk_probe_form` chooses how an entry is built: 0 as the normal path builds it (bus address of the page, count in the low 12 bits), 1 as top two bits, page number of the low 30 bits shifted left by 8, count in the low 8 bits (at most 255). An entry that would name a page outside the block, or a form other than 0 and 1, is refused. The firmware only reads through these entries; receives take the `bulk_debug` 2 path unchanged.
- After the fragment lines of the receive that follows, one line gives the entry, the address it means and the address the firmware read: the echo is rebuilt from the head and tail lines, each group of four bytes is read as a little-endian word, and the address most words agree on is taken (`firmware read X ... +N bytes from what the entry means`, `not in the filled range`, or `no address` when there is no whole word, as in a 1-byte transfer).
- Any other value of `bulk_debug` frees the block once no transmit uses it. A new floor or size counts only for a new block (`bulk_debug` 2, then 3).
- The decode, the fill and the entry building are host-tested from the text of the patch (`tests/bulk-probe-test.sh`, 64 of 64 with both entry forms) **[M]**.

Zero 2 W, control, `vchiq.ko` SHA-256 `4f6b1fdc...0c4c0` built on the board with `-Werror`, `bcm2835_audio.ko` not loaded, default `bulk_lowaddr`, `bulk-test -m run -p quick -M 61 -t 30 -v` **[M]**:

- Before the probe: `bulk-test.sh -p quick run` 40 of 40 with `bulk_debug` 0, the `-M 61` profile 8 of 8 with `bulk_debug` 0 and 8 of 8 with 2.
- A 64 MiB block could not be taken: the 8 transmits of the first run and 96 more in 12 warm-up runs were all refused with `no probe block of 0x4000000 bytes` (0 of 104), the firmware unaffected; the largest free blocks were 1 MiB. With `bulk_probe_size` `0x1000000` the block was taken, in the first try by the fourth transmit (three refused before it), and lay at `0xd000000` or `0x6000000`. So a run needs a warm-up until the `probe block phys` line appears.
- Eleven runs with a 16 MiB block, each 0 of 8 cases in the client (the echo is the fill, as intended) and 8 of 8 decode lines:

| run | entry of the first case | 61-byte cases: address read equals the address meant | 1-byte cases: byte equals the fill |
|---|---|---|---|
| page 0, count -1 | `0xc6000000` | 4 of 4 | 4 of 4 |
| page 100 | `0xcd064000` | 4 of 4 | 4 of 4 |
| count 0 | `0xc6000000` | 4 of 4 | 4 of 4 |
| count 1 | `0xcd000001` | 4 of 4 | 4 of 4 |
| count 7 | `0xc6000007` | 4 of 4 | 4 of 4 |
| count 255 | `0xcd0000ff` | 4 of 4 | 4 of 4 |
| count 4095 | `0xc6000fff` | 4 of 4 | 4 of 4 |
| alias 0 | `0x0d000000` | 4 of 4 | 4 of 4 |
| alias 1 | `0x46000000` | 4 of 4 | 4 of 4 |
| alias 2 | `0x8d000000` | 4 of 4 | 4 of 4 |
| alias 3 | `0xcd000000` | 4 of 4 | 4 of 4 |

- In every 61-byte case all words agree (15 of 15, or 14 of 14 at offset 4093) and 61 of 61 bytes equal the fill at the address meant, at the offsets 0, 3, 63 and 4093. The 61 bytes at offset 4093 cross into the second page; with count -1 the entry ends in `001`, with count 0 the second page has its own entry, and both read the same.
- So the firmware of this board reads the low 30 bits of an entry as the address, whatever the top two bits and whatever the count in the low 12 bits, also a count far beyond the pages of the transfer. No `mbox0` line, and `dev.cpu.0.freq` answered after every run.
- `bulk_debug` 0 afterwards printed `probe block phys 0xd000000 freed`; quick run 40 of 40, script 4 of 4; wired pages 4502 above the start while the block was held (4096 of them the block) and 424 above it after the last run; `VCHI` 3 and `vcpagelist` 0 in use before and after. Where the 424 pages went is **[U]** (check: `memsnap.sh` around one probe run).

Pi 4, the same sources built on the board (`vchiq.ko` SHA-256 starting `b2c4bd50`), `kenv hw.vchiq.bulk_lowaddr=0x2fffffff`, loaded with `bulk_debug` 2, `bcm2835_audio.ko` not loaded, `bulk-test -m run -p quick -M 61 -t 30 -v` **[M]**:

- `hw.vchiq.firmware_memory` as before (`arm base 0 size 0x3b400000, vc base 0x3b400000 size 0x4c00000`); `vm.phys_segs` again has `0x7f10000`–`0x31e00000`, and RAM above 4 GiB up to `0x1f566b000`.
- `bulk_debug` 2 first: 0 of 8 cases, 16 of 16 bulks with a done line, echo `00`, no `mbox0` line.
- The 64 MiB block was taken by the first warm-up run every time it fitted (4 of 4 blocks). Ten measured runs, each with 0 of 8 cases in the client, 8 of 8 transmits with a done line, no `mbox0` line, and 8 of 8 decode lines saying `no address`: in 0 of 40 transmits of 61 bytes did the echo hold the fill of the block.

| run | block | entry of the first seven cases | echo of the 61-byte cases |
|---|---|---|---|
| page 0, count -1, twice (two loads) | `0x8000000`–`0xbffffff` | `0xc8000000` | arm64 machine code, the same bytes in 16 of 16 fragment lines of both runs |
| page 8192 | the same | `0xca000000` | `40 00 ...`, then `00 10 00 e0 00 00 00 00` and the pointer `0xffffa001fd7db738`, then `00` |
| page 16382 | the same | `0xcbffe000` | `00` |
| count 0 | the same | `0xc8000000` | as the first run, 16 of 16 lines (the two-page case has two entries here) |
| count 1, 7, 255 | the same | `0xc8000001`, `0xc8000007`, `0xc80000ff` | as the first run, 16 of 16 lines each |
| count 4095 | the same | `0xc8000fff` | `00` |
| floor `0x10000000` | `0x10000000`–`0x13ffffff` | `0xd0000000` | 64-bit words such as `0x0000000102000003`, `0x0000000102001003`, `0x00e0000102200709` |

- The code echoed for entry `0xc8000000` starts `00 40 10 fe 00 00 00 00 01 00 b0 52 01 08 00 b9 40 b0 39 d5` and contains `40 11 1e d5` and `00 11 1e d5`, writes of `SCR_EL3`, so it is code that runs at EL3 **[R]**. The transfer at offset 3 returns the same stream from its fourth byte on, the one at offset 63 continues it at byte 63, and the 1-byte cases at offsets 0, 3, 63 and 4093 return `00`, `fe`, `d2`, `1c`: the firmware reads consecutive bytes of one page at the offset of the pagelist **[M]**.
- The second page of the two-page case (entry `0xc8001000`, or the page after `0xc8000001`) echoes text: `rgmii_irq_gpio39`, `rgmii_mdio_gpio28`, `rgmii_mdio_gpio37`, names of the kind a device tree holds; the same 58 bytes with count -1, 0 and 4095 **[M]**.
- The words echoed for entry `0xd0000000` have the form of arm64 translation table entries (low bits `3` and `0x709`, upper attribute bits `0x00e0`, output addresses above 4 GiB such as `0x102000000`) **[R]**; the pointer echoed for `0xca000000` is an address of the kernel's direct map (`0xffffa000...`), which stands for physical `0x1fd7db738` **[R]**. Both are contents only the ARM kernel writes.
- The echo depends on the entry and not on the user page: it is the same for different user pages within a run and across two loads **[M]**. The count bits 1, 7 and 255 change nothing; with 4095 the first page reads `00` instead of the code, while the second page reads the same text **[M]**.
- Floor `0x2c000000` with size `0x3ffffff`: no block (68 of 68 transmits refused, the range holds no 64 MiB block), firmware unaffected. With size `0x2000000` the block lay at `0x2c000000`–`0x2dffffff`, and the first transmit, 1 byte at offset 0 with the entry `0xec000000`, never got a done line: 40 `mbox0` lines followed (timeouts on channel 8, then mismatched answers) and the client stayed in the kernel. The board did not come back from `shutdown -r` within 19 minutes and needs a power cycle. The runs with `bulk_alias` were not made.
- One reset between the first two runs was caused by the tester, not by a bulk: reading `/dev/mem` at physical address 0 with `dd` reset the board. So whether the echoed code is what RAM holds at address 0 is not checked.

What follows.
1. For none of the entries tried (`0x8000000`, `0x8001000`, `0xa000000`, `0xbffe000`, `0x10000000`) does this firmware read the RAM at the address in the low 30 bits, where the fill lay and the ARM read it back; on the Zero 2 W it does for every entry **[M]**. The pagelist address in the message is still read as given.
2. What it reads instead is RAM the ARM side wrote: EL3 code, device tree strings, a kernel translation table, kernel data with a direct-map pointer. Where those pages lie is **[U]**. The translation table and the pointer refer to RAM above 4 GiB, so one reading is that the firmware of this 8 GiB board reaches a different part of RAM through the entry than the first GiB; "entry minus `0x8000000`" and a plain mask of the low 27 bits do not fit (`0x10000000` would then read the block left at `0x8000000`, or the same code as `0x8000000`) **[R]**.
3. An entry at `0x2c000000` stops the firmware at the first transmit, of one byte; so a transmit alone can stop it, not only a receive with full cache lines **[M]**. Entries at `0x10000000` did not stop it in this run, while a run of the section "The Pi 4 runs with the limit `0x2fffffff` and the floor" with data pages from `0x10000000` to `0x21001000` ended in a reset.
4. Check, without a probe block (done in the next section): let the driver search RAM for the bytes of the echo (the scan of `bulk_debug` 2 already walks RAM for the pattern), which gives the physical address the firmware read for each entry; with two or three such pairs the mapping from entry to address follows. Also read `dma-ranges` of the firmware's device tree on the board (`ofwdump`) for the bus-to-physical offset the firmware states. No entry at or above `0x2c000000`, and no read of `/dev/mem` at 0.

### The search of RAM for the echo (`hw.vchiq.bulk_debug` 3)

The instrument for point 4 above **[R]** (`patches/0004`, `vchiq_2835_arm.c`, `bulk_probe_scan`):
- After the decode line, the receive that follows a probe transmit searches RAM for the echo. The firmware reads a page at the offset of the pagelist (section above), so every page is compared at that offset only, and the part of an echo that crosses into a second page at offset 0. RAM is `dump_avail`: all of it at any address, with the kernel; a page the direct map does not hold (`PHYS_IN_DMAP`) is counted and not read.
- One line per page that holds the bytes, `probe entry E page I -> phys A, D bytes from what the entry means`, with `(probe block)` when it lies in the block, at most 16; then `probe scan entry E page I: H matches of K known bytes at page offset O in N pages of RAM up to T (U more not in the direct map)`. A part with fewer than 8 known bytes, or whose bytes all hold one value, is not searched for (`skipped`).
- The two helpers that split an echo by page and compare a page are host-tested from the text of the patch (`tests/bulk-probe-test.sh`, 64 of 64, 100% of the helper lines) **[M]**.

Pi 3 B, control (the Zero 2 W was not available for this run), `vchiq.ko` SHA-256 `51c147dd...8bfa7` built on the board with `-Werror`, `bcm2835_audio.ko` not loaded, default `bulk_lowaddr`, `bulk_probe_size` `0x1000000`, `bulk-test -m run -p quick -M 61 -t 30 -v` **[M]**:

- `hw.vchiq.firmware_memory`: `arm base 0 size 0x3b400000, vc base 0x3b400000 size 0x4c00000`. `bulk_debug` 0 before and after the probe: 8 of 8.
- The 16 MiB block was taken by the first warm-up run, at `0x1e000000`. Two measured runs (page 0 and page 100): 4 of 4 decode lines of the 61-byte cases each give the address the entry means, as on the Zero 2 W.
- The search found the page the entry means in 8 of 8 searches, at +0 bytes and marked `(probe block)`: entries `0xde000000` and `0xde064000` at the offsets 0, 3 and 63, and the 58 bytes of the second page of the transfer at offset 4093 (`0x1e001000`, `0x1e065000`). Each search walked 242686 pages up to `0x3b400000`, 0 not in the direct map. 7 of 8 searches had that one match; one had a second match outside the block (`0x7c2b000`), a page that held the same 58 bytes. The 8 one-byte cases and the two 3-byte first parts were skipped as too few.
- So the search names the address the firmware read where that address is known from the fill, and a second match can be a copy of the echo elsewhere in RAM.

Pi 4, the same sources built on the board (the same SHA-256), `kenv hw.vchiq.bulk_lowaddr=0x2bffffff` so that no probe block can lie at or above `0x2c000000`, loaded with `bulk_debug` 2, `bcm2835_audio.ko` not loaded, the same client line **[M]**:

- Eleven runs in one load: 8 of 8 transmits with a done line in each, no `mbox0` line, `dev.cpu.0.freq` answered at the end, and a warm reboot brought the board back. `bulk_debug` 2 first: 0 of 8. Both 64 MiB blocks were taken by their first warm-up run (`0x8000000`–`0xbffffff`, then `0x10000000`–`0x13ffffff`).
- Each search walked 2061299 pages up to `0x200000000`, 0 not in the direct map. The first segment of `vm.phys_segs` starts at `0x2000`; the scan line now prints where `dump_avail` starts: `0x2000` on this board and on the Pi 3 B, so the two pages below it are not searched **[M]**.
- `dma-ranges` of the firmware's device tree (`ofwdump -p`): `/soc` maps bus `0xc0000000` to physical 0, size `0x40000000`; `/emmc2bus` the same; `/scb` maps 0 to 0, size `0x400000000`. So the tree states the offset the driver uses and none that explains the reads below.

| entry of the 61-byte cases | runs | echo | pages the search found in every run |
|---|---|---|---|
| `0xc8000000` (alias 3 or default) | 3 | the EL3 code of the section above (first word `0xfe104000`) | none at the offsets 0 and 3 (0 of 6 searches) |
| `0x48000000` (alias 1) | 1 | the same code | none at the offsets 0 and 3 |
| `0x88000000` (alias 2), `0x08000000` (alias 0) | 1 each | one byte value in all 61 bytes | not searched |
| `0xc8001000` (probe page 1) | 1 | device tree strings (first word `0x306d7770`) | `0x10000`, `0x10003`, `0x1003f`, each the only match |
| `0xc8001001`, second page | 1 | strings | `0x11000`, the only match |
| `0xca000000` | 1 | `ff` in all 61 bytes | not searched |
| `0xd0000000` | 2 | words of the form of translation table entries (first word `0x2000003`) | `0x100000000`, `0x100000003`, `0x10000003f` in 6 of 6 searches |
| `0xd0000001`, second page | 2 | the same kind | `0x100001000` in 2 of 2 |

- The second page behind `0xc8000001` (the page after `0x8000000` by the count) did not match at `0x10000` or `0x11000`: 0 matches in 2 of 4 runs, and one match each in the other two at different addresses above 4 GiB (`0x19182b000`, `0x19142b000`). So that page is not the page entry `0xc8001000` reads **[M]**.
- Matches that do not return: the code at offset 63 matched `0x189a1603f` in 2 of 4 runs; in the second run with `0xd0000000` two more pages matched (`0x19ee1603f`, `0x19ee2b000`). They lie at the page offsets of the transfers and are not the user pages the debug lines name for those bulks; what holds them is **[U]** (a candidate: pages of an earlier client that still hold a received echo; check: fill the client's receive buffer before each receive).
- In the run with `0xca000000` the client counted 4 of 8: the four 1-byte cases passed. The byte echoed there was not compared with the fill by hand **[U]**.

What follows.
1. For two entries the address the firmware read is now measured: entry `0xc8001000` reads physical `0x10000` (and its next page `0x11000`), entry `0xd0000000` reads `0x100000000` (next page `0x100001000`), RAM above 4 GiB **[M]**. Neither is the address in the low 30 bits, and the two differ from it by different amounts, so no fixed offset connects entry and address.
2. A reading that fits every pair **[R]**: the firmware of this board takes the page number from the bits above the low 8 of an entry and the count from the low 8 bits, so the address is the entry shifted left by 4 with the count bits cleared. `0xc8001000` then gives `0x80010000` in its low 32 bits, which is `0x10000` behind the two top bits of a 32-bit bus address; `0xd0000000` gives bit 32, `0x100000000`; `0xc8000000` gives 0, where the EL3 code would lie, a page the search does not cover; the page after `0xc8000001` is `0x1000`, also not covered, and not `0x10000`; a count of 4095 sets four bits of the page number, which is why the first page read `00` instead of the code in the section above while counts up to 255 changed nothing; and an entry at `0x2c000000` gives an address above `0x200000000`, the end of RAM, where the firmware stopped. Entries without bit 30 (alias 0 and 2) echo one byte value, so that bit takes part in a way this reading does not explain.
3. That reading was checked with entries built in that form; the next section has the run.

### The entry form of the Pi 4 firmware (`hw.vchiq.bulk_probe_form`)

The instrument **[R]** (`patches/0004`, `vchiq_2835_arm.c`, `bulk_probe_entry`): under `bulk_debug` 3, `hw.vchiq.bulk_probe_form` 1 builds every probe entry as the top two bits of the bus address (`hw.vchiq.bulk_alias`), the page number of its low 30 bits shifted left by 8, and the count of following pages in the low 8 bits. For a block at `0x8000000` behind alias 1 the first entry is `0x40800000`. Form 0, the default, is the entry of the normal path. The debug lines of a probe transmit decode their entries by the form in use. Host test of the entry building and its inverse: `tests/bulk-probe-test.sh`, 64 of 64 **[M]**.

Both boards ran `vchiq.ko` SHA-256 `66ff5f57...584df`, built on each board with `-Werror` from the same sources, `bcm2835_audio.ko` not loaded, `bulk-test -m run -p quick -M 61 -t 30 -v` (8 transmits a run, 4 of them of 61 bytes, which give a decode line with an address).

Pi 3 B, control, default `bulk_lowaddr`, 16 MiB block at `0x11000000` **[M]**:

- `bulk_debug` 0 before and after the probe: 8 of 8 each.
- Form 0, four runs (two at page 0 before form 1, one at page 100, one after form 1): 16 of 16 decode lines give the address the entry means, and 16 of 16 searches find that page in the block, each the only match.
- Form 1, one run, entry `0xc1100000`: 0 of 4 decode lines give the fill. The search found one page in each of 4 of 4 searches, at `0x1100000`, `0x1100003`, `0x110003f` and `0x1101000`: the address in the low 30 bits of the entry read as form 0. So this firmware reads form 0 and not form 1.
- Form 2: 8 of 8 transmits refused with the console line, the firmware unaffected (the run after it passed as above).

Pi 4, `kenv hw.vchiq.bulk_lowaddr=0x2bffffff`, loaded with `bulk_debug` 2, 64 MiB block at `0x8000000`–`0xbffffff` taken by the first warm-up run **[M]**:

- Eleven runs in one load: 8 of 8 transmits with a done line in each, no `mbox0` line, `dev.cpu.0.freq` answered at the end, and a warm reboot brought the board back.
- Form 0, default alias, before and after the form 1 runs (entry `0xc8000000`): 0 of 8 decode lines give the fill; the echo is the EL3 code of the earlier runs (first word `0xfe104000`), as before.
- Form 1, seven runs: 28 of 28 decode lines give the address the entry means, with every word of the echo agreeing and 61 of 61 bytes equal to the fill, and 28 of 28 searches find that page in the block.

| run | first entry | decode lines that give the fill | address read for offset 3 |
|---|---|---|---|
| alias 1, page 0 (twice) | `0x40800000` | 4 of 4, 4 of 4 | `0x8000003` |
| alias 1, page 1 | `0x40800100` | 4 of 4 | `0x8001003` |
| alias 1, page 8192 | `0x40a00000` | 4 of 4 | `0xa000003` |
| alias 0 (bits 30 and 31 clear) | `0x00800000` | 4 of 4 | `0x8000003` |
| alias 2 (bit 31 only) | `0x80800000` | 4 of 4 | `0x8000003` |
| alias 3 (both) | `0xc0800000` | 4 of 4 | `0x8000003` |

- The transfer at offset 4093 crosses into a second page; its entry carries the count 1 in the low 8 bits (`0x40800001`), and the search found the second part at the next page of the block (`0x8001000`, `0x8002000`, `0xa001000`) in 7 of 7 runs.
- 24 of 28 searches had that one match. The other 4, all second parts at offset 0, also matched pages above 4 GiB (`0x10802b000`, `0x19fa2b000`), which hold the same 58 bytes; they are copies of the echo, as in the section above.
- The client counted 0 of 8 in every probe run, as it must: it compares with the data it sent, and the firmware returned the fill.

What follows.
1. The Pi 4 firmware reads a data page entry as page number shifted left by 8 with the count in the low 8 bits **[M]** for pages below 1 GiB and the counts 0 and 1. The Pi 3 B firmware reads it as bus address with the count in the low 12 bits **[M]**, as the Zero 2 W firmware does. The driver writes that second form on every board, which is why no bulk data arrived on the Pi 4.
2. With form 1 the top two bits of an entry change nothing on the Pi 4 (16 of 16 decode lines over the four settings) **[M]**. With form 0 they did change the echo (section above); that is not explained **[U]**.
3. Not measured **[U]**: a count above 1 in form 1 (check: `hw.vchiq.bulk_probe_count` 255 and a transfer of more than two pages); whether the count field is 8 bits wide; how a page at or above 1 GiB is named (the data tag keeps bulk pages below it, so the driver does not need it); the form of the entries the firmware expects in a receive pagelist (check: a receive whose entries are built in form 1 and a transmit in form 1 before it, compared by the client).
4. The normal path now writes entries of form 1 on the Pi 4 and of form 0 on the other boards; the next section has the change and the runs.

### Bulk on the Pi 4 with entries of its form

The change **[R]** (`patches/0004`, `vchiq_2835_arm.c` and `vchiq_kmod.c`):
- The attach sets the form from the device tree node of the driver: `brcm,bcm2711-vchiq` gives form 1, any other string form 0. The firmware names its own interface there (first compatible string `brcm,bcm2711-vchiq` on the Pi 4 and `brcm,bcm2836-vchiq` on the Zero 2 W, section "What the boards show"; the Pi 3 B attached through the same table). FreeBSD main keys the same choice on the same string (`docs/upstream.md`).
- Both ways a pagelist gets its data entries, the busdma callback and the block of `hw.vchiq.bulk_floor`, add the pages one by one through `bulk_entries_page`; an entry of form 1 holds at most 256 pages in a row, of form 0 4096. A receive pagelist gets the same form as a transmit.
- `hw.vchiq.bulk_form` (test only, default -1) replaces the form with 0 or 1 for every bulk. With the wrong form for a board the firmware reads and writes other RAM than the pages of the transfer, so it is not for use outside a test that means to do that. The debug lines decode entries by the form of the bulk.
- Host test of the entry building, `tests/bulk-probe-test.sh`: 74 of 74, helper lines 100% **[M]**.

Both boards ran `vchiq.ko` SHA-256 `3f9a7896...9f633`, built on each board with `-Werror`, `bcm2835_audio.ko` not loaded, no `hw.vchiq` tunable but `bulk_debug`.

Pi 3 B, control (form 0 from the device tree) **[M]**: `-M 61` with `bulk_debug` 1 8 of 8, entries printed in form 0; `tools/bulk-test.sh run` twice, the client 40 of 40 each, the script 3 of 4 the first time (wired pages +124 against the limit 64) and 4 of 4 the second; `-p full` 168 of 168, script 4 of 4; `abort` 5 of 5, script 4 of 4.

Pi 4 (form 1 from the device tree, `dev.vchiq.0.%pnpinfo` `compat=brcm,bcm2711-vchiq`), default `bulk_lowaddr`, one load **[M]**:

| run | cases passed |
|---|---|
| `-M 1 -x`, `bulk_debug` 1 | 4 of 4 |
| `-M 61`, `bulk_debug` 1 | 8 of 8 |
| `-M 64`, `bulk_debug` 1, seven runs | 84 of 84 |
| `-M 4097`, `bulk_debug` 1 | 27 of 28 |
| quick profile, six runs | 240 of 240 |
| full profile | 168 of 168 |
| `tools/bulk-test.sh run`, twice | 80 of 80 |

- 611 of 612 cases, the first receives on this board that return the transmitted data. No `mbox0` line in the whole load, `dev.cpu.0.freq` answered at the end, a warm reboot brought the board back.
- Every data page was a bounce page (the user pages lie above 4 GiB), at addresses from `0x420000` to `0x3b31d000`, so pages at and above `0x2c000000`, which stopped the firmware with entries of form 0, are read and written with form 1.
- The one failure: the receive of 64 bytes at offset 0 in the `-M 4097` run returned the bytes the buffer held before (`5a`), with a done message of the full count; its entry was `0xc0049f00` (bounce page `0x49f000`). The same case passed in the 15 other runs that have it (7 of `-M 64`, 8 of the quick profile), 5 of them printed with bounce pages from `0x6a9000` to `0x39d9d000`. The cause is in the section "Old page contents with the window bits in an entry (Pi 4)" **[M]**.
- `tools/bulk-test.sh`: `run` 3 of 4 the first time (wired +99 pages against the limit 64) and 4 of 4 the second; `abort` 5 of 5 and 4 of 4.

What follows: the form of the page entries was the reason no bulk data arrived on the Pi 4 **[M]**. A receive pagelist takes the same form **[M]**. The one failed receive is explained and removed in the next section. Open: the count field above 1 for more than two pages in one entry beyond what the full profile sends, and the Zero 2 W with this build (its card is in the Pi 3 B) **[U]**.

### Old page contents with the window bits in an entry (Pi 4)

The question: where the one receive of 612 with old buffer contents came from.

Read first **[R]** (releng/15.1 `sys/arm64/arm64/busdma_bounce.c`, `bounce_bus_dmamap_sync`): a sync with `PREREAD | PREWRITE`, which 0004 asks for a receive, takes the `PREWRITE` branch only; it copies the user data into the bounce page and writes the lines back without dropping them from the cache. `POSTREAD` invalidates the lines of the bounce page and then copies it to the user page. So after the transfer the ARM reads RAM, and the sync is not the cause.

How often, Pi 4, `vchiq.ko` of the section above, `bulk_debug` 1, `bulk-test -m run -p quick -M 64 -r 25` twenty times (500 tables of 12 cases) **[M]**:
- 5981 of 6000 cases passed. The 19 failures fell on 8 of the 12 cases, the 1-byte case at offset 3 and seven of the eight cases of 61 and 64 bytes, so the fault is not tied to the receive without fragments. No `mbox0` line.
- In 19 of 19 the first wrong byte is the first byte of the data or lies at a multiple of 32 in the page of the *transmit*. Four of them (61 or 64 bytes at offset 3, wrong from byte 29 on) arrive through the head fragment of the receive, where byte 29 is no boundary of anything; in the transmit page it is byte 32.
- Among the wrong bytes: the test pattern of another case, the `5a` fill of a receive buffer, and twice text of kernel messages. None of that is in the transfer that failed, all of it is what a page may have held before.
- The kernel lines of the last 149 or so cases of each batch were kept (the message buffer holds no more). Of 2460 transmits that had at least 20 cases before them in those lines: the transmit page had been a transmit page before, 6 of 66 failed; it had only been a receive page before, 0 of 47; it does not appear before, 3 of 2347. In the 6 the wrong bytes start in a 32-byte block that the earlier transmit touched; in two of them they are bytes of that block next to the earlier data, which that transfer did not send.

So the firmware returned, for 32-byte blocks of a transmit page it had read in an earlier transfer, what the page held then **[M]**. Where it keeps those blocks is not known **[U]**.

One page for every bulk (`hw.vchiq.bulk_floor=0x1000000`, quick profile `-M 64`; the freed block is taken again, so the page of a transmit is the page of the transfers before it) **[M]**:
- Data block mapped uncached by the ARM (`hw.vchiq.bulk_floor_uncached=1`): 33 of 240. Mapped cached: 30 of 240. So the ARM data cache is not where the old blocks are kept.
- `bulk_debug` 2, one table, 5 of 12: the 61 bytes at offset 0 came back as `ff` and 60 zero bytes, which is what the page held at its first transmit (one byte `ff` in a zeroed page), while the block held `5a` before the copy and the pattern after it. The receive of 64 bytes at offset 0 (no fragments) left `5a` in RAM, read with the lines invalidated, at the done message and 200 ms later: the firmware's write did not reach RAM either.
- The full profile on that block ended in a reset of the board within two minutes of its start, with no panic text in the log; the cause is open **[U]** (it was not repeated).

The top two bits of the entry are the cause **[M]**. Until this section 0004 wrote an entry of form 1 as the top two bits of the bus address (the `0xC0000000` window), the page number shifted left by 8 and the count. With `hw.vchiq.bulk_alias=0` the same module writes the page number and the count only:

| Pi 4, `-M 64` tables | window bits in the entry | no bits above the page number |
|---|---|---|
| normal path, 500 tables | 5981 of 6000 | 6000 of 6000 |
| one page for every bulk, in turn in one load | 16 of 60, then 18 of 60 | 240 of 240, then 60 of 60 |

- A build for this test that put the page number of the whole bus address into the entry (the window in bits 26 and 27) passed 4 of 12 on the one page with each of the windows 1, 2 and 3 and 12 of 12 with window 0, which is the same entry as above.
- The earlier result that the top two bits "change nothing" (section "The entry form of the Pi 4 firmware") stands for which page the firmware reads; it was measured on a block read once.

The change **[R]** (`patches/0004`, `vchiq_2835_arm.c`, `bulk_entry_bus`): an entry of form 1 gets no bits above the page number; form 0 keeps the window of the bus address as before. `hw.vchiq.bulk_alias` 0 to 3 still replaces the top two bits in both forms, so 3 brings the fault back for a test; the entries of a `bulk_debug` 3 probe transmit follow the same rule. Host test `tests/bulk-probe-test.sh`: 81 of 81, helper lines 100% **[M]**.

With the change, `vchiq.ko` SHA-256 `0b7edb1a...c8592` built on each board with `-Werror`, default tunables **[M]**:

| board | run | passed |
|---|---|---|
| Pi 4 | `-M 64`, 500 tables, `bulk_debug` 1 | 6000 of 6000 |
| Pi 4 | one page for every bulk, 20 tables | 240 of 240 |
| Pi 4 | the same with `bulk_alias=3` (control), 5 tables | 17 of 60 |
| Pi 4 | the same with `bulk_alias=-1` again, 5 tables | 60 of 60 |
| Pi 4 | full profile | 168 of 168 |
| Pi 4 | `tools/bulk-test.sh run`, `-p full run`, `abort` | 40 of 40, 168 of 168, 5 of 5 |
| Pi 3 B (form 0) | `-M 64`, 100 tables, module before the change | 1200 of 1200 |
| Pi 3 B (form 0) | `-M 64`, 100 tables | 1200 of 1200 |
| Pi 3 B (form 0) | `tools/bulk-test.sh run`, `-p full run`, `abort` | 40 of 40, 168 of 168, 5 of 5 |

- Pi 4: no `mbox0` line in the load, `dev.cpu.0.freq` answered at the end. The script verdicts: `run` 3 of 4 (wired +103 pages against the limit 64 in the first measured run of the load), `-p full run` 4 of 4, `abort` 4 of 4.
- Pi 3 B: entries printed with the window as before (`0xe5980000` for the page `0x25980000`). Script verdicts: `run` 3 of 4 (wired +121 pages, first measured run of the load), `-p full run` 4 of 4, `abort` 4 of 4.
- Sound on the Pi 4 with these modules: `play-test.sh -o jack` passed (callbacks +329, underruns 0), `cycle-test.sh` `refuse` 6 of 6, `-n 20 -o jack cycles` 20 of 20, `-n 5 -o jack playing` 5 of 5; the same four results with the modules before the change. The jack was not listened to.

Open **[U]**: what in the firmware keeps the old blocks and why bits above the page number switch it on (no check from the ARM side is known); whether a late write of such a block can change RAM after the transfer (the receive on the one page never reached RAM; check: fill a page, use it for a receive with `bulk_alias=3`, read it for some seconds); the reset in the full profile on one page; the Zero 2 W with this build.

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

### Why busdma bounces pages far below lowaddr

The data tag is created with alignment 1, boundary `PAGE_SIZE`, lowaddr `vchiq_data_lowaddr()` and no `BUS_DMA_COHERENT` flag (`patches/0004`, `vchiq_2835_arm.c`), so it is a non-coherent tag **[R]**. Source facts **[R]** (releng/15.1 `sys/arm64/arm64/busdma_bounce.c`):

- `must_bounce` returns true if `cacheline_bounce` is true, or if the tag could bounce and `addr_needs_bounce` (address above lowaddr, alignment, exclusion window) holds. `cacheline_bounce` is false for a `BF_COHERENT` tag and for a map flagged `DMAMAP_FROM_DMAMEM`, `DMAMAP_COHERENT` or `DMAMAP_MBUF`; otherwise it is true when `(paddr | size) & (dcache_line_size - 1)` is not 0. A user buffer loaded through `bounce_bus_dmamap_load_buffer` has none of those map flags.
- The test is made per chunk, not per buffer: the loop cuts a chunk at the page end (`sgsize = MIN(buflen, PAGE_SIZE - (curaddr & PAGE_MASK))`) and calls `must_bounce(dmat, map, curaddr, sgsize)` on it (load loop in `bounce_bus_dmamap_load_buffer`). So only a chunk that starts on a cache line and has a length that is a cache line multiple goes straight to the device; the first and the last chunk of a buffer that does not start or end on a line are bounced; the whole pages between them are not.
- The address of the user page plays no part in that decision. The user page can lie anywhere below lowaddr, the bounce page is a page of the zone's pool, taken by `contigmalloc` from the bottom of memory up to lowaddr, and it is low because the pool lies there, not because the user page was out of reach.

Measured on the Zero 2 W **[M]** (`hw.vchiq.bulk_debug` 1, quick profile with `-M`, zone 1 = lowaddr `0x3fffffff`, alignment 4096, `total_bpages` 4096, `free_bpages` 4096, `active_bpages` 0, `reserved_bpages` 0, `total_deferred` 0 before and after every run; `lowaddr` of the zone and the pool size did not change):

| run | cases passed | `total_bounced` before, after | page entries printed | entries with "1 bounced", with "0 bounced" |
|---|---|---|---|---|
| `-M 1 -x` | 4 of 4 | 4, 8 | 4 | 4, 0 |
| `-M 1` | 4 of 4 | 8, 20 | 8 | 8, 0 |
| `-M 64` | 12 of 12 | 20, 53 | 24 | 18, 2 |
| `-M 4097` | 28 of 28 | 53, 131 | 60 | 30, 8 (the other 22 are entries of several pages, partly bounced) |

- Every 1-byte bulk is bounced at offsets 0, 3, 63 and 4093: its length is not a line multiple, so offset 0 does not help. Examples: user page `0x186ce000` bounced to `0xfec5000`; user page `0x1a399000` to `0xfec9000`; the bounce pages run upward from `0xfec5000` one page per bulk. `total_bounced` grows by more than the entries printed (for example 33 against 24 in `-M 64`, 78 against 60 in `-M 4097`); why is **[U]** (check: read where `total_bounced` is incremented in `add_bounce_page`; the pagelist and fragment tags may also bounce).
- The only 2 of 24 entries of `-M 64` that were not bounced are the two cases of 64 bytes at offset 0 (transmit: user page `0x16a87000`, pagelist entry `phys` equal to it; receive, type 1: user page `0x5bb3000`, same): start and length are line multiples. The same 64 bytes at offsets 3, 63 and 4093 are bounced, the receives with type 2 (partial lines, fragments). The cache line size the kernel uses (`dcache_line_size`) was not read **[U]** (check: kgdb or a printf of the variable on the board); the cases above fit 64.
- With a lowaddr of `0x3fffffff` on a board with 443 MB of RAM nothing can exceed lowaddr, so every bounce counted above is a `cacheline_bounce`; the earlier observation (user page `0x1a4aa000`, bounce page `0xd2f6000`) is the same effect **[M]** for the pages above, **[R]** for that earlier pair, whose size was not recorded.

Consequences for the Pi 4 **[R]**: a bulk whose start or length is not a cache line multiple bounces its first and last chunk whatever the address of the user page, so `total_bounced` of zone 1 on the Pi 4 does not show that the VideoCore could not reach a page, and a bounce page below `0x31e00000` is the normal case for any such buffer.

Proposed change to 0004, not made **[U]**: none is needed for correctness. A `BUS_DMA_COHERENT` tag would skip `cacheline_bounce`, but the bulk data is cached user memory on a non-coherent path, so skipping it would leave partial lines to be overwritten by the device (check before any such change: what `bounce_bus_dmamap_sync` does for a coherent tag). A test that wants a bulk with no bounce page uses a cache-line-aligned start and length (`-M 64` at offset 0, which `bulk-test` has) **[M]**.
