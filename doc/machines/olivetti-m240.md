# Olivetti M240 — experimental profile

The historical collection now creates the existing `m240` XT platform with BIOS
2.12, an 8086 at 10 MHz, 640 KB, external OGC video, the internal Olivetti
keyboard, one 360 KB floppy drive and the internal MFM controller. Configure
opens this profile. A hard-disk image and boot media must be supplied separately.
The alternative `olivetti_m240` model and its 2.11 derivative are not selected.

The manufacturer and M-series family already exist; this change promotes their
M240 historical sheet from research to experimental in all five languages.
It does not add a new motherboard implementation or claim physical validation.

## Evidence and implementation boundary

Olivetti's *Personal Computer – Pocket Service Guide*, chapter 2, pp. 2-1–2-4,
documents BA200/BA208, OMEGA 4, the 10 MHz 8086, 640 KB, BIOS pairs and DIP
groups. The [service-guide presenting page](https://www.museotecnologicamente.it/olivetti-m-21-1984/)
and the [September 1987 M240 brochure](https://classic.technology/olivetti-personal-computer-m240/)
are public references. OEC/EGA and OVC/VGA are documented alternatives, rather
than tested parts of this profile.

The `m240` initializer existed at the 86Box fork `6a43d7973`. Its shared
Olivetti keyboard controller subsequently received BluMach corrections, including
IRQ1 acknowledgement; this sheet therefore uses `blumach_emulation: improved`.
This PR changes catalogue exposure and tests, not device behavior. A long
engineering narrative is deferred for this experimental promotion.

The profile reuses the MM58274 model, GO708 OGC device and internal
WD1002A-compatible controller. The controller runs without its option BIOS;
its availability check still requires the WD1002A ROM. The shared OGC character
ROM is named for GO380. These component choices do not establish an exact
electrical model of every M240 board, disk-on-card or display revision.

## Required firmware metadata

All paths are relative to the user's ROM directory. Files are not included.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `machines/m240/olivetti_m240_pchm_2.12_low.bin` | 16384 | `56225ba6cf22917c3958ab85aed58accd2e264ef2d184f5f6f55150a370e44a5` |
| `machines/m240/olivetti_m240_pchl_2.12_high.bin` | 16384 | `c757408a840a4edf120feb496fc7f1b1c680ef8f6a75557bc2ae3609e886f0be` |
| `video/ogc/ogc graphics board go380 258 pqbq.bin` | 4096 | `2e0388c9e5c53432679a4a87fbe7705f55585420a55d2004ad2c1ea78119fda8` |
| `hdd/st506/wd1002a_wx1-62-000094-032.bin` | 8192 | `f3b56e6631548fdbac3fad8f631d502a33cfaddbb36557e8d6751d51eddf7775` |

The PCHM/PCHL pair is interleaved into 32 KiB at F8000h. It matches the
86Box ROM repository at revision `f2b2daa0f445b767a22bdf4584e274f327f98ccd`;
the machine sheet carries the pinned provenance citation. Its physical donor
and board revision remain unidentified.
Matching bytes are provenance evidence, not redistribution permission.

## Runtime validation, 18 December 2026

Tests used a fresh build of `ff41bb689a472c70d5df53b7a3c218cdb197cce9`,
RelWithDebInfo, GCC 16.1, Qt 6.11.1 on Windows x64, with the 8086 interpreter,
isolated VM directories and the firmware hashes above. The subsequent catalogue
rebuild changes no emulator device sources.

| Check | Result and boundary |
| --- | --- |
| Cold POST | Fresh NVR; BIOS 2.12 resident CPU, ROM, DMA timer/control, interrupt and RTC checks pass; 640 KB reported. These are BIOS checks, not the complete manufacturer diagnostic suite. |
| DOS and floppy | MS-DOS 3.20 boots from a working copy of a preserved 360 KB PC1640 system disk, with OEM startup drivers removed. DOS writes and reads `M240F.TXT`; a second emulator process reads it again. The extracted file contains exactly `M240_FLOPPY_RW_20261218` followed by CRLF. |
| Hard disk | Guest FDISK partitions a blank 612/4/17 CHS image (21,307,392 bytes). Guest FORMAT /S formats C: and transfers the system. C: boots with A: empty and creates `M240TEST.TXT`. This is a compatible emulated MFM configuration, not identification of the original 20 MB drive/card. |
| Reset and persistence | `pc_send_cad()` and `pc_reset_hard()` restart DOS and read the existing C: marker. Graceful power-off and a new process do the same. Read-only MBR/FAT verification checks the installed system files against the source floppy, both FAT copies, marker bytes and image identity after reset/reopen. |
| OGC | Guest INT 10h probes exercise modes 04h, 05h, 06h and 40h and write register/VRAM witnesses through INT 13h. Raw renderer captures match all 640×200 or 640×400 pattern pixels: 640,000 comparisons, zero mismatches. Captured RGB intensities include the current renderer's display processing; they are not analog color measurements. |
| Clock persistence | A guest I/O probe sets 15 June 1988, 13:24:30 in 24-hour mode with host time synchronization disabled. After a normal close/reopen, it reads the same date and 13:24:58. This tests that date and mode only; 12-hour mode, rollover, interrupt and STOP behavior remain unvalidated. |
| Keyboard | Earlier BIOS 2.12 probes established an empty initial buffer, Esc through `keyboard_input()`, IRQ1 delivery and Ctrl+Alt+Del. This run exercises the compiled Ctrl+Alt+Del action in DOS. Native host keystroke delivery was not revalidated. |
| Collection and Configure | The real collection widget emits `olivetti-m240` / `m240` in all five locales. The normal selector retains `m240`. The native `-S` Configure entry constructs the M240 machine/display/floppy/storage pages and reports valid memory selection. |

Test scripts, hashes, captures, register witnesses and working media are
preserved privately with the machine record. No ROM, DOS disk, manufacturer
manual or other restricted asset is committed.

## Remaining work

MM58274 behavior, DIP mapping and board-specific timing need comparison with
original schematics or hardware. Optional 8087, 720 KB drives, other RAM
populations, OEC/OVC, serial/parallel peripherals and expansion conflicts are
outside this test configuration. The alternative 2.11 path remains separate.

UI verification combines automated widget tests with a debugger inspection of
the native Configure dialog. A manual Windows click-through remains pending:
the desktop automation helper could not initialize. Calling Qt teardown from
the debugger also faulted, so it is not evidence of a successful dialog close;
normal DOS VM shutdown/reopen was verified independently.

Some debugger-triggered offscreen captures were stale or incomplete. A later
capture requested through the normal raw-screenshot queue shows the complete
DOS prompt and marker, matching a read-only OGC VRAM dump. Earlier captures are
retained as instrumentation evidence, not treated as failed disk boots or as
proof of a native Windows display defect.

The full build's existing `pcs86-speed` test fails to link because `ppispeakon`
is unresolved. The BluMach executable and the other 21 host contracts build and
run. That unrelated test failure is retained, not removed or counted as a pass.

## GO708 DIR noise and refresh follow-up, 18 December 2026

The subsequent interactive report of dots during DIR and an approximately
30 Hz indicator was reproduced on the same experimental profile. The selected
device is the Olivetti GO708 OGC, which shares CGA configuration and extends its
modes. The [Olivetti M240 manual, Appendix C, p. C-4](https://www.minuszerodegrees.net/manuals.htm#Olivetti)
identifies GO708, 32 KB, 200/400-line output and J1/J2 monitor choices. That
appendix does not establish oscillator frequency, refresh or VRAM arbitration.

The inherited `ogc_device` uses `cga_config`, with snow enabled by default;
`ogc_read()`/`ogc_write()` deliberately corrupt the character-fetch buffer to
model it. An isolated DIR comparison changed only GO708 `snow_enabled`:
one queued raw frame had 108 lit pixels in otherwise blank columns 400–639
with snow enabled and zero with it disabled. This identifies the source of
the emulated dots, not whether a real GO708 should produce them. No default
or hardware behavior was changed.

An independent guest probe measured vertical-status periods against the
emulated PIT: **29.961568 Hz in text mode 03h** and **29.961192 Hz in mode 40h**,
four samples each. These are emulated signal measurements, not physical monitor
measurements. The Qt indicator counts rendered frames; here the near-30 rate
also exists in guest-visible status. Earlier successful pixel-pattern tests
do not establish correct scan timing.

The shared `cga_out()` path recalculates CGA timings, while `ogc_out()` restores
OGC timing only for the existing M19/GO380 standard-40h condition. This is a
specific implementation lead, not evidence that the GO380 clock should be
applied to GO708. Obtain GO708 clock, scan timing and VRAM arbitration evidence
before changing these paths. No physical timing or snow-fidelity claim is made.
The original measured witnesses, captures and failed instrumentation attempts
remain in the private preservation record; no ROM, disk or manual is included.
