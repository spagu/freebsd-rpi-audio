# The code in FreeBSD: history and branches

Marks as in [background.md](background.md). Sources: the FreeBSD git history (commit hashes below), reviews.freebsd.org, bugs.freebsd.org, and the 15.1 tree on the Pi 4. Every fact here is **[R]** unless marked.

## In the 15.1 tree

- `sys/conf/files.arm64` lists the VCHIQ files as `optional vchiq soc_brcm_bcm2837 fdt` and `bcm2835_audio.c` as `optional sound vchiq fdt`, each with `-DUSE_VCHIQ_ARM -D__VCCOREVER__=0x04000000 -I$S/contrib/vchiq`; `vchiq_2835_arm.c` and `vchiq_arm.c` add `-Wno-unused`. `driver/vchiq.mk` uses these flags.
- `vchiq` has no `conf/options` entry: the kernel line would be `device vchiq`. No file under `sys/arm64/conf/` names it, `std.broadcom` included; `sys/modules/` has no directory for it.
- The armv7 side (`files.bcm283x`, `sys/arm/conf/GENERIC`) has `device vchiq`.
- Stock detach of `vchiq` tears down the interrupt and memory under the running firmware, and stock `bcm2835_audio` detach releases a closed service a second time. 0003 handles both: `vchiq` refuses to detach (`EBUSY`, so `kldunload vchiq` fails), and `bcm2835_audio` detach undoes only what attach and `delayed_init` completed (hook, sysctl nodes in a softc context, worker thread, service close and disconnect with a bounded retry, `pcm_unregister`, softc). It also stops the audio worker for good (the state is tested inside the wait loop; a running stream is stopped first), makes `identify` add the `pcm` child once, frees the shim service after a retried close, makes `vchiq_shutdown` wait for its mutex but return retry, with the instance kept, while a service removal is interrupted by a signal, publishes the audio service handle after the open, and corrects the `freebuffer` sysctl description. **[R]** `patches/0003-vchiq-detach.patch`.
- What the other three change, in one line each **[R]**: 0001 makes the vchiq code 64-bit clean (log formats, casts, fixed-width pagelist, semaphores of the remote events kept outside the shared structure, barriers around the doorbell, a doorbell guard until the state is initialised, an attach error path, the `brcm,bcm2836-vchiq` compatible string); 0002 gives the audio messages 32-bit fields and a constant write cookie; 0004 sends bulk data through one busdma tag (bounce below 1 GiB, one segment per page, held pages, page offset kept), frees a bulk that completes with 0 bytes, clamps the firmware's count, fixes `msecs_to_jiffies` and `smp_mb`, and adds the sysctl `hw.vchiq.bulk_debug` and the test-only tunables `hw.vchiq.bulk_lowaddr`, `hw.vchiq.bulk_floor` and `hw.vchiq.bulk_floor_watch`.

## History

