# Test table for 0.3.0

What was run on which board. Pi 4, Pi 3 B and Zero 2 W: FreeBSD 15.1 GENERIC (arm64) with modules built on the board; Pi 2 Model B v1.1: FreeBSD 15.2 armv7, the stock kernel and a kernel built with `patches/0001` to `0004`. Every cell is **[M]** unless it says otherwise; "not run" means no result is recorded, with the check in the last column. The runs are described in [background.md](background.md).

The host tests (`make test`, fourteen scripts) pass in full, among them `bulk-test-test.sh` 91 of 91, `bulk-probe-test.sh` 93 of 93, `boot-check-test.sh` 22 of 22, `cycle-test-test.sh` 37 of 37, `play-test-test.sh` 18 of 18, `dmaring-test.sh` 18 of 18, `pwmaudio-test.sh` 34 of 34, `i2s-calc-test.sh` 32 of 32 and `i2s-test-test.sh` 23 of 23.

The Pi 4 columns are those of 0.2.0: no run was made on the Pi 4 for 0.3.0, and the final patch 0004 (armv7 port, 64-byte fragments, probe block taken in the sysctl) has not run there **[U]** (check: rebuild, `bulk-test.sh` quick, full and abort, a tone on the jack).

## Sound

| Check | Pi 4 B | Pi 3 B | Zero 2 W | Pi 2 B, stock kernel | Pi 2 B, patched kernel | How to check |
| --- | --- | --- | --- | --- | --- | --- |
| Both modules build with `-Werror` | yes | yes | yes | in the kernel | yes (armv7) | `make all SYSDIR=/usr/src/sys` |
| `pcm0: <VCHIQ audio> on vchiq0` | yes | yes | yes | yes | yes | `cat /dev/sndstat` |
| 3 s tones play to the end | pass | pass (callbacks +329, underruns 0) | not run (no jack) | 27 of 45 right after a boot, 30 of 45 after seven minutes, the rest `EAGAIN` | 8 of 8 right after a boot (two boots), 45 of 45 with the jack set (four formats at five rates, tune, volume, 20 open and close) | `tools/melody tone 440 3`, `tools/play-test.sh -o jack` |
| Heard on the 3.5 mm jack | melody heard | tone and tune heard | no jack | tone and tune heard (owner, 17 minutes after a boot) | not run | `tools/play-test.sh -l` |
| HDMI (`dest=2`) | not run | not run | counters pass (callbacks +329, underruns 0), not listened to | not run | not run | `sysctl dev.pcm.0.dest=2`, `tools/play-test.sh -o hdmi` |
| `vchiq` refuses to unload | 6 of 6 | 6 of 6 | 6 of 6 | in the kernel | in the kernel | `tools/cycle-test.sh refuse` |
| Unload, load, tone | 20 of 20 | 20 of 20 | 20 of 20 | in the kernel | in the kernel | `tools/cycle-test.sh -n 20 cycles` |
| Unload while a tone plays | 5 of 5 | 5 of 5 | 5 of 5 | in the kernel | in the kernel | `tools/cycle-test.sh -n 5 playing` |
| 100 reloads, memory returned | not run | 2 of 2 runs (wired +33 and +25, 109 of 109 cycles each; limit 64) | not run | in the kernel | in the kernel | `tools/cycle-test.sh -n 100 leak` |
| Start at boot through `kld_list` | not run | 3 of 3 restarts | 3 of 3 restarts, `boot-check.sh -p` 8 of 8 each | in the kernel | in the kernel | `tools/boot-check.sh -p` after a boot |
| Boot from power-off, `loader.conf` | not run | not run | not run | not run | not run | the same script after a power cycle |

The Pi 4 rows were taken with the 0.2.0 patches. The Pi 3 B sound and bulk rows other than `leak` and boot were taken with builds before the last changes to 0004; the changes since 0.2.0 touch page entries only for `brcm,bcm2711-vchiq` **[R]**, and the 64-byte line was already the arm64 value **[R]**. The stock armv7 kernel cuts tones short in every boot tried; with the patched kernel no tone was cut short. Cause: [background.md](background.md).

## Bulk transfers (0004, not used by the audio driver)

| Check | Pi 4 B | Pi 3 B | Zero 2 W | Pi 2 B, patched kernel |
| --- | --- | --- | --- | --- |
| `bulk-test.sh run` (quick) | 40 of 40, six times | 40 of 40 | 40 of 40 | 40 of 40 |
| `bulk-test.sh -p full run` | 168 of 168 | 168 of 168 | 168 of 168 | 168 of 168 |
| `bulk-test.sh -p aligned run` | not run | not run | 27 of 27, 0 bounce pages | 27 of 27 |
| `bulk-test.sh -a 5 abort` | 5 of 5 | 5 of 5 | 5 of 5 | 5 of 5, no leak |
| 64-byte table, repeated | 6000 of 6000 | 1200 of 1200 | 1200 of 1200 (`-M 64 -r 100`) | not run |
| `hw.vchiq.bulk_floor` copy path | not run | not run | 40 of 40; `0x10000000` 600 of 600 | `0x10000000` 40 of 40 |
| `hw.vchiq.bulk_debug` 3, probe block taken in the sysctl | not run | not run | 16 MiB block in 0.22 s, 12 transmits, 0 refusals (before: 3); 256 MiB refused after 10 tries in 0.48 s | not run |

