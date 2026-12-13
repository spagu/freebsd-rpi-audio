# Jack audio through PWM and DMA (Pi 3 B and Pi 2 B)

Marks: **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. Boards: Raspberry Pi 3 Model B Rev 1.2 (BCM2837), FreeBSD 15.1 arm64 GENERIC, `vchiq.ko` loaded and `bcm2835_audio.ko` not loaded; Raspberry Pi 2 Model B v1.1 (BCM2836), FreeBSD 15.2 armv7 GENERIC. Sources: BCM2835 ARM Peripherals (the vendor's datasheet, chapters 4, 6 and 9), the vendor's reduced schematics of the Pi 3 B, the vendor's README of the firmware overlays, the device tree the board's firmware hands over, and the FreeBSD 15.1 tree (`sys/`).

Goal (issue #2): the 3.5 mm jack plays without the VideoCore firmware, from a loadable module on stock GENERIC. Result: module `bcm2835_pwmaudio` ([man page](../man/bcm2835_pwmaudio.4)); playback runs on both boards at the expected rate with a volume control; that it is heard is **[U]**.

## Which GPIOs reach the jack

- The device tree of the running board has a node `/soc/gpio@7e200000/audio_pins` with `brcm,pins` 40 and 41, `brcm,function` 4 and `brcm,pull` 0 **[M]** (`ofwdump -ap`). The VCHIQ node `mailbox@7e00b840`, through which the firmware's audio service runs, names it as its `pinctrl-0` **[M]**.
- `brcm,function` 4 is ALT0: the overlay README lists the PWM pins as `12,4(Alt0) 18,2(Alt5) 40,4(Alt0)` **[R]**, and 4 (`100`) is the ALT0 code of the function select registers **[R]** (datasheet 6.2, GPFSEL).
- Datasheet 6.2, alternate function table: GPIO 40 ALT0 is PWM0, GPIO 41 ALT0 is PWM1 **[R]**; 9.5 repeats it **[R]**.
- The same device tree has the nodes `pwm0_gpio40` and `pwm1_gpio41` with function 4 **[M]**.
- The overlay README says "The onboard analogue audio output uses both PWM channels" (`pwm-2chan`) **[R]**, and `audremap` moves "PWM sound output" from the jack to 12/13, 18/19, 40/41 or 40/45 **[R]**.
- On the board both pins read `alt0` before and after every run (`sysctl dev.gpio.0.pin.40.function`) **[M]**. Pins 42 and 43 also read `alt0` (GPCLK1, GPCLK2 by the datasheet **[R]**); the module never touches any pin.
- The reduced schematics show nets `AUDIO_L` and `AUDIO_R` but not the SoC pins that drive them **[R]**.
- Pi 2 Model B **[R]**: the jack is on GPIO 40 and 45 in ALT0, from the board's firmware device tree; GPIO 45 ALT0 is PWM1 by datasheet 6.2.
- Which channel is the left one is **[U]**: the module sends the left sample to PWM channel 1 (PWM0, GPIO 40). Check: play a left-only test signal and listen.
- That GPIO 40 and 41 are electrically wired to the jack filter is **[U]** beyond the documents above; the firmware's pin node and the README are the evidence. Check: a tone heard on the jack with this module (it drives no other pin).

## The PWM block

From the datasheet, chapter 9 **[R]**:

- Registers at bus address `0x7e20c000`: `CTL` 0x00, `STA` 0x04, `DMAC` 0x08, `RNG1` 0x10, `DAT1` 0x14, `FIF1` 0x18, `RNG2` 0x20, `DAT2` 0x24. The device tree node `pwm@7e20c000` has `reg` 0x7e20c000 size 0x28 **[M]**.
- Two channels; with `USEFi` set both take words from one 16-word FIFO in turn (channel 1 gets A, C, E…; channel 2 gets B, D, F…). Channels that share the FIFO must have the same range and `RPTLi` 0, and the FIFO should be cleared (`CLRF`) after a change.
- PWM mode with `MSENi` 0: a word N is sent as N high cycles spread evenly over `RNGi` cycles. Serialiser mode (`MODEi` 1) is not used.
- `STA`: `FULL1`, `EMPT1`, `WERR1`, `RERR1`, `GAPO1`..`GAPO4`, `BERR`, `STA1`..`STA4`; the error flags are cleared by writing 1.
- `DMAC`: `ENAB` bit 31, `PANIC` and `DREQ` thresholds, both 7 at reset.
- The bit descriptions of `CTL` bits 8 to 15 say "Channel 1" where the field names say channel 2 (`PWEN2`, `USEF2`, …); the module follows the field names, and the run below shows both channels enabled by `0x2121` **[M]**.
- The PWM clock is "nominally 100MHz" and set in the clock manager (CPRMAN); its registers are not described in the datasheet.

## DMA

- DREQ 5 is the PWM (datasheet 4.2.1.3) **[R]**; 9.5 says "PWM DMA is mapped to DMA channel 5", which reads as the DREQ number.
- Control blocks: 8 words, 32-byte aligned (`TI`, `SOURCE_AD`, `DEST_AD`, `TXFR_LEN`, `STRIDE`, `NEXTCONBK`, 2 reserved); `TI` bits `INTEN` 0, `WAIT_RESP` 3, `DEST_INC` 4, `DEST_DREQ` 6, `SRC_INC` 8, `PERMAP` 20:16 **[R]** (4.2.1.2). A channel follows `NEXTCONBK`, so a chain whose last block names the first runs until stopped.
- FreeBSD `bcm2835_dma.c` (`bcm_dma0`, in GENERIC) **[R]**: `bcm_dma_allocate()`, `bcm_dma_setup_intr()`, `bcm_dma_setup_src()`/`_dst()`, `bcm_dma_start()`, `bcm_dma_free()`. Each channel has one internal control block and `bcm_dma_start()` runs one transfer; there is no API for a chain, so the module owns a chain of control blocks (`driver/common/bcm_dmaring.c`, shared with `bcm2835_i2s`) and starts only the first one through the channel registers. Its interrupt handler acknowledges with `CS = INT | END`, which also clears `ACTIVE` (the datasheet's pause bit). It hands out only channels of the device tree's `brcm,dma-channel-mask` without 0, 2 and 3.
- On the Pi 3 B the mask is `0x7f35` **[M]**; the module got channel 5 **[M]**, registers at `0x3f007500` **[M]**.
- The VideoCore sees RAM at `0xc0000000 | pa` on BCM2837 and peripherals at `0x7e000000` (`bcm2835_vcbus.c`, `bcm283x_armc_to_vcbus()`) **[R]**.

## Clock

- `bcm2835_clkman` (in GENERIC as `simplebus/bcm2835_clkman`, **[M]** `kldstat -v`) offers one function, `bcm2835_clkman_set_frequency(dev, BCM_PWM_CLKSRC, hz)` **[R]**: it stops the PWM clock (`CM_PWMCTL` at CPRMAN + 0xa0), sets an integer divider `500000000 / hz` (no fractional part, MASH 0) and starts it from source 6 (PLLD), assumed 500 MHz. `hz` 0 only stops it.
- `bcm2835_pwm.c` (module `bcm283x_pwm`, driver name `pwm`, not in GENERIC) **[R]** calls it on every change and stops the clock at detach and whenever both its channels are off. It attaches only to a node with status `okay`, exposes sysctls `dev.pwm.0.*` (mode, freq, period, ratio) and no pwmbus methods. It never sets `USEF` or `DMAC`.
- Two drivers on the same block would fight over `CTL` and the clock; `bcm2835_pwmaudio` probes with `BUS_PROBE_LOW_PRIORITY`, so `bcm283x_pwm` wins when the node is enabled and that module is loaded.
- Asked for 100 MHz, `bcm2835_clkman` returned 100000000 **[M]**. The real PLLD rate is **[U]**; the playback rate below (within 0.2% of 48008 Hz) bounds it.

## Firmware

- The stock device tree has `pwm@7e20c000` with `status = "disabled"`, `clocks` and `assigned-clocks` to the CPRMAN with rate 10 MHz, and no `dmas` **[M]**. simplebus still makes it a child device (`simplebus_attach()` adds every node; drivers check the status) **[R]**.
- The FIFO holds 16 words **[M]**: with DREQ 15 the DMA puts 15 words in before the channels start.
- At the first load the PWM registers read their reset values: `CTL 0`, `STA 0x2` (FIFO empty), `DMAC 0x707`, `RNG1 32`, `RNG2 32` **[M]**. So with `vchiq.ko` loaded and no audio client, the firmware had not set up the PWM block since boot.
- The firmware takes the block **[M]**. After a fresh start `CTL` reads 0 and the module attaches. `kldload bcm2835_audio` alone leaves `CTL` at 0. The first tone to the jack through `bcm2835_audio` sets `CTL` to `0x0000a1a1` (`PWEN1`, `PWEN2`), and from then on the module prints `at attach: CTL 0x0000a1a1 STA 0x00000630 DMAC 0x8000070e RNG1 128 RNG2 128` and refuses with "PWM block in use, not attaching". Unloading `bcm2835_audio`, idling and a tone to HDMI do not undo it, 6 of 6 refusals; only a restart frees the block. The module refuses to attach, and to start, while `PWEN1` or `PWEN2` is set.
- Pi 2 Model B **[M]**: the armv7 kernel contains `bcm2835_audio`, so beside it the module finds `CTL 0x0000a1a1` and refuses, 2 of 2. After a boot with `nextboot -e hint.pcm.0.disabled=1` the PWM registers read their reset values and the module attaches (as `pcm1`).
- `config.txt` needs no change: the module does not need the node enabled, and the pins are in ALT0 from boot **[M]**.

## pcm drivers in the tree

`bcm2835_audio.c` is the in-tree example **[R]**: driver name `pcm`, `PCM_SOFTC_SIZE`, `pcm_init()`, `pcm_addchan(dev, PCMDIR_PLAY, class, sc)`, `pcm_register()`, `pcm_unregister()` in detach, and a channel class with `init`, `free`, `setformat`, `setspeed`, `setblocksize`, `trigger`, `getptr`, `getcaps`. pcm calls `getptr` from `chn_intr()` → `chn_dmaupdate()` and refills the hardware buffer behind that pointer (`channel.c`) **[R]**. `chn_intr()` takes the channel lock, and `chn_trigger()` calls the driver's trigger with that lock held **[R]**, so a driver must not call `chn_intr()` from its trigger.

## Design of `bcm2835_pwmaudio`

- **Name and parts.** `driver/bcm2835_pwmaudio/`: `bcm2835_pwmaudio.c` (probe, attach, detach, sysctls), `pwmaudio_play.c` (pcm channel, start/stop, pump), `pwmaudio_calc.c` (range, conversion, control blocks; no kernel calls, host-tested), `pwmaudio_var.h`. Built against `SYSDIR`; uses `bcm2835_clkman`, `bcm_dma` and `bcm2835_vcbus` from GENERIC.
- **Attach.** Driver `pcm` on simplebus, compatible `brcm,bcm2835-pwm`, node status not checked, board compatible `raspberrypi,3-model-b` or `raspberrypi,2-model-b`; the module depends on `bcm2835_clkman` (on armv7 GENERIC it is `bcm283x_clkman.ko`). Prints `CTL`, `STA`, `DMAC`, `RNG1`, `RNG2`; refuses when a PWM channel is enabled. Sets the PWM clock to 100 MHz once, allocates a DMA channel from `bcm_dma` and maps that channel's 0x100-byte register window itself, allocates one coherent block below the VideoCore limit (`bcm283x_dmabus_peripheral_lowaddr()`) for 4 control blocks and 4 periods.
- **Format and rate.** Only S16LE stereo; the pcm feeders convert the rest. Rates 8000 to 48000 Hz. Range = round(clock / rate): 2083 at 48000 Hz (real rate 48008 Hz, `dev.pcm.N.rate`), 2268 at 44100 Hz (44092 Hz). The asked rate is returned to pcm; the 0.02% difference is like a crystal tolerance. A sample s becomes the word ((s + 32768) × range) >> 16, so -32768 → 0, 0 → range/2, 32767 → range − 1; about 11 bits at 48 kHz.
- **DMA ring.** `bcm_dmaring`: 4 periods of 512 frames (1024 words, 4096 bytes), one control block each: `TI` = `WAIT_RESP | DEST_DREQ | SRC_INC | PERMAP 5` (0x00050148), source the period, destination `FIF1` (0x7e20c018), `NEXTCONBK` the next block, the last naming the first. No DMA interrupt: `INTEN` is 0, so `bcm_dma`'s handler (whose acknowledge would pause the channel) never runs for it.
- **Pump.** A callout every quarter period (2 ticks at hz 1000 and 48 kHz) reads `CONBLK_AD`; every period the DMA has finished since the last pass is refilled from the next pcm block, then `chn_intr()` runs. The pointer given to pcm is the end of what was copied, as a DMA engine reading the pcm buffer would report it. Start fills all 4 periods, clears the FIFO, enables `DMAC`, starts the DMA on block 0, then sets `CTL = PWEN1 | USEF1 | PWEN2 | USEF2`; the module sets the enable bits itself. Stop clears `CTL` and `DMAC.ENAB`, pauses, aborts and resets the channel. The clock keeps running until detach. Attach records `CM_PWMCTL`, `CM_PWMDIV` and the PWM registers through the shared clock manager window (`driver/common/bcm_cm.[ch]`) and detach puts them back; on the Pi 2 B with a stopped clock they read `0x200` and `0` before attach, `0x96` and `0x5000` while attached and `0x200` and `0` after detach, 5 of 5 cycles **[M]**. On the Pi 3 B the clock reads `0x200` and `0` before attach and after detach, and `bcm2835_audio` plays to the jack after the module is unloaded, 3 of 3 cycles (8 of 8 tones each, no `EAGAIN`) **[M]**. The sysctls `cm_ctl` and `cm_div` show the two clock registers.
- **Ramps.** A stream starts with a ramp of 5.3 ms up to mid level and ends with one down, so the outputs do not step from idle low. Sysctls `gaps_first` and `gaps_stop` count FIFO gap flags in the first pass of a stream and at a stop.
- **Volume.** The mixer has `vol` for each side; the samples are scaled in software as the periods are filled (0 mutes, 100 unchanged), before the PWM range, so lower levels use fewer of its steps. Each load starts at 75, where earlier builds played at full scale.
- **Locking.** One mutex per device, taken after the pcm channel lock. The pump takes only the mutex and drops it before `chn_intr()`. Stop clears `running` and calls `callout_stop()` under the mutex; detach drains the callout after `pcm_unregister()`.
- **Counters** (`dev.pcm.N.*`): `callbacks`, `submitted`, `retrieved`, `underruns` (names shared with `bcm2835_audio`, so `tools/play-test.sh` works), `gaps`, `bad_cb`, `dma_errors`; registers `pwm_ctl`, `pwm_sta`, `dma_cs`, `dma_conblk`, `dma_debug`.
- **Not done:** mono or 8-bit hardware formats, recording, other boards (Pi 4: BCM2711 with other DMA and clock limits; Zero 2 W: no jack, the module loads and does not attach), noise shaping or dither, selecting the pins, the fractional clock divider.

## What the board shows

Module built on the board with `-Werror` (no warnings) **[M]**. Runs **[M]**:

- Load: `pcm0: <BCM2835 PWM audio> mem 0x7e20c000-0x7e20c027 disabled on simplebus0`, `PWM clock 100000000 Hz, range 2083, 48008 Hz, DMA channel 5`; `/dev/sndstat` lists `pcm0: <BCM2835 PWM audio> (play) default`.
- 8 s tone (`melody -d /dev/dsp0 tone 440 8`): exit 0; `retrieved` grew by 469 in 5.01 s measured from outside, which is 47930 Hz against 48008 expected (the reading has one period, 10.7 ms, of granularity and process start-up in the 5.01 s); 759 periods in total = 8.09 s. `underruns` 0, `bad_cb` 0, `dma_errors` 0. During playback `CTL` = `0x2121`, DMA `CS` = `0x23` (`ACTIVE`, `END`, paused by DREQ), `CONBLK_AD` stepping through the 4 blocks of the ring, `STA` = `0x610` (`STA1`, `STA2`, `GAPO1`).
- `tools/play-test.sh -u 0 -d /dev/dsp0 -s 3`: PASS, callbacks +291 (3.1 s).
- Unload: `pcm0: detached`; pins 40 and 41 still `alt0`; network up.
- Load, `play-test.sh -s 2`, a second 1 s tone, unload; 5 times: 5 of 5 passed, each cycle 300 periods retrieved, `underruns` 0, `bad_cb` 0, `dma_errors` 0; `gaps` 1, 1, 6, 4, 5 per cycle (out of roughly 1600 pump passes). 
- The first build mapped the DMA registers at the VideoCore address taken from `bcm_dma0`'s resource list (simplebus keeps the node's `reg` there and translates only on allocation): the channel never started, `CONBLK_AD` 0, and `melody` got `EAGAIN`. Fixed with `VCBUS_TO_ARMC()`.
- The asked rate is returned since the first run that played; before, `melody` refused the device because it answered 48008 to 48000.

Later runs on the Pi 3 B **[M]**:

- Unload while playing 5 of 5; reload and play 5 of 5.
- Leak: `tools/cycle-test.sh -m bcm2835_pwmaudio -u 1 -w 25 -n 100 leak` passes, 128 of 128 checks, wired +46 pages against the limit of 64, no malloc type or zone grows. 200 load-and-play cycles gave wired +182 in the first 50 and 39 to 74 per 50 after that, falling. With only 5 warm-up cycles the test fails (+128, +184), so the warm-up is part of the method.
- Volume: the mixer reads back 0, 0.25, 0.5, 1 and 0.75; `play-test.sh` passes at each level (5 of 5); 5 level changes during a tone leave `underruns` at 0; the two sides are set separately; reload with playing 10 of 10. That the signal level changes is checked by host tests only **[U]** (check: listen, commands below).

Pi 2 Model B (armv7) **[M]**: the module builds with `-Werror`; after a boot with `nextboot -e hint.pcm.0.disabled=1` tones 5 of 5, load, play and unload 5 of 5, no underruns, gaps or DMA errors. Not listened to **[U]**.

Zero 2 W **[M]**: the module loads, prints one line that the board is not one whose jack pins are known (`board <compatible> is not one whose jack pins are known, not attaching to node pwm@7e20c000`), and does not attach; load and unload 5 of 5. The firmware keeps the PWM clock running there (`CM_PWMCTL` `0x96`, `CM_PWMDIV` `0x5000`), unchanged by load and unload.

One point is open. In some boots `GAPO1` and `GAPO2` are set in every pump pass of every stream (a few hundred a second), while the FIFO never reads empty or full and the rate stays within 0.1% **[M]**; in other boots a stream has no gaps or 1 to 7 **[M]**. The state came in 2 of 9 restarts and changes only with a restart **[M]**. What decides it is the source of the PWM clock: with the clock taken from PLLC the gaps of that state go away (40 of 40 clock settings in three boots with the state), with PLLD at any divider they stay **[M]**. PLLC runs at 1000 MHz with `core_freq=250` and at 1200 MHz with the default 400 **[M]**, and the module has no documented way to read its rate, so it keeps PLLD and the state remains. That the cause is a PWM clock asynchronous to the clock of the FIFO side is **[U]** (check: a build that measures the PLLC rate at attach and sets the divider from it, rate and `gaps` at both `core_freq` values). The few gaps per stream of the other boots stay with PLLC as well, cause **[U]**. The datasheet says channels sharing the FIFO take words in lock step **[R]**: enabling one channel 3 to 16 µs before the other stops both and the stream does not start (0 of 5 at each delay) **[M]**. `RPTL1`/`RPTL2`, the order of `USEF` and `CLRF`, DMAC thresholds, DMA priority, the `TI` flags, M/S mode and the sample values do not change the count **[M]**. The gap counter read 7723 after five tones on the Pi 2 B, so the fault is on that board too **[M]**. Whether the gaps can be heard is **[U]** (check: listen in a boot where `gaps` grows in every pass, commands below). It is in BUGS of the manual page.

Not measured: anything on the jack itself. Heard **[U]**: the owner listens (below).

## Listening (owner)

On the Pi 3 B after a restart and before `bcm2835_audio` plays to the jack (the module refuses once the firmware has the block), as root:

```sh
kldload bcm2835_pwmaudio
cat /dev/sndstat                      # find the pcm unit N of "BCM2835 PWM audio"
sh tools/play-test.sh -u N -d /dev/dspN -l
```

`-l` plays a 440 Hz tone for 3 s and then the tune. Check the start and the end of each for clicks. For the volume, with the tools built (`tools/melody`):

```sh
for v in 1 0.5 0.1 0:1 1:0; do
    mixer -f /dev/mixerN vol=$v
    tools/melody -d /dev/dspN tone 440 2
done
```

`0:1` and `1:0` set one side only: the tone must come from one side, then from the other. The left sample drives GPIO 40 and the right GPIO 41 on the Pi 3 B **[M]**; which jack contact each pin reaches is for the listener to report. No `config.txt` change is needed. The Pi 2 B needs the `nextboot` start described above.
