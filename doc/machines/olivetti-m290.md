# Olivetti M290 UC081/UC090 — experimental

This is the original EVA/ADAMO 80286 M290, separate from the TOPCAT M290 SP,
M290-25 and M290-30. The inherited `m290` identity is retained. The native
selector's unsupported 1984 suffix is removed; dated commercial sources still
disagree, so this does not establish a definitive launch date.

## Corrections and supported profile

The service guide specifies **12 MHz**, not the inherited 12.5 MHz. The CPU
selector now fixes the documented clock. The guide lists 512 KiB, 1 MiB and
2 MiB CPU-card SIMMs. The brochure's 14 MiB maximum uses separate MEM25-292
expansion cards and must not be interpreted as onboard RAM.

Only the tested 1/2 MiB populations are exposed. A fresh-CMOS 512 KiB trial
halted with `Memory Error` / `UNRECOVERABLE POWER-UP ERROR`; the failed evidence
is retained. That population, the 2 MiB+256 KiB switch setting and MEM25-292
expansion remain follow-up work. No memory-map capacity is invented to satisfy
the brochure maximum.

The five-language catalogue creates an interpreter profile with 1 MiB, no
80287, compatible external PVGA1A VGA with 256 KiB, a 1.44 MB floppy and no
hard disk by default. A blank 20 MB MFM option uses 612/4/17 CHS and a generic
WD1003-compatible controller. **That hard-disk option is not yet runtime
validated.** PVGA1A and WD1003 are functional substitutes; the original
GO481/GO727/GO731 cards are not claimed as exact models.

## Firmware selection

Both system images are 65,536 bytes loaded at F0000h. The creation template
explicitly selects `v117` in the Machine and Olivetti M290 sections.

| Selection | Expected path relative to ROM root | SHA-256 |
| --- | --- | --- |
| PDPB 1.17, 06/23/88 | `machines/m290/m290_pdpb_1.17.bin` | `375b1819f4d86136fbb4d6a144a7084270f474c94269983c5ad902a7f51853ee` |
| Legacy PEP3 1.25, 02/25/89 | `machines/m290/m290_pep3_1.25.bin` | `bd6301027d43dec92c525e09582bdf8847a8c9c6e84a65a1732766093bf05aba` |

The guide documents both revisions. The 1.17 source identifies an M290 dump;
its complete physical donor chain is not independently established. The 1.25
image remains qualified as a legacy image with unverified physical provenance.
Existing native profiles without a selection keep the old `v125` default and
path; revisions are not silently renamed or treated as identical.

The compatible video card also requires `video/pvga1a/BIOS.BIN`, 32,768 bytes,
SHA-256 `48ce7d4b834af1afef387342f620039491146bdc91fce2f13d9d8f53ccd5d9fe`.
No firmware, operating-system disk or third-party manual is distributed.

## Results at this draft checkpoint

- Preserved native baseline with legacy 1.25: cold POST and boot probe at
  1 MiB; configured bus 12,500,000 Hz; 640 KiB conventional +256 KiB extended
  +128 KiB shadow. Keyboard returned AX=1E61h for `a`.
- Corrected 1.17 profile: cold POST and independent boot probe passed at
  1/2 MiB and 12,000,000 Hz. Before CMOS configuration, BIOS memory services
  reported 640+256 / 640+1280 KiB, with 128 KiB reserved for shadow. Keyboard
  again returned AX=1E61h. These totals describe the observed firmware path.
- Original Olivetti M290 Basic Customer Test 1.07 (5/87) booted from a 1.2 MB
  working image, opened System Setup and accepted date/time, memory and floppy
  changes. Setup restarted the machine. Persistence across a new emulator
  process is **not yet validated**.
- The original **System Board test completed PASSED**. Configuration detection
  reports an unknown keyboard and assumes a 101-key model; this does not
  establish an exact CSLD keyboard-controller implementation.
- The dedicated profile tests and three standalone Qt suites pass, including
  creation from the real collection widget in all five languages. A native
  Configure dialog check for the final profile remains pending.

Disk acquisition preserved original ZIP/IMD bytes. The Customer Test derivative
has 80 cylinders, two heads and 15 sectors: all 2,400 sectors contain valid data
or IMD compression, with no error/deleted/missing sectors. Extracted executables
were scanned before use. A separately acquired utilities IMD contains unusual
128-byte sectors outside its normal formatted tracks and has not been executed.

Early injected keyboard events were too brief for some utility transitions.
Separated make/release events and pauses restored navigation. Failed harness
attempts are not counted as guest input failures or successful configuration.

## Remaining work

Complete ordinary DOS floppy read/write, MFM partition/format/system transfer,
HDD boot and persistence, hard reset and Ctrl+Alt+Del, CMOS/RTC reopen and final
native Configure validation. Confirm Setup's final memory/shadow accounting on
a new cold process. Optional 80287, serial/parallel resources, ISA conflicts,
physical timing and exact expansion-card behavior remain unvalidated.

The inherited EVA model is BIOS-derived; generic AT functions aggregate
ADAMO/82C206 roles. This draft is experimental, not a fully validated machine.
A full engineering narrative is deferred; the operational boundary above must
be revisited before a stronger status.

## Sources

- [Olivetti Pocket Service Guide, chapter 5, pages 5-1–5-7](https://www.ardent-tool.com/Olivetti/Docs/service_guide/systems1.html)
- [Olivetti PC M290 Dutch brochure](https://classic.technology/olivetti-m290-sheet-dutch/)
- [PDPB 1.17 preservation record](https://archive.org/details/olivetti-m-290-bios-dump-version-1-17)
- [Olivrea: M290 Basic Customer Test 1.07 and utilities](https://olivrea.de/software/)
- [Olivetti documentation archive: System Software Configuration / Setup Utility](https://www.ardent-tool.com/Olivetti/)

Implementation origin was compared with the inherited 86Box fork `6a43d7973`.