The memory step of `bulk-test.sh` fails on the Zero 2 W in the first run after a `vchiq` load (wired +81 to +149 against a limit of 64; later runs +1 or +2) with correct data every time; the cause is **[U]** (check: `-w 256` on the first run). With the 32-byte line of 0001 to 0003 on armv7 every receive that starts or ends inside a 64-byte line returned wrong data (`run` 3 of 4); with 64-byte fragments in 0004 it passes.

## `bcm2835_i2s`

| Check | Pi 3 B | Zero 2 W | Pi 2 B | How to check |
| --- | --- | --- | --- | --- |
| Builds with `-Werror` | yes | yes | yes (armv7) | `make all` |
| Attaches | with `hw.bcm2835_i2s.attach_disabled=1` (the stock device tree disables the node) | with the tunable, and without it after `dtparam=i2s=on` | with the tunable | `kldload`, `dmesg` |
| PCM clock entry `0x098` | 5 of 5 | 5 of 5 (entry `0x070` 3 of 3 without echo) | 5 of 5 | `sysctl dev.bcm2835_i2s.0.clock_probe` |
| DIVF scale 4096 | yes (48 kHz gives 47996 Hz) | yes (47996 Hz), PLLD 500 MHz | not run | `tools/i2s-test.sh selftest` |
| Self-test without wiring (DMA, 48, 96, 192 kHz) | 260 of 260 over 3 loads, no TX FIFO error | 18 of 18 both ways | 20 of 20 | `tools/i2s-test.sh -n 10 selftest` |
| `pcm` from a sound card node | not run | not run (the node alone creates no pcm) | not possible: armv7 has no `audio_soc` | an overlay, [i2s.md](i2s.md) |
| Loop-back with a jumper | not run | not run | not run | `tools/i2s-test.sh -n 5 loopback` |
| Playback through a DAC, recording, PDM | not run, recording and PDM not written | not run | not run | [i2s.md](i2s.md) |

Before the chain of control blocks the Pi 3 B self-test passed 48 kHz 10 of 10, 96 kHz 28 of 30 and 192 kHz 4 of 30, every error right after block 2.

## `bcm2835_pwmaudio`

| Check | Pi 3 B | Pi 2 B | Zero 2 W | How to check |
| --- | --- | --- | --- | --- |
| Builds with `-Werror` | yes | yes (armv7) | yes | `make all` |
| Attaches | after a fresh start (`CTL 0`) | after a boot with `nextboot -e hint.pcm.0.disabled=1`; beside the built-in `bcm2835_audio` it reads `CTL 0x0000a1a1` and refuses, 2 of 2 | loads, does not attach (not in its board list), prints nothing | `kldload`, `dmesg` |
| Refuses once the firmware has the block | 6 of 6 after the first tone to the jack through `bcm2835_audio`; unload, idle and an HDMI tone do not undo it; `kldload bcm2835_audio` alone leaves `CTL 0` | as above | not applicable | `dmesg` after `kldload` |
| Tone, counters grow | pass (callbacks +291, underruns 0) | 5 of 5, no underruns, gaps or DMA errors | not applicable | `tools/play-test.sh -u 0 -d /dev/dsp0 -s 3` |
| Load, play, unload | 5 of 5; unload while playing 5 of 5; reload and play 5 of 5 | 5 of 5 | not applicable | `tools/cycle-test.sh -m bcm2835_pwmaudio` |
| 100 reloads, memory returned | 128 of 128, wired +46 (limit 64), no malloc type or zone grows (`-u 1 -w 25`); with 5 warm-up cycles it fails (+128, +184) | not run | not run | `tools/cycle-test.sh -m bcm2835_pwmaudio -u 1 -w 25 -n 100 leak` |
| Volume through the mixer | reads back 0, 0.25, 0.5, 1, 0.75; play-test passes at each (5 of 5); 5 changes during a tone without underruns; sides set separately; reload while playing 10 of 10 | not run | not applicable | `mixer -f /dev/mixerN vol=0.5` |
| Signal level changes with the mixer | host tests only | not run | not applicable | listen, [pwm-audio.md](pwm-audio.md) |
| Heard | not run | not run | not applicable | [pwm-audio.md](pwm-audio.md) |

The PWM FIFO holds 16 words. In some boots `GAPO1` and `GAPO2` are set in every pump pass of every stream (360 to 550 a second) with the rate within 0.06% and 0 underruns; in three other boots there were 0 to 4 gaps per stream. Cause and audibility are **[U]**. After detach the PWM clock stays stopped and `bcm2835_audio` to the jack gets `EAGAIN` until a restart.

## Open

- `bcm2835_pwmaudio`: listening on the Pi 3 B and Pi 2 B (volume, ramps, left and right); the gap state; the stopped clock after detach.
- `bcm2835_i2s`: loop-back, a DAC on the header, recording, PDM.
- Pi 4: the final 0004, `bcm2835_i2s` (`clock_probe`, self-test), start at boot, `leak`, a reset of the board in the full profile with the test-only `hw.vchiq.bulk_floor` set; what in the firmware returned old blocks when the window bits were in an entry.
- Pi 2 B: HDMI; `bulk-test.sh run` on a kernel with 0001 to 0003 only.
- Boot from power-off and `loader.conf` on every board.
- Pi 5: reading only, no board run **[R]**; a USB audio card through `snd_uaudio` is the expected route **[U]** (check: a USB card, playback N of N).
