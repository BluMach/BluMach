# Olivetti M300-28 and PCS 44 — BA362

These are separate commercial products on the documented BA362 platform.
They are not the PCS 44/C, whose BA2033 board uses ETEQ support logic and
Cirrus video. The inherited emulator called `pcs44c` already combined the
BA362 VLSI/Oak hardware with its Award firmware. BluMach corrects that public
identity while retaining the internal ID, ROM path and NVR filename for saved
configuration compatibility. Neither product requires a duplicate board core.

## Documented configuration

Olivetti's Pocket Service Guide, volume I, chapter 35 specifies an i486SX at
25 MHz, VL82C486, VL82C113A, National PC87311 and Oak OTI-077. Video has a
fixed 512 KiB. Four soldered MiB plus one 4, 8 or 16 MiB SIMM allow exactly
4, 8, 12 or 20 MiB in total. The selector and creation templates enforce those
populations; the old configurable video-memory capacity has been removed.

Both catalogue cards select the base CPU without an FPU, internal video,
internal floppy/IDE controllers and a 1.44 MB floppy drive. An optional blank
IDE image uses the documented type-17 geometry, 977 cylinders, 5 heads and
17 sectors, totalling 42,519,040 bytes. Users supply and install their own OS.
The documented i487SX and OverDrive options are outside this tested profile.

## Firmware and first start

- Legacy expected path: `roms/machines/pcs44c/V032004G.25`.
- Combined image size: 131,072 bytes, loaded at E0000h; the integrated Oak
  device also obtains its video firmware from this image.
- SHA-256: `1924749e52a396b9a16f09da7257e0605d566d447a7648eda033c62b04f82ee3`.
- Identification: Award 486 Modular BIOS v3.20.04g-25, 01/20/93, Oak VGA V1.06.
- The service guide lists revision G and the later V032004K.25. Only G is
  selected. Its bytes match the preserved 86Box ROM set; physical donor and
  acquisition method remain unknown.

A fresh CMOS reports a checksum error. Enter Setup with Ctrl+Alt+Esc, configure
the drives, exit and confirm both exit and saving. F1 continues POST without
completing that configuration. An absent IDE disk should be set to NONE:
leaving it on AUTO can cause an IDE CMOS mismatch. With an attached disk, the
BIOS can ask `Auto Config IDE Controller (Y/N)?`; follow the displayed prompts.

## Validation boundary

Status is **experimental**, not complete hardware validation. The retained
baseline and corrected native Windows builds were tested with the same ROM.
A small independent boot-sector probe checked BIOS memory services and AT
keyboard delivery. Interpreter runs passed at all four RAM populations,
reporting 640 KiB conventional and 3,072/7,168/11,264/19,456 KiB extended.
The remaining 384 KiB below 1 MiB is reserved. The 4 MiB recompiler run also
passed; an old 16 MiB setting normalized to the valid 12 MiB population.
All those runs used internal Oak video, reporting 512 KiB and text mode 3
with 80 columns.

Setup navigation and CMOS save were exercised. An isolated copy of Olivetti
MS-DOS 5.00 booted from floppy and wrote/read a directory listing. DOS FDISK
created an active primary IDE partition, and FORMAT /S completed and transferred
the system. HDD-only boot, hard reset, Ctrl+Alt+Del and a fresh process all
returned to DOS and read the marker file. Before/after disk images were
byte-identical; both FAT copies agreed and IBMBIO.COM, IBMDOS.COM and COMMAND.COM
matched the source floppy by hash. These media are local test inputs, not
included in BluMach.

Catalogue checks cover 482 products in five languages. All 143 Python tests,
the three standalone Qt UI suites (50 collection cases), and 21 available native
contracts passed. The unrelated `pcs86-speed` contract has a pre-existing Windows
link failure for `ppispeakon` and was excluded explicitly, not counted as passed.

Setup currently reports **40 MHz** while the configured CPU bus is 25 MHz.
Independent analysis located the label selection at BIOS F000:9518–952D:
`IN(90h) & 7` indexes a text table. In an isolated baseline run, port 90h had
no handler and returned FFh; index 7 selects 40MHz. Index 4 selects 25MHz.
The BIOS writes 0Ch to ports 90h and FBh early in POST, but also uses other
bits of 90h. Physical ownership, reset state, masks and readback semantics
remain unverified. A constant return value or an assumed latch would affect
other POST paths, so this correction deliberately adds neither. This test
establishes the display mechanism, not effective instruction timing.
The inherited D80h board readout is a separate Tulip substitute; it must not
be presented as verified BA362 jumper logic or the cause of this label.
Other explicit approximations or pending checks include the RAMDAC substitute,
Flash programming/part identity, real jumper effects, CPU upgrades, physical
timing, graphics modes and refresh, RTC rollover, serial/parallel resources,
ISA conflicts, XMS/paging and manufacturer diagnostics. Manual desktop
Configure interactions still need checking; automated catalogue creation is
covered in all five languages. The native settings-only dialog and its machine
page were also constructed successfully with the final 4 MiB profile. An
earlier debugger-injected C++ member call passed an invalid `this` pointer and
faulted; that instrumentation attempt is retained privately and is not counted
as a Configure interaction test.

A full engineering narrative is deferred for this experimental correction.
The evidence boundary above must be revisited before a validated designation.

## Sources

- [Olivetti Pocket Service Guide, volume I, chapter 35, pages 35-1–35-14](https://www.ardent-tool.com/Olivetti/Docs/service_guide/systems1.html)
  identifies the BA362 and its firmware revisions, options and Setup.
- [TH99 M300-28 / PCS44 (BA362)](https://th99.infania.net/m/M-O/33344.htm)
  documents the board layout and jumpers; its unidentified BIOS field does not
  supersede the manufacturer's revision list.
- [Olivetti service guide, volume II, PCS 44/C chapter](https://www.ardent-tool.com/Olivetti/Docs/service_guide/systems2.html)
  identifies the distinct BA2033 hardware.
- The inherited implementation was compared with the 86Box fork at commit
  `6a43d7973`. ROM-set provenance is recorded privately; no firmware, OS disk
  or third-party manual is committed or redistributed here.
