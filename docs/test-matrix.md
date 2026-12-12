# Test table for 0.1.0

What was run on which board, FreeBSD 15.1 GENERIC, modules built on the board with `patches/0001` to `0004`. Every cell is **[M]** unless it says otherwise; "not run" means no result is recorded, with the check in the last column. The runs and their output are described in [background.md](background.md).

The host tests (`make test`, ten scripts) pass in full, among them `bulk-probe-test.sh` 81 of 81 and `bulk-test-test.sh` 70 of 70.

## Sound

| Check | Pi 4 Model B | Pi 3 Model B | Zero 2 W | How to check |
| --- | --- | --- | --- | --- |
| Both modules build with `-Werror` | yes | yes | yes | `make all SYSDIR=/usr/src/sys` |
| `pcm0: <VCHIQ audio> on vchiq0`, `/dev/sndstat` | yes | yes | not recorded apart from the reload row | `cat /dev/sndstat` |
| Tone, counters grow | pass | pass (callbacks +329, underruns 0) | not run | `tools/play-test.sh -o jack` |
| Heard on the 3.5 mm jack | melody heard | tone and tune heard | no jack | `tools/play-test.sh -l` |
| HDMI (`dest=2`) | not run | not run | not run | a monitor with speakers, `sysctl dev.pcm.0.dest=2` |
| `vchiq` refuses to unload | 6 of 6 | 6 of 6 | not run | `tools/cycle-test.sh refuse` |
| Unload, load, tone | 20 of 20 | 20 of 20 | 20 of 20 | `tools/cycle-test.sh -n 20 cycles` |
| Unload while a tone plays | 5 of 5 | 5 of 5 | not run | `tools/cycle-test.sh -n 5 playing` |
| 100 reloads, memory returned | not run | failed twice: 100 of 100 cycles, malloc types and zones flat, wired pages +311 and +155 against a limit of 64; cause open | not run | `tools/cycle-test.sh -n 100 leak` |
| Start at boot through `kld_list` | not run | 3 of 3 restarts, `boot-check.sh` 7 of 7 each, 8 of 8 with the tone | not run | `tools/boot-check.sh` after a boot |
| Boot from power-off, start through `loader.conf` | not run | not run | not run | the same script after a power cycle |

The Pi 4 sound rows were taken with the final patches; the Pi 3 B sound rows with a build before the last changes to 0004 (the boot row with the final patches). The Zero 2 W row is from a build before the last two changes to 0004; those change page entries only for `brcm,bcm2711-vchiq` **[R]**, and the board has not run since **[U]** (check: the rows above on the Zero 2 W).

## Bulk transfers (0004, not used by the audio driver)

| Check | Pi 4 Model B | Pi 3 Model B | Zero 2 W (earlier build) |
| --- | --- | --- | --- |
| `bulk-test.sh run` (quick) | 40 of 40, six times | 40 of 40 | 40 of 40 |
| `bulk-test.sh -p full run` | 168 of 168 | 168 of 168 | 336 of 336 (`-r 2`) |
| `bulk-test.sh -a 5 abort` | 5 of 5 | 5 of 5 | 5 of 5 |
| 64-byte table, repeated | 6000 of 6000 | 1200 of 1200 | not run |

## Open

- Pi 4: a reset of the board in the full profile with the test-only `hw.vchiq.bulk_floor` set; what in the firmware returned old blocks when the window bits were in an entry.
- Pi 3 B: the wired-page growth in `leak`; no idle control was taken.
- armv7: the patched sources build (cross-build on the Pi 4), nothing was run on a 32-bit board **[U]** (check: a kernel with the patches on such a board, a tone on the jack).
