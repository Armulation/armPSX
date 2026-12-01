# Open BIOS compatibility audit — 2026-12-01

The initial pass compares armPSX v1.1 (`0cfe839`) with the public retail PS1 BIOS
interfaces and PCSX-Redux OpenBIOS. It implements the concrete gaps below.
It does **not** certify every game, every retail ROM revision or real-hardware
cycle accuracy. [The dispatch inventory](openbios-dispatch.md) records all 320
A0/B0/C0 slots, including runtime aliases, zero-return slots, fatal calls and
reserved jump-to-zero entries; these are not a compatibility percentage.

## References and target

Primary references consulted online:

- [psx-spx BIOS interfaces](https://psx-spx.consoledev.net/kernelbios/)
- [card protocol and format](https://psx-spx.consoledev.net/controllersandmemorycards/)
- [CD controller commands](https://psx-spx.consoledev.net/cdromdrive/)
- [BIOS revisions](https://psx-spx.consoledev.net/dev/ps1/kernelbios/versions/)
- [disc protection and subchannels](https://psx-spx.consoledev.net/cdromformat/)
- [PCSX-Redux OpenBIOS](https://github.com/pcsx-redux/nugget/tree/main/openbios),
  its [purpose/provenance](https://github.com/pcsx-redux/nugget/blob/main/openbios/README.md)
  and [compatibility notes](https://github.com/pcsx-redux/nugget/blob/main/openbios/COMPATIBILITY.md).

The reference source is nugget `af7518f27df8f0237b959a5ddd955dfd2b629a6b`.
Its OpenBIOS and common/libc/xprintf files are unchanged at the consulted
upstream head `7210b4da5121e82feb2c3c3fee8ae190ff8cf8ee`.
The CD state machine is adapted with its MIT notice. Formatted output retains
D. Richard Hipp's public-domain notice and the upstream notices. `bios/NOTICE`
is embedded in the ROM. The replacement browser uses original code and the
already bundled OFL Chakra Petch font. No commercial BIOS, Sony font, logo,
boot audio, leaked SDK or disassembly was used to implement this pass.

The target is a replacement for the **retail PS1 game-facing kernel**, with
later documented services available. Kernel identity remains armPSX's own.
PAL/NTSC follows content at reset and leaves external BIOS images alone.
Stable, documented libc quirks are reproduced at public entry points, while
internal filesystem validation uses normal C helpers. Undefined stack garbage,
allocator addresses and every timing accident of every Sony revision are not
promised. For example, interrupt-chain removal intentionally works beyond the
first element instead of recreating the retail bug that breaks driver removal.

## Confirmed gaps and resulting behavior

| Area | v1.1 gap | Implemented behavior | Main regression |
| --- | --- | --- | --- |
| Card recovery | No undelete device callback; find mode ignored | Recover intact deleted chains, reject reused/cyclic chains, enumerate deleted saves | `recovery` |
| Defective sectors | Replacement records ignored | Read/write remapped headers, directory and file sectors; allocate a replacement after persistent write failure, including async writes | `remapping`, `repair` |
| Directory loading | Synchronous work followed by an artificial delay | Actual queued requests through the alternating-port IRQ driver; per-port completion/error state | `load`, `load-removal`, `load-change` |
| Completion callback reentry | A newly registered event could receive the previous file transfer's completion | Publish both completion classes before invoking captured callbacks; exclude events registered during those callbacks | `callback` |
| Card removal/change | Could complete after removal, reuse a stale handle, or send write data before checking the new-card flag | Abort changed-card requests before their payload; invalidate caches/handle generations; report removal/change without false success | `change`, `load-change` |
| Card cache identity | Cache identified only the physical port | Reload on sub-card identity changes and reject overlapping operations on the same port | `load`; hardware limitation below |
| Card metadata | Partial chain validation; inconsistent names and errors | Validate live chains before use; bounded, case-sensitive card names and documented question-mark matching; preserve I/O errors | `chain`, `recovery`, `allocation` |
| Card internals | A0 device calls, write-test and callbacks missing/misrouted | Install A0(65–6F), AF and correct A7–AE callbacks; INFO aborts after receiving the flag; completion events survive idle frames | `change`, `devices`, `api` |
| Async CD | Seek/mode only changed variables; read blocked and ignored its mode | Interrupt-driven Setloc/SeekL, GetStat, SetMode, ReadN/ReadS and Pause; DMA for 2048/2328/2340-byte sectors | `cdread` |
| CD events/errors | Handler/enqueue stubs; wrong blocking status API; incomplete INT5 reporting | Install/remove handlers, completion/end/error events, persistent two-byte error results, auto-abort controls; A6 returns status without a destination pointer | `cdread` |
| Shared DMA | No real BIOS CD DMA handling | Own only channel 3's flags; let another enabled DMA handler run when its interrupt is also pending | `cdread` simultaneous-IRQ fixture |
| CD filesystem | Missing CdGetLbn, weak record validation, shared-buffer iterator corruption | Implement lookup, reject malformed records, reload iterator sectors, enforce read alignment and return zero on writes | `cdread` |
| Disc changes | Cached directory locations and old handles could survive a new disc | Track media changes, invalidate old handles, refresh ISO metadata and retain current directory only for the same media | `cdread` two-disc fixture |
| Kernel IRQs | Default IRQ events used incorrect classes; inverted timer clock selection | Correct event routing, retain the documented timer-2 default-event alias, fix timer flags and explicit exception-exit return value | `kernel`, `api` |
| Kernel allocation | Control blocks allocated in a private arena | Use the documented E000–FFFF kernel arena, keeping executable kernel RAM below DF80 | `api`, `kernel` |
| Public libc | Host-like conversion/search semantics and mismatched memory/string results | Retail prefix/sign/end-pointer rules, private-buffer strtok, search-only lsearch and documented compare/move/string quirks; public free/realloc behavior isolated from internal helpers | `api` |
| Formatted output | Limited formats and incomplete nested-call register clobbers | Upstream formatted-output engine; preserve all ABI caller-clobbered registers around B0 putchar | `api`; WipEout boot/menu |
| General devices | Action-based devices unsupported; missing I/O-abort recovery and circular-input services | Route non-filesystem I/O through DCB actions; implement abort recovery, scan/input/circular helpers and line editing; fix errno, signed getc, putc count and SEEK_END behavior | `devices`, `api` |
| GPU ABI | Wrong/undefined return values, missing caller-stack updates and wrong sync bit | Explicit assembly wrappers for documented argument-stack effects, preserved GP1 return register, correct GPU results and ready bit | `api` |
| Boot/browser | No card manager or audio player without a bootable game | Original card copy/delete/recover/format interface with confirmation; audio play/pause/stop/track selection; data-disc reboot action | `browser`, `audio` |
| Audio disc identity | Controller supplied a PlayStation data ID even for audio-only discs | Classify the TOC on insertion/reset; browser can identify audio without repeatedly attempting ISO reads | `audio` |
| Executable loader | Accepted short body reads; header helper bypassed sector-sized reads | Load full header sectors and reject incomplete executable bodies | game boots and generated fixtures |

The existing 18 upstream kernel patch signatures remain present. Their hashes
match the reference; the existing patchable exception layout and DF80 boundary
are preserved. Unknown game patch patterns are not automatically safe merely
because known signatures match.

## Initial-pass validation

- **22/22 CTest groups** pass on x86-64.
- The complete generated-fixture suite passes with Fast, Balanced and Exact,
  plus Fast with JIT disabled, both on the host and **natively on Pi 5/AArch64**.
  Each complete run checks 298,076 assertions, including payload bytes; this
  number does not measure game compatibility.
- Pi 5 also passes CD-speed, live BIOS switching, controller-option and fastmem
  signal-handler regressions. Host BIOS/controller/progressive-GPU checks pass.
- Linux x86-64 and AArch64 cores compile. The ROM remains 512 KiB and kernel
  BSS ends at `0x9cf0`, below `0xdf80`. The fixed 8 KiB kernel heap is separate
  at E000–FFFF. Forced rebuilds are checked for reproducibility.
- Eleven new fixture groups fail with the v1.1 source-built ROM substituted into
  the **same updated host emulator**, and pass with the new ROM. This isolates
  BIOS changes from host-controller changes. The audio-disc classifier is
  separately exercised by the generated two-track audio fixture.
- Browser tests drive the emulated pad and inspect disposable cards after copy,
  cancelled delete/format, confirmed delete/format and undelete. Audio tests use
  procedural PCM and check play, pause, second-track play and motor stop.
- Generated CD tests cover normal/accelerated reads, both async read commands,
  all three sector sizes, error persistence, simultaneous CD/other-channel DMA,
  and a swap between ISOs with different roots/file extents.
- Existing local games reach: MGS's opening sequence at 16x/Instant, Spyro's
  save creation and Artisans intro, WipEout USA's menus, Azure Dreams's title/save
  menus, and WipEout 2097 Europe's startup/menu flow. These are bounded boot/menu
  checks, not complete-game certifications. Spyro 2 Europe reaches its menu but
  the local image lacks SBI/subchannel protection data, limiting that check.

Logs, baseline substitution results, screenshots and dispatch JSON are in
`/home/jake/armPSX-test-results/bios-complete/`. No existing save was overwritten.

## Follow-up: recoverable metadata and browser gaps

A second pass starts at `d32c8b4`. These are concrete fixes rather than a claim
that every unidentified compatibility issue has been resolved:

- **Interrupted create/delete/undelete:** write continuation records before the
  head, which serves as the commit record. On a checksummed directory reload,
  normalize mixed live/deleted continuation states according to an intact head;
  reclaim unreferenced live continuations left by interrupted creation. This
  works through synchronous opens and the queued IRQ directory loader. Failed
  directory writes invalidate the cache. File payload sectors are left intact.
- **Ambiguous metadata:** protect blocks referenced by even malformed heads;
  reject shared ownership between live chains before writing any recovery plan.
  Deleted chains that overlap a live chain are not resurrected. This is bounded
  recovery from identifiable interrupted operations, not arbitrary damaged-card
  reconstruction or a journaled filesystem.
- **Interrupted format:** invalidate the MC header before rewriting metadata and
  publish the valid header only after the directory, mappings and write-test
  frame succeed. Failure remains detectable and a subsequent format can retry.
- **Audio browser:** use GetTN to constrain selection to the actual track range,
  display a track list and query GetStat/GetlocP for current playback/time.
  Polling does not change modes or restart playback. A raw GetlocP result is not
  mistaken for a status byte or media-change signal. Removal disables stale
  track playback. Controller diagnostics used by tests are read-only, so tests
  cannot consume a command owned by the browser.
- **Save previews:** parse SC headers, 16-colour palettes and all one/two/three
  icon frames from the selected save. Render ASCII and supported Shift-JIS title
  glyphs with the existing free fonts; malformed headers fall back to filenames.
  Artwork comes from the user's card, with no retail shell assets bundled.
  Two/three-frame animation follows the documented PAL cadence and the nearest
  NTSC frame durations. The original browser now draws into alternating VRAM
  pages and switches after completion at vblank, avoiding refresh tearing.
- **Unknown kernel table callers:** emit a bounded, deduplicated diagnostic with
  table, callsite and masked hash. Ordinary table access is not labelled proof
  of a patch. Unrecognized instructions remain untouched; existing recognized
  signatures retain their behavior. This improves diagnosis, not support for
  an unknown patch whose requirements have not yet been established.

Follow-up regression groups are `metadata`, `metadata-ambiguous`, `failure`,
`audio`, `browser-icons` and `patch-diagnostics`. They use generated cards,
procedural PCM and original MIPS fixtures. The updated emulator with the
previous source-built `d32c8b4` ROM fails the new recovery/ownership, format,
track-limit, icon and diagnostic checks; the updated ROM passes. Card tests
simulate removal during multi-record operations and compare preserved payloads.
Browser tests drive the emulated pad, inspect rendered palette colours over
multiple animation periods and check a Shift-JIS title glyph. Single-frame and
two-frame icons use NTSC; three-frame icons are also exercised in PAL.
Screenshots are also inspected visually. Logs and before/after results are in
`/home/jake/armPSX-test-results/bios-followup/`.

Follow-up validation:

- **26/26 CTest groups** pass. Full generated-fixture runs pass in Fast,
  Balanced, Exact and Fast/interpreter on x86-64 and natively on Pi 5/AArch64.
  Each complete run checks **298,225 assertions**. Six regression groups fail
  when the preceding `d32c8b4` ROM is substituted into the same updated host.
- The 512 KiB replacement ROM has BSS ending at `0xa120`, below `0xdf80`,
  with the separate E000–FFFF kernel heap unchanged. A forced full rebuild
  reproduces both the ROM and generated C byte for byte. BIOS compilation is
  warning-free. Host and AArch64 cores compile.
- Existing live BIOS/controller switching, CD-speed and native fastmem-handler
  tests pass; the host progressive-GPU regressions also pass.
- On the final native Pi build, Spyro USA recognizes an existing one-dragon/1%
  disposable test save and reaches Artisans after the load-menu input; MGS USA
  reaches the submarine opening at 20,000 frames; WipEout USA reaches its class
  selection menu. These remain bounded checks, not full playthrough claims.

## Game regression fix: card patch continuation

A 32-game native Pi sweep against the user's PS1-on-PSP BIOS exposed fatal
OpenBIOS exceptions in FFVII USA Disc 1, Resident Evil 2 Dual Shock USA Disc 1
and Gradius Gaiden Japan Rev 1. A diagnostic RAM watch in FFVII showed game code
writing `0x40000000` to `B0Table+0x9c4` (`0x1238`), replacing the instruction
that saved S3 in DeliverEvent. This was a latent error in the recognized card
patch counterpatch, exposed by the audit's changed kernel layout.

Both card-delay patch variants resumed at word 12, the original copy loop's
final delay-slot store. The counterpatch had skipped the pointer setup, so this
remaining store wrote through the B0 table pointer into unrelated kernel code.
The branch now resumes at word 13, skipping that store as well. This is one
shared patch-boundary fix; no per-game bypass or callback-address filter is
used. Other recognized and unrecognized patch behavior is unchanged.

The `card-patch-boundary` generated fixture exercises both recognized masked
fingerprints through GetB0Table and an original executable canary store/return
sequence. It verifies both the first call and an already-patched repeat. The
fixture fails with the preceding ROM and passes after the fix. Its non-executed
fingerprints come from the existing MIT OpenBIOS reference; it requires no
commercial BIOS or game. All 27 CTest groups and all four host execution
configurations pass (298,233 assertions per complete run).

On native Pi, the three affected games complete 12,000-frame reruns without
fatal exceptions: FFVII reaches its menu, RE2 advances beyond the failed card
check to a memory-card selection prompt, and Gradius runs its attract sequence.
The same inputs and disposable-card setup are used as the failing/reference
runs. These are bounded regression checks, not complete save/playthrough claims.
Detailed logs and comparisons are in
`/home/jake/armPSX-test-results/bios-game-fixes/`.

## Known limits and remaining compatibility research

1. **Hardware outside this retail target:** full physical DUART/debug-terminal
   support, DTL-H host-file-server devices, PS2 extensions, arcade ZN/System 573
   security hardware and SCPH-5903 Video CD functionality are not implemented.
   The normal dummy console is intentional; the dispatch inventory identifies
   A0(98)'s physical-terminal limitation rather than claiming that device works.
2. **Multitap card hardware:** BIOS cache identities are safe, but armPSX's SIO
   currently exposes only the two primary card images. B–D sub-card read/write
   compatibility cannot be claimed without extending that hardware/frontend and
   save-state support. This is separate from the repaired BIOS cache handling.
3. **Revision-specific bugs/timing:** no per-ROM-revision bug profiles or physical
   console traces were added. Precise SIO/CD latency, exception races on real
   silicon, torn/corrupt physical sectors beyond the bounded recovery above,
   unusual worn-card behavior and arbitrary kernel patches need dedicated
   hardware fixtures.
4. **Game coverage:** complete save/load/reset and multi-disc playthroughs across
   the catalogue remain unverified. NTSC-J font/address tests are present; a
   Japanese game playthrough was not available in the local USA/Europe collection.
5. **Protection/decryption is not one missing BIOS API:** SCEx identification is
   a drive/controller concern; LibCrypt uses game code and subchannel Q data.
   A CHD lacking that data needs the matching lawful image/subchannel metadata
   (often supplied through SBI), not a generic BIOS decryption function. The
   Spyro 2 Europe warning above is a concrete example. PS2/arcade security systems
   require their own hardware implementations; they are not retail PS1 services.
6. The browser is an original English interface, not a reproduction of Sony's
   graphical shell or every revision's localized menu. Its documented card and
   audio operations and animated user-save icons are tested. Retail shell
   artwork, exact menu reproduction and localized navigation are not supplied.
   Unsupported title glyphs use a placeholder.

OpenBIOS's compatibility file lists historic Azure Dreams and WipEout reports;
the linked upstream issues are closed. They were used as regression candidates,
not evidence that current upstream or armPSX necessarily has the same defects.
Open licensing and retained notices do not make the reference a certified
clean-room implementation or provide a legal guarantee.