| Commit | What it did |
| --- | --- |
| `745c4aa5e8f0` (2016) | moved the Pi 3 sources into `files.arm64`; the vchiq lines enter there, with no `device vchiq` in a config |
| `232de4a9c2c0` (2016) | retired the `RPI3` config in favour of GENERIC; whether `RPI3` had `device vchiq` is **[U]** (check: `git show 563193fd0cc5:sys/arm64/conf/RPI3`) |
| `5f702d6d9a87` (2022) | added the `brcm,bcm2711-vchiq` compatible string for the Pi 4 |
| `aa6b871ea77e` (main, Nov 2025, review D37878) | "Add 64 bit support to vchiq": fixed-size shared fields, semaphores by offset, `dsb(sy)`, barriers around `remote_event_signal`, arm64 cache maintenance, bulk transfers on the Pi 4, 64-bit audio message fields; adds `device vchiq` to arm64 `std.broadcom` |
| `7446569bbcb4` (Nov 2025) | vchiq files depend on `fdt` (in stable/15) |
| `b39662fc3886` (Jan 2026) | build with clang 21 (in stable/15 as `5080b342dd63`) |
| `95c04b25323d` (Aug 2026, PR 297187) | `bcm2835_audio`: no second release of a closed service (stable/15 `de60db7469f0`, releng/15.2) |
| `f0778a6f9ba7` (Aug 2026) | `bcm2835_audio`: removes a `chn_intr()` call that recursed on the channel lock (stable/15 `adf4c3336c31`, releng/15.2) |
| `97e24b41d2d2` (Aug 2026, D58889) | vchiq: takes two changes of the Linux staging driver: the shim refactor, and the removal of `vchiq_copy_from_user()`, which fixes an integer overflow in `VCHIQ_IOC_QUEUE_MESSAGE` and unchecked user addresses; `vchi_msg_queue()` and `bcm2835_audio` follow the new interface (touches `vchiq_core.c`, `vchiq_shim.c`, `vchiq_arm.c`, `vchiq_2835_arm.c`). On main only, `MFC after: 2 weeks` **[R]** (not in stable/15 or releng/15.2 at the check below) |

None of the three 2026 fixes is in `releng/15.1`, so the modules built here carry none of them. `/dev/vchiq` is mode 0600 (root only), which limits the ioctl issue to root.

## Why arm64 GENERIC has no `vchiq`

- Until Nov 2025 the code was not ported to 64 bits; the arm64 lines in `files.arm64` had existed since 2016 without a config that used them. Supported by the commit message of `aa6b871ea77e` and the 15.1 file contents, and by what this project measured before 0001.
- The port waited in review D37878 from Dec 2022 and landed with no recorded accept; the review records no 64-bit, DMA or cache objection. Why it waited is not stated.
- After it landed, `device vchiq` went into `std.broadcom` on main only; it is not in stable/15, releng/15.1 or releng/15.2, and the commit has no `MFC after` line. Whether a merge to 15 is planned is **[U]**.
- No source found states a design reason for leaving it out. The freebsd-arm list was not searched page by page **[U]**.
- Bug 274804 (open) asks for HDMI audio on the Pi 4, 400 and 3B through a custom kernel config.

## What this means for the patches here

The patches are against 15.1 and are needed there. FreeBSD main has its own 64-bit port that overlaps 0001, 0002 and 0004 (it is on main only; stable/15 and releng/15.2 do not have it), and the double release fixed in 0003 is fixed on main and in 15.2 by commenting the call out. Sending patches upstream is not a goal of this project; the next section is the record of what the patches still do that main and 15.2 do not.

## Patches against main and releng/15.2

How it was checked **[R]**: `sys/contrib/vchiq` and `sys/arm/broadcom/bcm2835` extracted with `git archive` from `releng/15.1`, `releng/15.2` and `main` of the official FreeBSD source repository (tips `3eb35a58c77`, `1f744007650`, `354fe37781c` at the time), then `patch -p1 --dry-run` per patch, and again with the four patches applied in order (a rejected hunk is skipped, so the later patches see what a rebase would start from). `git apply --3way` was not used: the patch files carry no blob ids to merge from, so there is no base for it. Hunks that were compared by reading are marked **[R]** with the file of main; nothing here was built or run on main or 15.2 **[U]** (check: apply the series to `releng/15.2`, build `driver/` with `SYSDIR` there, load on a board).

| Tree | 0001 | 0002 | 0003 | 0004 (in order after 0001-0003) |
| --- | --- | --- | --- | --- |
| `releng/15.1` | applies | applies | applies | applies |
| `releng/15.2` | applies | applies | 1 of 15 hunks rejected, `bcm2835_audio.c` | applies |
| `main` | 75 of 84 hunks rejected (all of `vchiq_core.c`, `vchiq_arm.c`, `vchiq_core.h`, `vchiq_kern_lib.c`, `vchiq_pagelist.h`, `vchiq_shim.c`; most because the change is already there) | 5 of 7 rejected, `bcm2835_audio.c` and `vc_vchi_audioserv_defs.h` | 5 of 15 rejected, `bcm2835_audio.c`; the other four files apply with offsets | 6 of 20 rejected, `vchiq_2835_arm.c`; `vchi_bsd.h` and `vchiq_core.c` apply with offsets |

