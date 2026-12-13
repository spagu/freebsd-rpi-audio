# PCM/I2S with DMA (`bcm2835_i2s`)

Issue #1. Marks: **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. Boards: Raspberry Pi 3 Model B (BCM2837) and Pi Zero 2 W, FreeBSD 15.1 arm64 GENERIC, and Pi 2 Model B v1.1 (BCM2836), FreeBSD 15.2 armv7; the device tree is the one the firmware hands over through U-Boot. Sources: the FreeBSD 15.1 kernel tree (`sys/`) and the vendor documents *BCM2835 ARM Peripherals* (2012) and *BCM2711 ARM Peripherals*. No Linux code or device tree source was used.

## The PCM block

- One PCM block, registers at bus address `0x7e203000` **[R]** (BCM2835 ch. 8.8, BCM2711 ch. 7.9: same base). Registers: `CS_A` 0x00, `FIFO_A` 0x04, `MODE_A` 0x08, `RXC_A` 0x0c, `TXC_A` 0x10, `DREQ_A` 0x14, `INTEN_A` 0x18, `INTSTC_A` 0x1c, `GRAY` 0x20 **[R]**. The field values the driver writes are in `driver/bcm2835_i2s/bcm2835_i2s_calc.h`.
- Frame: length `FLEN + 1` clocks, sync `FSLEN` clocks, two channels of 8 to 32 bits at any position (`CHxPOS`, width `CHxWEX * 16 + CHxWID + 8`), clock and frame sync master or slave each, both invertible; packed mode puts two 16-bit channels in one FIFO word, first channel in the low half **[R]** (ch. 8.3, 8.8). Data change on the rising clock edge and are sampled on the falling one unless `CLKI` is set **[R]** (ch. 8.2).
- Control registers must not change while TX or RX runs; only `EN`, `TXON`, `RXON` may **[R]** (ch. 8.3). FIFO clears take two PCM clocks, which the `SYNC` bit shows **[R]** (ch. 8.4).
- The datasheet names no internal loop-back mode **[R]** (ch. 8): DOUT reaches DIN only through a wire.
- A GRAY data/strobe input mode exists **[R]** (ch. 8.7); not used here. PDM input: next section.
- DMA: DREQ 2 is PCM TX, DREQ 3 PCM RX **[R]** (ch. 4.2.1.3); `DMAEN` and the `DREQ_A` levels (reset TX 0x30, RX 0x20, panic 0x10/0x30) **[R]** (ch. 8.4.3, 8.8).
- Interrupt: GPU IRQ 55 `pcm_int` **[R]** (ch. 7, table of GPU interrupts). The device tree node has no `interrupts` property **[M]**, so the driver uses no PCM interrupt.
- Pins: GPIO18 `PCM_CLK`, GPIO19 `PCM_FS`, GPIO20 `PCM_DIN`, GPIO21 `PCM_DOUT`, all alternate function 0; the same signals on GPIO28 to 31 as alternate function 2 **[R]** (Table 6-31). Header pins 12, 35, 38, 40 **[R]** (issue #1); **[U]** check against the board's header drawing before wiring.

## PDM microphones

- The input side "is also capable of supporting up to 2 PDM microphones", as an alternative to the classic PCM input and together with a PCM output **[R]** (ch. 8, 8.6).
- Bits in `MODE_A`: `PDME` (bit 26) turns the CIC filter on for the input pin; `RXON` must also be set to receive. `PDMN` (bit 27) selects the decimation factor N: 0 = 16, 1 = 32 **[R]** (ch. 8.8).
- Clocking: the microphones take `PCM_CLK`, which they share with the PCM output, so the clock must be set for the microphones and the output may need padding bits **[R]** (ch. 8.6). With PDM on, channel 1 is sampled on the falling edge of `PCM_CLK` and channel 2 on the rising edge **[R]** (ch. 8.3): two microphones on one data line, one per edge.
- Filter: a 4th-order CIC decimation filter in the block **[R]** (ch. 8.6). Table 8-1: N = 16 gives 16-bit unsigned words, N = 32 gives 20-bit unsigned words, both at `PCM_CLK` 3.072 MHz, with a remaining oversampling of 4 and 2 respectively for 48 kHz **[R]**. So the FIFO receives 192 kHz (N = 16) or 96 kHz (N = 32) words per channel, unsigned **[R]** (3.072 MHz / N, consistent with the OSR column).
- Left to software: a further decimation and filter stage to the final rate, correction of the CIC droop, and a DC correction **[R]** (ch. 8.6). How `FLEN`, `CHxPOS` and `CHxWID` must be set in PDM mode is not stated **[U]**: read back the RX FIFO with a microphone attached and both channel widths at 16 and 20.
- Pins: the same as I2S input, GPIO18 `PCM_CLK` (header pin 12) and GPIO20 `PCM_DIN` (pin 38) **[R]** (Table 6-31; header pins from issue #1).
- No board in this project has a microphone; nothing of PDM was run **[U]**. The check needs a digital PDM MEMS microphone (clock input, data output, left/right select pin, 3.3 V supply; the part class, no particular product) with clock on pin 12, data on pin 38, 3.3 V on pin 1 and ground on pin 6 **[U]** (header pin numbers to be checked against the board drawing); a second microphone shares clock and data with the opposite left/right select. A run must show words in the RX FIFO that change with sound and stay near mid-scale (unsigned) in silence.

## The clock

- The datasheet documents the clock manager entries `CM_GP0`, `GP1`, `GP2` at `0x7e101070`, `78`, `80` (CTL, then DIV at +4; password `0x5a` in the top byte; sources 1 oscillator, 6 PLLD; MASH 0 to 3 with lower divisor limits 1, 2, 3, 5 and a 25 MHz ceiling) **[R]** (ch. 6.3). It does not name the entry that drives `PCM_MCLK` **[R]** (BCM2835 and BCM2711).
- `bcm2835_clkman` (in GENERIC) maps the whole clock manager window and drives only the PWM entry (`0xa0`) with source 6 taken as 500 MHz and an integer divider; any other unit is refused **[R]** (`bcm2835_clkman.c`, `bcm2835_clkman_set_frequency()`). FreeBSD has no other user of the window and no generic clock (`clk(9)`) driver for the `cprman` node **[R]**. Missing for PCM: an entry for the PCM unit and a fractional divider. The driver therefore maps the window itself without a resource (the other driver owns it) and touches only the PCM pair.
- The firmware's device tree gives `clocks = <&cprman 0x1f>` for the PCM node and the oscillator as a fixed clock of 19 200 000 Hz **[M]** (`ofwdump -p`). The meaning of the index is not in any document allowed here, so the entry was found by measurement.
- Clock manager window read through the driver (`cm_dump`): pairs at `0x000`-`0x1f8`, holes read `0x0000636d` **[M]**. `0x070` (GP0) and `0x098` read CTL `0x200`, DIV 0, idle; `0x078`, `0x080`, `0x088`, `0x090` run **[M]**.
- **PCM entry `0x098`** **[M]**: the test sysctl `clock_probe` runs an idle entry from the oscillator (DIVI 8) and toggles `SYNC`. `0x098`: no echo before, echo after, 5 of 5; control `0x070` (GP0, documented): no echo after, 5 of 5; both entries read their old CTL/DIV afterwards. `0x078` was in use and not touched.
- **DIVF counts 1/4096** **[M]**, not 1/1024 as Table 6-32 says (the field is 12 bits wide). PLLD, MASH 1, 48 000 Hz frames (bit clock 3.072 MHz): with the scale 1024 the polled TX rate is 48 165 Hz, 3 of 3 runs (a 1/4096 reading predicts 48 169 Hz); with 4096 it is 47 996 Hz, 3 of 3. Integer control: oscillator, DIVI 6, 49 996 Hz against 50 000 Hz. So PLLD runs at 500 MHz within 0.01 % **[M]** on this board.
- Zero 2 W **[M]**: `clock_probe` finds the PCM entry at `0x098` 5 of 5 (control entry `0x070` 3 of 3 without echo); DIVF scale 4096 (48 kHz frames give a TX rate of 47 996 Hz); PLLD 500 MHz. Pi 2 B **[M]**: `clock_probe` `0x098` 5 of 5. Pi 4: entry and scale not measured **[U]** (check: `clock_probe` on an idle `0x098` and `tools/i2s-test.sh selftest`).

## FreeBSD 15.1: `audio_dai` and `audio_soc`

- `audio_dai_if.m` methods: `init(format)`, `setup_intr`, `setup_mixer`, `set_sysclk`, `trigger`, `get_caps`, `get_ptr`, `set_chanformat`, `set_chanspeed`, `intr(play_buf, rec_buf)` **[R]** (`dev/sound/fdt/audio_dai_if.m`); format word = format (I2S, RJ, LJ, DSP A/B, AC97, PDM), polarity, clock roles **[R]** (`audio_dai.h`).
- `audio_soc` attaches to a `simple-audio-card` node (status okay), reads `simple-audio-card,format`, `,mclk-fs`, `,bitclock-master`, `,frame-master`, the inversions and `,aux-devs`, finds the CPU and codec devices through `sound-dai` and `OF_device_from_xref`, and the CPU side is master unless told otherwise **[R]** (`audio_soc.c`). It allocates its own 192 000-byte buffer per channel with `malloc` and asks the CPU side for data in `AUDIO_DAI_INTR` from whatever interrupt the CPU side sets up **[R]**.
- CPU side implementations: `aw_i2s` and `rk_i2s`, both PIO from their own FIFO interrupt **[R]**. Codecs: `a33_codec`, `sun50i_a64_acodec`, `rk3328_codec`, `dummy_codec` (`dummy-codec`, no controls), `simple_amplifier` **[R]** (`grep audio_dai_if.h`). `audio_soc` and `dummy_codec` are in GENERIC **[M]** (`kldstat -v`: `simplebus/audio_soc`).
- The stock device tree has no `simple-audio-card` node: `/soc/sound` is empty and disabled **[M]**. So `pcm` appears only with an overlay (owner step below).

## `bcm2835_dma`

- API: `bcm_dma_allocate`, `bcm_dma_free`, `bcm_dma_setup_intr`, `bcm_dma_setup_src/dst(ch, dreq, inc, width)`, `bcm_dma_start(ch, src, dst, len)`, `bcm_dma_length` **[R]** (`bcm2835_dma.h`). One control block per channel, no chaining (the ring of `bcm2835_i2s` and `bcm2835_pwmaudio` is a chain of control blocks the drivers own, see Design), no stop call (`bcm_dma_free` aborts and resets), ARM physical addresses converted by `ARMC_TO_VCBUS`, callback from the channel's interrupt thread **[R]** (`bcm2835_dma.c`). Channels 0, 2, 3 are left to the GPU; the node's `brcm,dma-channel-mask` is `0x7f35` on the Pi 3 B **[M]**.
- The only user in 15.1 is `bcm2835_sdhci`, which also takes its busdma limit from `bcm283x_dmabus_peripheral_lowaddr()` **[R]**. `bcm2835_i2s` is the second; it got channel 5, interrupt `intc0,29` **[M]**.

## Device tree of the Pi 3 B

- `/soc/i2s@7e203000`: compatible `brcm,bcm2835-i2s`, `reg` `0x7e203000` size `0x24`, `clocks <&cprman 0x1f>`, `dmas <&dma 2>, <&dma 3>` named `tx`, `rx`, `#sound-dai-cells 0`, `pinctrl-0` = `/soc/gpio@7e200000/i2s` (pins 18 to 21, function 4 = alternate 0), **status `disabled`** **[M]**.
- `simplebus` still creates a device for a disabled node **[R]** (`simplebus.c`, prints "disabled"), so a driver can see it; drivers in the tree refuse it in probe.
- GPIO18 to 21 read `input`, level 0, before the driver loads **[M]**.
- `__overrides__` has `i2s` → the node's `status` **[M]**: `dtparam=i2s=on` in `config.txt` should enable the node **[U]**: add it, reboot, `ofwdump -p /soc/i2s@7e203000` must show `okay`. `config.txt` has no such line and `overlays/` holds no audio overlay **[M]**.

## Design

- Module `bcm2835_i2s` in `driver/bcm2835_i2s/`, own code against `SYSDIR`, nothing copied. Files: `bcm2835_i2s.c` (newbus), `_hw.c` (PCM registers and the clock entry; the clock manager window itself is `driver/common/bcm_cm.[ch]`, shared with `bcm2835_pwmaudio`), `_dai.c` (`audio_dai` and DMA), `_test.c` (test sysctls), `_calc.c` (register values, host-tested by `tests/i2s-calc-test.sh`, 100 % lines).
- Attach: probe on `brcm,bcm2835-i2s` with status okay; the test-only tunable `hw.bcm2835_i2s.attach_disabled=1` also takes the disabled node. Registers from `reg`; clock manager address from the `cprman` node's `reg` (through `/soc` `ranges`), oscillator rate from the node its `clocks` names; pins by `pinctrl-0`, set back to inputs at detach; `OF_device_register_xref` so that `audio_soc` finds the device. Detach refuses (`EBUSY`) while `audio_soc` holds it.
- Locking: one `MTX_DEF` per unit for registers, ring state and counters. Order: pcm channel lock, then this lock, then the `bcm_dma` lock. The DMA callback drops the lock before it calls `audio_soc`'s handler, which takes the channel lock.
- DMA: a chain of four control blocks of 4096 bytes each in one busdma buffer below the peripheral limit (`driver/common/bcm_dmaring.c`, shared with `bcm2835_pwmaudio`); DREQ 2, 32-bit writes to `FIFO_A`. The last block names the first, so the channel runs without a restart between blocks. A callout reads the control block address the channel is on and `AUDIO_DAI_INTR` refills the blocks the DMA has finished from the pcm buffer (missing data → silence, `underruns`). The channel is taken at attach; the first start after `bcm_dma_allocate()` resets it. Sysctls `tx_error_block`, `dma_channel`, `bad_cb`, `dma_errors`.
- Clock: CPU as master uses entry `0x098`, PLLD (500 MHz, 750 MHz on BCM2711), MASH 1, DIVF scale 4096; bit clock = 64 × rate (two 32-clock slots), 8 to 192 kHz. As slave the entry is not touched. All four are sysctls and loader tunables (`hw.bcm2835_i2s.cm_offset`, `clock_source`, `mash`, `divf_scale`).
- Capture through PDM is its own step after I2S capture, not in the first version (YAGNI, and no microphone to test with): RX DMA on DREQ 3 into a second ring, `PDME`/`PDMN` from the format `pdm` that `audio_soc` passes (`AUDIO_DAI_FORMAT_PDM`), bit clock 3.072 MHz for 48 kHz, then the software decimation by 4 or 2 with droop and DC correction in the driver before the words reach the pcm buffer as signed 16-bit samples. The divider for 3.072 MHz is the one the playback path already computes and measured (48 kHz × 64).
- First version: playback, `AFMT_S16_LE` (packed) and `AFMT_S32_LE` stereo, formats I2S, left and right justified, DSP A and B, both inversions, all four clock roles. Not in it: capture, PDM, MCLK output (the block has no MCLK pin), Pi 4 constants. On armv7 the module carries `audio_dai_if.c` (the armv7 kernel has no `audio_soc`), so it attaches there and its test sysctls work, but no pcm device is formed.

## What runs on the boards

Built with `-Werror` on the Pi 3 B, the Zero 2 W and the Pi 2 B (armv7) **[M]**. Pi 3 B with the stock device tree:

- Loaded without the tunable: no device, 1 of 1 **[M]**. With `attach_disabled=1`: `bcm2835_i2s0`, FIFO `0x3f203004`, clock manager `0x3f101000`, oscillator 19 200 000 Hz, pins 18 to 21 `alt0` **[M]**.
- `tools/i2s-test.sh selftest` (no wiring) **[M]**: selftest 1 (SYNC needs the clock, FIFO accepts 32 words, polled TX and RX rates within 0.5 % of the clock, RX reads 0 in every word since DIN is pulled low, no FIFO error) and selftest 3 (DMA ring at the clock's rate within 10 %, no TX error). With the chain of control blocks: 260 of 260 runs at 48, 96 and 192 kHz over 3 loads, no TX FIFO error. With the per-block ring before it: 48 kHz 10 of 10, 96 kHz 28 of 30, 192 kHz 4 of 30, every error right after block 2.
- Zero 2 W **[M]**: attaches with the test tunable, and without it after `dtparam=i2s=on` (node status `okay`); self-test 18 of 18 at 48, 96 and 192 kHz with the tunable and 18 of 18 with the node enabled. The node alone creates no pcm. Pi 2 B **[M]**: attaches with the tunable, self-test 20 of 20. After the clock manager window moved to `bcm_cm`: Zero 2 W `clock_probe` entry `0x098` 5 of 5, self-test 18 of 18, reload 5 of 5; Pi 2 B `clock_probe` 5 of 5, self-test 20 of 20; Pi 3 B not run since the change **[U]** (check: `tools/i2s-test.sh -n 10 selftest`).
- Reload: 10 of 10 unload/load cycles with a clean DMA run and pins back to `input` after each unload **[M]**.
- Loop-back without the jumper: 0 of 1 (no word received, as expected) **[M]**.
- Through `audio_soc` with a codec: not run **[U]**; needs the overlay below.

## What the owner has to do

1. **Loop-back** (no `config.txt` change): bridge header pin 40 (GPIO21, `PCM_DOUT`) and pin 38 (GPIO20, `PCM_DIN`) with one jumper; they are neighbours in the outer row. Then, as root: `kenv hw.bcm2835_i2s.attach_disabled=1; kldload ./driver/bcm2835_i2s/bcm2835_i2s.ko; sh tools/i2s-test.sh -n 5 loopback`. Expected "5 of 5 runs passed".
2. **Enable the node** (`config.txt`, consent needed): add `dtparam=i2s=on` under `[all]`, reboot, check `ofwdump -p /soc/i2s@7e203000` shows `okay`; then the driver attaches without the tunable.
3. **A DAC** (overlay, consent needed): a `simple-audio-card` node and a codec node under `/soc`, compiled with `dtc -@`, for example with `dummy-codec` for a DAC without a control bus:

```dts
/dts-v1/;
/plugin/;
/ {
	fragment@0 {
		target-path = "/soc";
		__overlay__ {
			i2s_dac: i2s-dac {
				compatible = "dummy-codec";
				#sound-dai-cells = <0>;
			};
			i2s-sound {
				compatible = "simple-audio-card";
				simple-audio-card,format = "i2s";
				simple-audio-card,cpu { sound-dai = <&i2s>; };
				simple-audio-card,codec { sound-dai = <&i2s_dac>; };
			};
		};
	};
};
```

   Loaded by the firmware (`dtoverlay=` in `config.txt`, `.dtbo` in `overlays/`) or by the FreeBSD loader (`fdt_overlays` in `loader.conf`); which of the two reaches the kernel through U-Boot on this board is **[U]**: check that `ofwdump -a` lists `i2s-sound` after the reboot. Then `cat /dev/sndstat` should list `pcm` "i2s-sound".

## Open

- DAC playback heard through `audio_soc` **[U]**: owner steps 2 and 3.
- Capture (DREQ 3) and PDM microphones: not written; PDM needs a microphone on the header (section "PDM microphones") **[U]**.
- Pi 4 (BCM2711) **[M]**: attaches with the tunable, clock manager at `0xfe101000`, oscillator 54 MHz; `clock_probe` finds `0x098` 5 of 5. PLLD runs at 750 MHz there: with 500 MHz every rate came out 1.5 times the asked one (self-test 0 of 36, 12 of 12 from the oscillator). The module takes 750 MHz when the clock controller is `brcm,bcm2711-cprman` and prints the rate in its attach line; self-test 36 of 36 at 48, 96 and 192 kHz.
- Loop-back with the jumper (owner step 1) **[U]**.
- Whether the PCM outputs are driven while `EN` is clear **[U]**: measure pin 12 with a scope after unload.
