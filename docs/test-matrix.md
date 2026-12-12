# Test table for 0.2.0

What was run on which board, FreeBSD 15.1 GENERIC, modules built on the board with `patches/0001` to `0004`. Every cell is **[M]** unless it says otherwise; "not run" means no result is recorded, with the check in the last column. The runs and their output are described in [background.md](background.md).

The host tests (`make test`, thirteen scripts) pass in full, among them `bulk-probe-test.sh` 81 of 81, `bulk-test-test.sh` 70 of 70, `i2s-calc-test.sh` 32 of 32, `i2s-test-test.sh` 22 of 22 and `pwmaudio-test.sh` 38 of 38.

`vchiq`, `bcm2835_audio` and the patches did not change after 0.1.0; the rows of "Sound" and "Bulk transfers" are those of 0.1.0.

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

## New modules in 0.2.0 (Pi 3 Model B only)

Neither module was built or loaded on the Pi 4 or the Zero 2 W, and nothing was listened to. "Module's own build" is the build of the module before it was joined with the rest of the tree; its sources are the released ones.

| Check | `bcm2835_i2s` | `bcm2835_pwmaudio` | How to check |
| --- | --- | --- | --- |
| All four modules build with `-Werror`, `make install DESTDIR=...` stages them and four manual pages | yes | yes | `make all`, `make install DESTDIR=/stage` |
| Loads and attaches | yes, with `hw.bcm2835_i2s.attach_disabled=1` (the stock device tree disables the node) | module's own build: yes, `bcm2835_audio` not loaded. Released build on a board started with `bcm2835_audio` in `kld_list`: refused, "PWM block in use", 2 of 2 | `kldload`, `dmesg` |
| Self-test without wiring | 20 of 20 (10 polled, 10 DMA); module's own build at 48 kHz 40 of 40, 96 kHz 23 of 24, 192 kHz 13 of 14 | none | `tools/i2s-test.sh -n 10 selftest` |
| Loop-back with a jumper | not run | none | `tools/i2s-test.sh -n 5 loopback` |
| Tone, counters grow | not run (no codec wired) | module's own build: pass, callbacks +291, underruns 0; not repeated with the released build | `tools/play-test.sh -u 0 -d /dev/dsp0 -s 3` |
| Load, play, unload | module's own build: reload 10 of 10 | module's own build: 5 of 5 | [i2s.md](i2s.md), [pwm-audio.md](pwm-audio.md) |
| Heard | not run | not run | a DAC on the header; `tools/play-test.sh -u 0 -d /dev/dsp0 -l` |

## Open

- `bcm2835_pwmaudio`: playback with the released build after a start without `bcm2835_audio`; which step makes the firmware enable the PWM block and whether it lets go before a restart.
- `bcm2835_i2s`: the 96 kHz and 192 kHz self-test misses (1 of 24, 1 of 14), the loop-back run, a codec on the header.

- Pi 4: a reset of the board in the full profile with the test-only `hw.vchiq.bulk_floor` set; what in the firmware returned old blocks when the window bits were in an entry.
- Pi 3 B: the wired-page growth in `leak`; no idle control was taken.
- armv7: the patched sources build (cross-build on the Pi 4), nothing was run on a 32-bit board **[U]** (check: a kernel with the patches on such a board, a tone on the jack).