Counts on `main` are per patch on the unpatched tree (`--force`, so a hunk that is already there shows as rejected; plain `patch` skips such a file as "previously applied"); the 0004 column is after the earlier patches. 0004 against `main` therefore does not apply as it stands: its bulk path replaces the code that main changed.

### Patch 0001: vchiq 64-bit

On `releng/15.2`: applies, nothing of it is there (the port is not in 15.2). On `main`: most of it is there, in `aa6b871ea77` (D37878).

| Change in 0001 | In main? |
| --- | --- |
| Log formats `%x` with `(unsigned int)` casts become `%p`, `%ju` (`vchiq_arm.c`, `vchiq_core.c`, `vchiq_kern_lib.c`, `vchiq_2835_arm.c` trace) | Yes, `aa6b871ea77`: `vchiq_arm.c` has no `(unsigned int)` cast left, `vchiq_core.c` has 6, all on sizes, indices and message ids |
| `vchiq_dsb()` (`dsb(sy)` on arm64, `dsb()` on armv7) | arm64 only, in effect: main writes the `#if defined(__aarch64__)` at each site (`vchiq_core.c`, `vchiq_core.h`, `vchiq_kmod.c`, `vchiq_2835_arm.c`); no helper macro |
| Semaphores of the remote events kept outside `REMOTE_EVENT_T` (`remote_event_*` take the semaphore) | Same aim, other design: main keeps the semaphore as an offset in the shared word (`uint32_t event`, `offsetof(VCHIQ_STATE_T, ...)`, `ACTUAL_EVENT_SEM_ADDR`) |
| `_Static_assert(sizeof(REMOTE_EVENT_T) == 12)` | No |
| `PAGELIST_T` with `uint32_t` and `uint16_t` fields | Yes, `vchiq_pagelist.h` |
| `g_cache_line_size` 64 on arm64 | Yes |
| `remote_event_signal`: `wmb()` before `fired`, full barrier before reading `armed` (on armv7 `dsb()` through `vchiq_dsb()`) | arm64 only: `wmb`, then `dsb(sy)` under `__aarch64__`. On armv7 main has no barrier between `fired` and `armed`, so the VideoCore can miss the doorbell and leave a `WRITE` unread: the cause of issue #3 on the Pi 2, where the stock armv7 kernel ends 15 to 18 of 45 tones with `EAGAIN` **[M]**; with 0001 8 of 8 and 45 of 45 play **[M]**, and the same fault on main is **[R]** |
| `machine/fdt.h` not included on arm64 | Yes (`vchiq_kmod.c`) |
| `vchi_held_msg_release` and `vchi_msg_hold` handle casts (`vchiq_shim.c`) | Yes (`(size_t)`) |
| Pointer-sized `(uintptr_t)` in `vchiq_init_slots`, `DEBUG_VALUE`, the bulk payload | Yes (`(long)`, `(size_t)`, `uint32_t` payload) |
| `VCHIQ_DMA_LOWADDR` 0x3fffffff in the slots and pagelist tags | No: main keeps `BUS_SPACE_MAXADDR_32BIT` in both |
| Page pointers after the addresses aligned (`PAGELIST_PAGES`, one extra slot) | No: main puts `pages` at `addrs + num_pages` with `uint32_t addrs`, so with an odd page count the `vm_page_t` array is 4-byte aligned **[R]**; the effect on arm64 is **[U]** |
| Doorbell handler ignores a doorbell until `local->initialised`, and reads with `rmb()` | No (`vchiq_kmod.c`, `bcm_vchiq_intr`) |
| `brcm,bcm2836-vchiq` compatible string | No: main has `bcm2835`, `bcm2711` (with `LONG_BULK_SPACE`) only |
| Attach: `vchiq_init()` result checked, interrupt set up after the softc, one error path that releases what was taken | No: main ignores the `vchiq_init()` result and leaves the interrupt and resources on early errors |
| `bulk->remote_data` read from the message as `unsigned int` then `uintptr_t` | No: main reads `((int *)header->data)[0]`, which sign-extends on arm64 (matters only for a bus address with bit 31 set) **[R]** |
| Bulk on the Pi 4 | Different method: main hard-codes the "long address space" for `brcm,bcm2711-vchiq` (page address in the pagelist, shift 4, runs of 0x100); 0004 writes the same entry form for that string (page number shifted left by 8, runs of 256) with no bits above the page number, and bounces pages above 1 GiB; that passes on the Pi 4, 6000 of 6000 cases of the 64-byte table and 168 of 168 of the full profile **[M]**. With the 0xC0000000 window in the top two bits of such an entry the firmware returned old contents of a page read before, 19 of 6000 cases **[M]**. What main's long-address path does, read in the sources of `main` **[R]**: `vchiq_kmod.c` marks `brcm,bcm2711-vchiq` with `LONG_BULK_SPACE` and `bcm_vchiq_attach()` sets `g_long_bulk_space`. In `create_pagelist()` (`vchiq_2835_arm.c`) the macro `VM_PAGE_TO_VC_BULK_PAGE` then takes `VM_PAGE_TO_PHYS()` of each held page and skips `PHYS_TO_VCBUS`, so no window bits are added anywhere; each entry is `((phys >> 4) & ~0xff) + run` stored in a `uint32_t` (the page number shifted left by 8, `run` at most 255), so the entries carry the physical page address and nothing above it. The data pages are not passed through busdma: they are held with `vm_fault_quick_hold_pages()`, and on arm64 `create_pagelist()` calls `cpu_dcache_wbinv_range()` for a receive or `cpu_dcache_wb_range()` for a transmit on the user buffer, then `dsb(sy)` (armv7: `dcache_wbinv_poc()`). A receive whose start or end is not on a cache line gets a fragment from the pool (type `PAGELIST_READ_WITH_FRAGMENTS` plus the fragment index) and `bus_dmamap_sync(..., BUS_DMASYNC_PREREAD)` on the slot memory. At the end `free_pagelist()` invalidates the data cache lines of the received bytes through `pmap_quick_enter_page()` (`invalidate_cachelines_in_range_of_ppage_seq()`, arm64 only, when `actual` is above 0), copies the head and tail from the fragment with `copyout_page()`, calls `vm_page_dirty()` and unwires the pages of a receive, and ends with `dsb(sy)`. Only the pagelist itself goes through busdma (`bus_dmamem_alloc()` with `BUS_DMA_COHERENT`, a tag with `BUS_SPACE_MAXADDR_32BIT`, `PREWRITE` once, no `POSTREAD`); its address for the firmware is `PHYS_TO_VCBUS(pmap_kextract())` (`VCHIQ_ARM_ADDRESS`), which `bcm283x_armc_to_vcbus()` (`bcm2835_vcbus.c`) maps with the `0xC0000000` base for the first 1 GiB of RAM and returns unchanged above it. Main's own code was not run here **[U]** (check: build `vchiq.ko` from `main` without 0004 and run `bulk-test` on the Pi 4) |

