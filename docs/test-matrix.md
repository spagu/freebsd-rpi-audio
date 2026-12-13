# Test table

This is the tree after 0.3.0. Measured after the tag: every Pi 4 cell except the listening; on the Pi 3 B the build, the bulk rows, the jack, reload and unload, the `bcm2835_i2s` self-test and the jack after `bcm2835_pwmaudio` is unloaded; on the Zero 2 W and Pi 2 B the probe instruments, the floor watch, the first `bulk-test.sh` run after a boot, HDMI on the Pi 2 B, `bcm2835_i2s` after the clock manager split and `bcm2835_pwmaudio` (clock registers at detach, probe line); on the Pi 2 B the bulk test on the stock kernel. The other cells are as measured for 0.3.0.

What was run on which board. Pi 4, Pi 3 B and Zero 2 W: FreeBSD 15.1 GENERIC (arm64) with modules built on the board; Pi 2 Model B v1.1: FreeBSD 15.2 armv7, the stock kernel and a kernel built with `patches/0001` to `0004`. Every cell is **[M]** unless it says otherwise; "not run" means no result is recorded, with the check in the last column. The runs are described in [background.md](background.md).

The host tests (`make test`) pass in full, among them `bulk-test-test.sh` 91 of 91, `bulk-probe-test.sh` 93 of 93, `boot-check-test.sh` 22 of 22, `cycle-test-test.sh` 37 of 37, `play-test-test.sh` 18 of 18, `dmaring-test.sh` 18 of 18, `pwmaudio-test.sh` 34 of 34, `i2s-calc-test.sh` 32 of 32 and `i2s-test-test.sh` 23 of 23.

## Sound

| Check | Pi 4 B | Pi 3 B | Zero 2 W | Pi 2 B, stock kernel | Pi 2 B, patched kernel | How to check |
| --- | --- | --- | --- | --- | --- | --- |
| Both modules build with `-Werror` | yes (`SYSDIR` must be the 15.1 tree) | yes | yes | in the kernel | yes (armv7) | `make all SYSDIR=/usr/src/sys` |
| `pcm0: <VCHIQ audio> on vchiq0` | yes | yes | yes | yes | yes | `cat /dev/sndstat` |
| 3 s tones play to the end | pass (callbacks +329, underruns 0) | pass (callbacks +329, underruns 0) | not run (no jack) | 27 of 45 right after a boot, 30 of 45 after seven minutes, the rest `EAGAIN` | 8 of 8 right after a boot (two boots), 45 of 45 with the jack set (four formats at five rates, tune, volume, 20 open and close) | `tools/melody tone 440 3`, `tools/play-test.sh -o jack` |
| Heard on the 3.5 mm jack | melody heard | tone and tune heard | no jack | tone and tune heard (owner, 17 minutes after a boot) | not run | `tools/play-test.sh -l` |
| HDMI (`dest=2`) | not run | not run | counters pass (callbacks +329, underruns 0), not listened to | 1 of 8 tones (the rest `EAGAIN`), as the jack in the same run | 8 of 8 tones, callbacks +331, underruns 0, not listened to | `sysctl dev.pcm.0.dest=2`, `tools/play-test.sh -o hdmi` |
| `vchiq` refuses to unload | 6 of 6 | 6 of 6 | 6 of 6 | in the kernel | in the kernel | `tools/cycle-test.sh refuse` |
| Unload, load, tone | 20 of 20 | 20 of 20 | 20 of 20 | in the kernel | in the kernel | `tools/cycle-test.sh -n 20 cycles` |
| Unload while a tone plays | 5 of 5 | 5 of 5 | 5 of 5 | in the kernel | in the kernel | `tools/cycle-test.sh -n 5 playing` |
| 100 reloads, memory returned | 3 runs of 125 reloads, no malloc type grew; wired +456, +100, +41 (limit 64), so 1 of 3 runs within the limit | 2 of 2 runs (wired +33 and +25, 109 of 109 cycles each; limit 64) | not run | in the kernel | in the kernel | `tools/cycle-test.sh -n 100 leak` |
| Start at boot through `kld_list` | 3 of 3 restarts, `boot-check.sh -p` 8 of 8 each | 3 of 3 restarts | 3 of 3 restarts, `boot-check.sh -p` 8 of 8 each | in the kernel | in the kernel | `tools/boot-check.sh -p` after a boot |
| Boot from power-off, `loader.conf` | not run | not run | not run | not run | not run | the same script after a power cycle |

