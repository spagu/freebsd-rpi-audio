<h1 align="center">freebsd-rpi-audio</h1>

<p align="center">On-board sound for Raspberry Pi under FreeBSD, through the VideoCore firmware. <b>Plan only; no code yet.</b></p>

<p align="center">
  <img alt="FreeBSD 15.1 arm64" src="https://img.shields.io/badge/FreeBSD-15.1%20arm64-AB2B28?style=flat-square&labelColor=1f2328&logo=freebsd&logoColor=white">
  <img alt="Raspberry Pi 4 Model B and Zero 2 W" src="https://img.shields.io/badge/Raspberry%20Pi-4%20B%20%C2%B7%20Zero%202%20W-C51A4A?style=flat-square&labelColor=1f2328&logo=raspberrypi&logoColor=white">
  <img alt="Status: plan only, no code" src="https://img.shields.io/badge/status-plan%20only%2C%20no%20code-9A6700?style=flat-square&labelColor=1f2328">
  <img alt="Licence BSD-2-Clause" src="https://img.shields.io/badge/licence-BSD--2--Clause-6E7781?style=flat-square&labelColor=1f2328">
</p>

A Raspberry Pi 4 Model B or Zero 2 W running FreeBSD 15.1 GENERIC has no sound device: `/dev/sndstat` is empty. The sources for one are in the FreeBSD tree (the VCHIQ transport to the VideoCore firmware and an audio driver on top of it), but GENERIC for arm64 does not include them and FreeBSD ships no module for them.

This repository is to make that code loadable on stock GENERIC, with no kernel rebuild, find out what it does on the two boards, and carry the fixes it needs as patches for FreeBSD.

## State

Nothing is built and nothing has run. The repository holds the measurement, what the FreeBSD sources say and the plan.

| Board | Sound outputs | FreeBSD 15.1 GENERIC |
| --- | --- | --- |
| Pi 4 Model B | 3.5 mm jack, HDMI | no sound device; the VCHIQ node has no driver |
| Pi Zero 2 W | HDMI | no sound device; the VCHIQ node has no driver |
| Pi 5 Model B | HDMI | out of scope: the firmware describes no VCHIQ device there and the board has no jack |

## Documents

- [docs/background.md](docs/background.md): what the boards show and what the FreeBSD sources hold.
- [docs/plan.md](docs/plan.md): steps, constraints, open questions.

## Licence

BSD-2-Clause for what is written here, see [LICENSE](LICENSE). The VCHIQ sources stay in the FreeBSD tree under their own licence and are not copied into this repository.