Remains of 0001 after a rebase onto main: the `kmod.c` items (doorbell guard, attach error path, `bcm2836` string), the pagelist alignment, the low-GiB tag limit (moot if 0004 stays), the static assert and the unsigned read of `remote_data`. The rest of the patch would be dropped. Rebase work: `vchiq_core.c` and `vchiq_arm.c` hunks drop out, `vchiq_2835_arm.c` and `vchiq_kmod.c` hunks must be rewritten against main's code.

### Patch 0002: bcm2835_audio 64-bit

On `releng/15.2`: applies, nothing of it is there. On `main`: partly.

| Change in 0002 | In main? |
| --- | --- |
| `callback` and `cookie` of `VC_AUDIO_WRITE_T` and `VC_AUDIO_COMPLETE_T` become `uint32_t` | Yes, `aa6b871ea77` (`vc_vchi_audioserv_defs.h`) |
| Pointer to the channel sent through the two fields | Different: main splits `ch` over `callback` and `cookie` and rebuilds the pointer from the firmware's reply (`bcm2835_audio.c`, under `__aarch64__`); 0002 sends a constant cookie, uses the one channel of the softc and rejects any other cookie, so no pointer from the firmware is used |
| `%lld` of the sample counters becomes `%ju` | Yes |
| `_Static_assert` on the three message sizes | No |