On the Pi 4 the first `leak` run ended in a kernel panic in `vchi_msg_dequeue()` at about the twelfth reload: the drain after the open and the callback on the slot thread read the service queue at once. 0003 now holds a lock around the dequeue, and the three runs of the row had no panic. Wired pages fell from run to run and grew by 9 in 120 idle seconds; whether they settle below the limit is **[U]** (check: the same run after the board has been up for an hour). The stock armv7 kernel cuts tones short in every boot tried; with the patched kernel no tone was cut short. Cause: [background.md](background.md).

## Bulk transfers (0004, not used by the audio driver)

| Check | Pi 4 B | Pi 3 B | Zero 2 W | Pi 2 B, patched kernel |
| --- | --- | --- | --- | --- |
| `bulk-test.sh run` (quick) | 40 of 40 | 40 of 40 | 40 of 40 | 40 of 40 |
| `bulk-test.sh -p full run` | 168 of 168 | 168 of 168 | 168 of 168 | 168 of 168 |
| `bulk-test.sh -p aligned run` | 27 of 27, 81 bounce pages | 27 of 27, 0 bounce pages | 27 of 27, 0 bounce pages | 27 of 27 |
| `bulk-test.sh -a 5 abort` | 5 of 5 | 5 of 5 | 5 of 5 | 5 of 5, no leak |
| 64-byte table, repeated | 1200 of 1200 (`-M 64 -r 100`) | 1200 of 1200 | 1200 of 1200 (`-M 64 -r 100`) | not run |
| `hw.vchiq.bulk_floor` copy path | `0x10000000` 40 of 40 | not run | 40 of 40; `0x10000000` 600 of 600 | `0x10000000` 40 of 40 |
| `hw.vchiq.bulk_debug` 3, probe block taken in the sysctl | 16 MiB block at once; a 256 MiB block is taken too (8 GB board) | not run | 16 MiB block in 0.22 s, 12 transmits, 0 refusals (before: 3); 256 MiB refused after 10 tries in 0.48 s | not run |
| `bulk_debug` 3, refused probe block | 256 MiB between `0x30000000` and the 1 GiB limit refused 3 of 3, the value stays what it was (0 and 2), then `bulk-test.sh run` 40 of 40 | not run | 256 MiB refused 3 of 3, the value stays what it was, then `bulk-test.sh run` 4 of 4 steps with no `EIO`; a 1 MiB block is taken at once | not run |
| `bulk_debug` 3, probe form and count refused | form 2, count 5000 (form 0), count 300 (form 1): 8 of 8 each, nothing reaches the firmware; count 255 with form 1 is taken, 8 of 8 | not run | form 2, count 5000 (form 0), count 300 (form 1): 4 of 4 each, nothing reaches the firmware | not run |
| `bulk_debug` 3, probe decode (head and tail line) | 12305 bytes in form 1: head 15 of 15 words, 61 of 61 bytes; tail on block page 3, 5 of 5 words, 20 of 20 bytes | not run | first and last page of 12305 and 4097 bytes read at the address the entry names; tail 5 of 5 words, 20 of 20 bytes | not run |
| `bulk_debug` 3, no free 2 MiB block | not run | not run | 64 MiB and 256 MiB blocks refused 3 of 3 in about 0.5 s, no hang | not run |
| `hw.vchiq.bulk_floor_watch=10` (`bulk_floor=0x10000000`, `bulk_debug=2`) | 10 watches, 1000 of 1000 reads equal RAM at the done message (each watch was on a 1-byte receive, which lies in the fragment) | not run | 10 watches, 1000 of 1000 reads equal RAM at the done message; a bulk during a watch and setting it to 0 during one 3 of 3 | not run |
| First `bulk-test.sh run` after a boot, memory step | not run | not run | 4 of 4 steps, twice (wired +6 and +4); before the `memsnap.sh` change 3 of 4 (+76 to +118) | not run |

