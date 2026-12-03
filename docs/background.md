# Background

Marks: **[M]** measured on a board, **[R]** read in a named source, **[U]** unverified, with the check that would settle it. Boards: Raspberry Pi 4 Model B and Pi Zero 2 W, FreeBSD 15.1-RELEASE-p7 arm64, GENERIC, started from the device tree. Sources: the FreeBSD 15.1 kernel tree (`sys/`).

## What the boards show

- `/dev/sndstat` reads "No devices installed" on both boards **[M]**.
- The device tree node of the VCHIQ mailbox has no driver on either board **[M]**: `mailbox@7e00b840`, first compatible string `brcm,bcm2711-vchiq` on the Pi 4 and `brcm,bcm2836-vchiq` on the Zero 2 W.
- On the Pi 4 the node `vcsm` (`raspberrypi,bcm2835-vcsm`) has no driver either **[M]**.
- `/boot/kernel` holds no VCHIQ and no Raspberry Pi audio module **[M]** (Pi 4).
- The firmware property channel works: `/dev/vcio` exists and the firmware driver is attached on both boards **[M]**.

## What the FreeBSD sources hold

- The VCHIQ transport is in `sys/contrib/vchiq/` and is listed for arm64 in `sys/conf/files.arm64` as `optional vchiq soc_brcm_bcm2837 fdt` **[R]**.
- It attaches to `simplebus` (`vchiq_kmod.c`, `DRIVER_MODULE(vchiq, simplebus, ...)`) and matches `brcm,bcm2835-vchiq` and `brcm,bcm2711-vchiq` **[R]**. The string `brcm,bcm2836-vchiq` of the Zero 2 W is not in that table; whether the node carries `brcm,bcm2835-vchiq` as a second string is **[U]** (check: `ofwdump -p` on the node).
- The audio driver is `sys/arm/broadcom/bcm2835/bcm2835_audio.c`, listed as `optional sound vchiq fdt`; it attaches to `vchiq` and depends on `sound` **[R]**.
- No arm64 kernel configuration under `sys/arm64/conf/` names `vchiq` **[R]**, and `sys/modules/` has no directory for it **[R]**. So the code is compiled only into a custom kernel.

## What is not known

- Whether the code builds for arm64 as a module on 15.1, and with which flags; the kernel build uses `-DUSE_VCHIQ_ARM -D__VCCOREVER__=0x04000000` **[R]**.
- Whether it works on the Pi 4, whose memory layout differs from the boards the code was written for **[U]** (check: load it, read the attach messages).
- Whether the audio service of the present firmware still answers the protocol the driver speaks **[U]** (check: a tone on HDMI and on the jack).
- Why the code is left out of GENERIC **[U]** (check: commit history of `files.arm64` and the mailing list).