Remains: the constant cookie (it removes the use of a pointer the firmware sends back) and the size asserts.

### Patch 0003: detach

On `releng/15.2`: one hunk rejected, in `bcm2835_audio_release()`, because `de60db7469f` (the 15.2 copy of `95c04b25323`) comments out the `vchi_service_release()` call there; the rest applies. On `main`: five hunks rejected in `bcm2835_audio.c` (the callback, the open, the 64-bit cookie code, the worker loop, the worker creation), because of `aa6b871ea77`, `95c04b25323`, `f0778a6f9ba` and `97e24b41d2d2`; the `vchiq_kmod.c`, `vchiq_kern_lib.c`, `vchiq_shim.c` and `vchiq_core.c` hunks apply with offsets.

| Change in 0003 | In main or 15.2? |
| --- | --- |
| No second release of a closed service | Yes by other means: `95c04b25323` comments the release out, `releng/15.2` has it as `de60db7469f`. 0003 calls it only when the close failed |
| `chn_intr()` recursion on the channel lock | Not a 0003 change; fixed by `f0778a6f9ba` (15.2: `adf4c3336c3`). One more `chn_intr()` call remains in the callback on main (`bcm2835_audio.c`) **[R]** |
| `vchiq` detach refused (`EBUSY`), `vchiq_exit()` removed | No: main detach still calls `vchiq_exit()` and frees the resources under the firmware |
| `bcm2835_audio` detach by state (hook, sysctl context, worker, close with retry, `pcm_unregister`, softc) | No: main detach still uses `pcm_getdevinfo()` and frees the lock before the service is closed |
| Audio worker exits when idle at detach; stops a running stream | No |
| `identify` adds the `pcm` child once | No |
| Service handle published after the open, queue drained | No |
| One reader of the audio service queue at a time: the drain after the open and the callback on the slot thread hold an sx lock around the dequeue (without it two readers panicked the Pi 4 in `vchi_msg_dequeue()` during reloads **[M]**) | No |
| Shim service freed after a retried close (`vchiq_shim.c`) | No |
| `vchiq_shutdown` mutex not interruptible, retry kept (`vchiq_kern_lib.c`, `vchiq_core.c`) | No |
| `freebuffer` sysctl description | No |

Remains: everything except the double release. Rebase work: `bcm2835_audio.c` hunks against main's 64-bit code and `97e24b41d2d2`; on 15.2 only the `bcm2835_audio_release()` hunk (the retry loop stays, the conditional release hunk collapses into the 15.2 comment).

### Patch 0004: bulk

On `releng/15.2`: applies after 0001 to 0003. On `main`: six of 20 hunks of `vchiq_2835_arm.c` rejected (the tag comment, the whole `create_pagelist`/`free_pagelist` bodies and the page free), `vchi_bsd.h` and the `vchiq_core.c` hunk apply with offsets.