The first `vmstat -m` after a boot wires about 110 pages by itself, which failed the memory step in the first run after a boot; `tools/memsnap.sh` now reads the wired count last. Pi 2 B without 0004, the stock kernel and a kernel with 0001 to 0003 alike: probe 3 of 3, `run` 6 of 40, `-p aligned run` 27 of 27, the same result in each of the 40 cases on both kernels. Every receive that starts or ends inside a 64-byte line returns wrong data there, because the fragment line is 32 bytes; with the 64-byte line of 0004 it passes. On those two kernels each `-p aligned run` also leaves about 4580 more wired pages (limit 64), in the second run as in the first; the cause is **[U]** (check: `vmstat -m` and `vmstat -z` before and after one aligned run on the stock kernel).

## `bcm2835_i2s`

| Check | Pi 4 B | Pi 3 B | Zero 2 W | Pi 2 B | How to check |
| --- | --- | --- | --- | --- | --- |
| Builds with `-Werror` | yes | yes | yes | yes (armv7) | `make all` |
| Attaches | with the tunable | with `hw.bcm2835_i2s.attach_disabled=1` (the stock device tree disables the node) | with the tunable, and without it after `dtparam=i2s=on` | with the tunable | `kldload`, `dmesg` |
| PCM clock entry `0x098` | 5 of 5 | 5 of 5 | 5 of 5 (entry `0x070` 3 of 3 without echo) | 5 of 5 | `sysctl dev.bcm2835_i2s.0.clock_probe` |
| After the clock manager split: `clock_probe` and self-test | `0x098` 5 of 5, self-test 36 of 36 | `0x098` 5 of 5, self-test 18 of 18 (48, 96 and 192 kHz) | `0x098` 5 of 5 (`0x070` no echo 3 of 3), self-test 18 of 18, reload 5 of 5 | `0x098` 5 of 5, self-test 20 of 20 | `tools/i2s-test.sh -n 10 selftest` |
| DIVF scale 4096 | yes, PLLD 750 MHz (with 500 MHz the rate was 1.5 times the asked one, 0 of 36) | yes (48 kHz gives 47996 Hz) | yes (47996 Hz), PLLD 500 MHz | not run | `tools/i2s-test.sh selftest` |
| Self-test without wiring (DMA, 48, 96, 192 kHz) | 36 of 36 (12 of 12 at each rate) | 260 of 260 over 3 loads, no TX FIFO error | 18 of 18 both ways | 20 of 20 | `tools/i2s-test.sh -n 10 selftest` |
| `pcm` from a sound card node | not run | not run | not run (the node alone creates no pcm) | not possible: armv7 has no `audio_soc` | an overlay, [i2s.md](i2s.md) |
| Loop-back with a jumper | not run | not run | not run | not run | `tools/i2s-test.sh -n 5 loopback` |
| Playback through a DAC, recording, PDM | not run | not run, recording and PDM not written | not run | not run | [i2s.md](i2s.md) |

Before the chain of control blocks the Pi 3 B self-test passed 48 kHz 10 of 10, 96 kHz 28 of 30 and 192 kHz 4 of 30, every error right after block 2.

## `bcm2835_pwmaudio`

