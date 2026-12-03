# The code in FreeBSD: history and branches

Marks as in [background.md](background.md). Sources: the FreeBSD git history (commit hashes below), reviews.freebsd.org, bugs.freebsd.org, and the 15.1 tree on the Pi 4. Every fact here is **[R]** unless marked.

## In the 15.1 tree

- `sys/conf/files.arm64` lists the VCHIQ files as `optional vchiq soc_brcm_bcm2837 fdt` and `bcm2835_audio.c` as `optional sound vchiq fdt`, each with `-DUSE_VCHIQ_ARM -D__VCCOREVER__=0x04000000 -I$S/contrib/vchiq`; `vchiq_2835_arm.c` and `vchiq_arm.c` add `-Wno-unused`. `driver/vchiq.mk` uses these flags.
- `vchiq` has no `conf/options` entry: the kernel line would be `device vchiq`. No file under `sys/arm64/conf/` names it, `std.broadcom` included; `sys/modules/` has no directory for it.
- The armv7 side (`files.bcm283x`, `sys/arm/conf/GENERIC`) has `device vchiq`.
- Stock detach of `vchiq` tears down the interrupt and memory under the running firmware, and stock `bcm2835_audio` detach releases a closed service a second time; 0003 handles both, and also frees the shim service after a retried close, makes `vchiq_shutdown` wait for its mutex but return retry, with the instance kept, while a service removal is interrupted by a signal, publishes the audio service handle after the open, and corrects the `freebuffer` sysctl description.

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
| `97e24b41d2d2` (Aug 2026, D58889) | vchiq: an integer overflow in `VCHIQ_IOC_QUEUE_MESSAGE` and user-address checks in `vchiq_copy_from_user()`; on main only |

None of the three 2026 fixes is in `releng/15.1`, so the modules built here carry none of them. `/dev/vchiq` is mode 0600 (root only), which limits the ioctl issue to root.

## Why arm64 GENERIC has no `vchiq`

- Until Nov 2025 the code was not ported to 64 bits; the arm64 lines in `files.arm64` had existed since 2016 without a config that used them. Supported by the commit message of `aa6b871ea77e` and the 15.1 file contents, and by what this project measured before 0001.
- The port waited in review D37878 from Dec 2022 and landed with no recorded accept; the review records no 64-bit, DMA or cache objection. Why it waited is not stated.
- After it landed, `device vchiq` went into `std.broadcom` on main only; it is not in stable/15, releng/15.1 or releng/15.2, and the commit has no `MFC after` line. Whether a merge to 15 is planned is **[U]**.
- No source found states a design reason for leaving it out. The freebsd-arm list was not searched page by page **[U]**.
- Bug 274804 (open) asks for HDMI audio on the Pi 4, 400 and 3B through a custom kernel config.

## What this means for the patches here

The patches are against 15.1 and are needed there. FreeBSD main already has its own 64-bit port that overlaps 0001, 0002 and 0004, and the double release fixed in 0003 is fixed on main and in 15.2. Before anything is sent, each patch has to be compared with main: what of it main lacks (the `vchiq` unload refusal, the audio detach states, the busdma bounce below 1 GiB, the abort and tail fixes) is what could be offered **[U]** (check: apply `patches/` to `releng/15.2` and to main and read what is left).