| Change in 0004 | In main? |
| --- | --- |
| `msecs_to_jiffies` divided by 1000000 (was milliseconds treated as microseconds) | No (`vchi_bsd.h`) |
| `smp_mb` is `mb`, not `wmb` | No |
| One bulk data tag for the driver (`g_data_dma_tag`), bounce below the low GiB, boundary of one page, `BUS_DMA_KEEP_PG_OFFSET`, busdma sync before and after, VideoCore bus address from the segment | No: main reads `VM_PAGE_TO_PHYS` directly, with its own cache maintenance on arm64 |
| `vchiq_complete_bulk` frees a bulk that completed with 0 bytes, clears `remote_data` | No (`vchiq_2835_arm.c`: `&& bulk->actual`) |
| `vchiq_core.c`: `remote_data` kept on the slave when a dummy bulk is made | No (`bulk->remote_data = NULL` unconditionally) |
| `free_pagelist`: `actual` limited to the pagelist length; tail fragment taken from the page where the data ends | No |
| Pages of a transmit released too (`vm_page_unhold_pages`); no leak on the error paths of `create_pagelist` | No: main releases only for `type != PAGELIST_WRITE`, with `vm_page_unwire` |
| Empty or over-size bulk refused (`EINVAL`) | No |
| Builds on armv7 as well as arm64: `vchiq_dcache_inv` and `vchiq_dcache_wbinv` call the arm64 functions on arm64 and `dcache_inv_poc` and `dcache_wbinv_poc` on armv7; `vchiq_phys_mapped` is `PHYS_IN_DMAP` on arm64 and false on armv7; `bulk_floor_copy` maps pages with `pmap_quick_enter_page`; the RAM reads of `bulk_debug` are skipped on armv7 with a message | No: main's armv7 path is its own code **[R]** |
| Bulk receives split at 64-byte lines on both architectures (`g_cache_line_size` 64); with 32 on armv7 every receive that starts or ends inside a 64-byte line returns wrong data on the Pi 2, on the stock 15.2 kernel as on one with 0001 to 0003 (34 of 40 cases of the quick table fail, the aligned table passes 27 of 27), so the fault is in the tree **[M]** | No |
| `hw.vchiq.bulk_debug` (levels 1 to 3, with the search of RAM for the echo at 3; setting 3 takes the probe block in the sysctl write, up to 10 non-sleeping tries, and a refusal is the error of the write, `ENOMEM`), `hw.vchiq.bulk_floor_watch` (seconds, at most 60: re-reads the floor block of a receive from RAM every 100 ms after the bulk ends), `hw.vchiq.bulk_probe_floor`, `hw.vchiq.bulk_probe_size`, `hw.vchiq.bulk_probe_page`, `hw.vchiq.bulk_probe_count`, `hw.vchiq.bulk_probe_form`, `hw.vchiq.bulk_form`, `hw.vchiq.bulk_alias`, `hw.vchiq.bulk_lowaddr`, `hw.vchiq.bulk_floor`, `hw.vchiq.bulk_floor_uncached`, `hw.vchiq.firmware_memory` | No; all are for this project's tests, not for upstream |

Remains: all of it. 0004 is a replacement of main's bulk path, not an addition: a rebase means choosing between main's long-address-space method and the bounce tag, and rewriting both functions; `vchi_bsd.h` and the 0-byte, tail and unhold fixes are independent and small. The final 0004 has run on the Zero 2 W and the Pi 2 B and not on the Pi 4 (the Pi 4 rows are those of 0.2.0, see [test-matrix.md](test-matrix.md)) **[U]** (check: rebuild on the Pi 4 and run `bulk-test.sh` quick, full and abort).

Record of the check: 15.1 and 15.2 contain none of `aa6b871ea77`, `70e73c43a47`, `97e24b41d2d2`; 15.2 has the audio commits `95c04b25323` and `f0778a6f9ba` only as `de60db7469f` and `adf4c3336c3` **[R]**.