| Check | Pi 3 B | Pi 2 B | Zero 2 W | How to check |
| --- | --- | --- | --- | --- |
| Builds with `-Werror` | yes | yes (armv7) | yes | `make all` |
| Attaches | after a fresh start (`CTL 0`) | after a boot with `nextboot -e hint.pcm.0.disabled=1`; beside the built-in `bcm2835_audio` it reads `CTL 0x0000a1a1` and refuses, 2 of 2 | loads, prints one line that the board is not in its list, does not attach; load and unload 5 of 5, firmware clock `0x96`/`0x5000` unchanged | `kldload`, `dmesg` |
| Refuses once the firmware has the block | 6 of 6 after the first tone to the jack through `bcm2835_audio`; unload, idle and an HDMI tone do not undo it; `kldload bcm2835_audio` alone leaves `CTL 0` | as above | not applicable | `dmesg` after `kldload` |
| Tone, counters grow | pass (callbacks +291, underruns 0) | 5 of 5, callbacks +291, underruns 0; the gap counter read 7723 after five tones | not applicable | `tools/play-test.sh -u 0 -d /dev/dsp0 -s 3` |
| Load, play, unload | 5 of 5; unload while playing 5 of 5; reload and play 5 of 5 | 5 of 5 | not applicable | `tools/cycle-test.sh -m bcm2835_pwmaudio` |
| 100 reloads, memory returned | 128 of 128, wired +46 (limit 64), no malloc type or zone grows (`-u 1 -w 25`); with 5 warm-up cycles it fails (+128, +184) | not run | not run | `tools/cycle-test.sh -m bcm2835_pwmaudio -u 1 -w 25 -n 100 leak` |
| Volume through the mixer | reads back 0, 0.25, 0.5, 1, 0.75; play-test passes at each (5 of 5); 5 changes during a tone without underruns; sides set separately; reload while playing 10 of 10 | reads back 0.25, 0.5, 1 and plays 3 of 3 | not applicable | `mixer -f /dev/mixerN vol=0.5` |
| `CM_PWMCTL`, `CM_PWMDIV` before attach, attached, after detach | `0x200`/0, `0x96`/`0x5000`, `0x200`/0 in 3 of 3 cycles; afterwards `bcm2835_audio` plays 8 of 8 jack tones per cycle (24 of 24), no `EAGAIN` | `0x200`/0, `0x96`/`0x5000`, `0x200`/0 in 5 of 5 cycles (clock stopped before attach) | `0x96`/`0x5000` unchanged by load and unload | `sysctl dev.pcm.0.cm_ctl` or `dmesg` lines "at attach" and "at detach" |
| Signal level changes with the mixer | host tests only | not run | not applicable | listen, [pwm-audio.md](pwm-audio.md) |
| Heard | not run | not run | not applicable | [pwm-audio.md](pwm-audio.md) |

The PWM FIFO holds 16 words. In some boots (2 of 9 restarts on the Pi 3 B) `GAPO1` and `GAPO2` are set in every pump pass of every stream, with the rate within 0.1%, 0 underruns and a FIFO that never reads empty or full; in other boots a stream has no gaps or 1 to 7. With the PWM clock from PLLC the state goes away (40 of 40 clock settings in three such boots), with PLLD at any divider it stays; the module uses PLLD because the PLLC rate follows `core_freq`. A delay of 3 to 16 µs between the two channel enables stops playback (0 of 5 at each delay). The gap counter reads 7723 after five tones on the Pi 2 B as well. Audibility is **[U]** (check: [pwm-audio.md](pwm-audio.md)). Detach puts the clock manager and PWM registers back, and after `bcm2835_pwmaudio` is unloaded `bcm2835_audio` plays to the jack on the Pi 3 B (24 of 24 tones over 3 restarts). On the Pi 3 B the left sample drives GPIO 40 and the right GPIO 41 (constant signal, 3 of 3 streams).

## Open

- `bcm2835_pwmaudio`: listening on the Pi 3 B and Pi 2 B (volume, ramps, left and right); the gap state.
- `bcm2835_i2s`: loop-back, a DAC on the header, recording, PDM.
- Pi 4: wired pages after `leak`; the floor watch on a receive that lies in the block; `bulk_alias=3`; a reset of the board in the full profile with the test-only `hw.vchiq.bulk_floor` set; what in the firmware returned old blocks when the window bits were in an entry.
- HDMI: listening, on the Pi 4, Zero 2 W and Pi 2 B.
- Pi 2 B without 0004: the wired pages each aligned bulk run leaves.
- Boot from power-off and `loader.conf` on every board.
- Pi 5: reading only, no board run **[R]**; a USB audio card through `snd_uaudio` is the expected route **[U]** (check: a USB card, playback N of N).
