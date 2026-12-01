# Open BIOS compatibility audit — 2026-11-30

The first audit pass concentrates on the memory-card path used by Spyro the
Dragon. It fixes reproducible defects and establishes tests that run the real
replacement BIOS. It is not a claim of complete PlayStation BIOS compatibility.

## Confirmed defects and fixes

| Area | Previous behavior | Current behavior |
| --- | --- | --- |
| Formatting | Sector 63 received a broken-sector record; its write failure was ignored by `|| true`. | Writes the MC header copy and returns failure if that write fails. Invalidates the directory cache before changing metadata. |
| Asynchronous file I/O | Performed the entire transfer synchronously, returned a byte count, and omitted file-handle completion events. | Returns zero after queuing, moves sectors through the existing VBlank card driver, advances the file offset on completion, and delivers software and file-handle completion events. |
| Pending saves | A file handle could be closed and reused while its transfer still referred to the same file-control block. | Rejects close while that file is active; the common close path preserves the handle on device failure. |
| Errors and events | Old error events could survive into a subsequent file operation. | Clears software result events when starting a file transfer; reports removal without a false success event. |
| Directory integrity | Accepted damaged directory checksums before allocation. | Rejects corrupt directory frames before using their allocation information. The MC signature remains the header acceptance test. |
| Two slots | Directory loads shared one completion countdown and result. | Keeps load state per slot and rejects conflicting high-level operations on a busy slot. |
| Allocation | A signed high-word block count could index an uninitialized allocation list. | Reads the count unsigned and rejects requests larger than fifteen blocks. |
| Erase and rename | A cyclic erase chain could hang; rename could silently act on the source card despite a destination on another card. | Checks erase chains before changing them, rejects loops and links into other first blocks, and rejects cross-card rename. |
| Directory listing | Returned a block index in the LBA field. | Returns the first physical sector of the file. |
| Low-level bounds | Accepted sector 1024 on a 1024-sector card. | Rejects sectors outside 0–1023. |

Async setup masks interrupts while publishing the operation and buffer state.
Metadata formatting leaves file-data blocks untouched, as tested on zero-filled
and FF-filled cards in both slots.

## Spyro verification

Used the user's existing **Spyro the Dragon (USA)** CHD and the built-in BIOS,
with disposable cards. No retail BIOS was loaded. Tested:

1. Boot with an unformatted card and explicitly select Format on the destructive
   confirmation screen. This screen defaults to Cancel; cancelling is not a
   formatter failure.
2. Create the game's save file and start a new slot. The old build produced black
   output after this save flow in the scripted run; the patched build continued
   through the intro and into Artisans.
3. Rescue Nestor, return to his platform, and select the fairy's Save Game action.
4. Observe `GAME SAVED`, exit the emulator, and boot again with the resulting
   raw memory-card image. The first slot shows the saved Artisans progress and
   one rescued dragon.

The old build could display `FORMAT COMPLETE`. The demonstrated defect must
therefore not be described simply as “Spyro cannot format”: formatting, creating
the save file, asynchronous writes and subsequent reads are separate stages.

The controlled card regressions use the same host emulator with the original
source-built BIOS substituted at link time. All eight groups fail against that
original BIOS and pass against the updated BIOS. This isolates the BIOS changes
from graphics, disc or frontend changes.

## CD additions for v1.1

The CD command poller now consumes interleaved data responses while waiting for
its command acknowledgment. Accelerated reads respect the controller's receive
window so that a pending sector is not replaced between acknowledgment and the
BIOS requesting its FIFO data. Raw-sector and audio streams retain normal pacing.
This follows the public [CD command/response documentation](https://psx-spx.consoledev.net/cdromdrive/).

An additional generated-disc BIOS test checks an eight-sector read, a 128-sector
read with every payload byte verified, and repeated seek/read/pause operations at
16x with Instant seeking. The controller regression independently tests both
seek commands, delayed acknowledgment, sector data/order, intentional sector
discard, throughput and XA/raw-stream pacing. Spyro and MGS boot checks exercise
the combined maximum settings. These supplement the memory-card groups below.

## Automated and platform validation

Eight groups cover formatting, final-write failure/removal, sync/async
multi-block I/O and completion events, checksum rejection, rename, concurrent
slot loads, allocation/listing and cyclic erase chains. The suite also checks
that formatting preserves data blocks and that a pending transfer's file handle
cannot be recycled.

Passed on x86-64 and natively on Raspberry Pi 5/AArch64 with:

- Fast, Balanced and Exact with JIT enabled.
- Fast with the interpreter.
- The existing BIOS-option, controller-option and progressive-GPU regressions
  on x86-64, plus the AArch64 fastmem signal-handler regression on Pi 5.

Linux x86-64 and AArch64 libretro cores compile. Separate boot smoke runs use
Crash Bandicoot 2 (USA), Tekken 3 (USA) and Gran Turismo (USA, Rev 1). These are
boot checks, not full-game compatibility claims.

## Source provenance and distribution

- Public hardware/API documentation: [psx-spx BIOS](https://psx-spx.consoledev.net/kernelbios/)
  and [card protocol/format](https://psx-spx.consoledev.net/controllersandmemorycards/).
- Open reference: PCSX-Redux's MIT-licensed OpenBIOS. The locally inspected
  nugget reference is commit `af7518f27df8f0237b959a5ddd955dfd2b629a6b`.
- Both bundled Shinonome font files match that reference byte for byte. Their
  public-domain provenance is retained in `bios/font/README.md` and `bios/NOTICE`.
- Chakra Petch's copyright and full OFL text are retained in `bios/NOTICE`.
- The MIT notice is retained in `bios/NOTICE`, including in the generated ROM
  and consequently in cores embedding that ROM. The custom logo/audio generation
  uses the project's own intro sources.
- A forced rebuild reproduces both the ROM and generated C image byte for byte.
  Neither the build nor the automated card regression suite needs a Sony BIOS,
  Sony SDK, commercial font or Sony boot animation/audio.

This establishes the inputs and notices inspected in this pass. The existing
implementation uses a reference that explicitly documents reverse engineering;
it must not be advertised as certified clean-room code or as a legal guarantee.
No Sony BIOS bytes, disassembly or leaked source were used to implement these
changes.

## Remaining compatibility work (historical first pass)

The follow-up [fuller API audit](openbios-compatibility.md) implements the
card/CD/API gaps listed below and records current validation and remaining
hardware/revision limits. This list is retained as the first-pass record.


These are still open audit items; the changes above do not resolve them:

- Broken-sector replacement mappings are not consumed by the filesystem. Real
  card dumps using those mappings need dedicated read/write fixtures.
- `undelete` has no card-device implementation. Deleted-chain recovery and
  partially reused deleted chains need their own compatibility tests.
- Filesystem directory caches are per physical port, not per multitap sub-card.
  Low-level multitap support does not establish safe multi-card filesystem use.
- Directory loading still performs its reads synchronously and delays the
  completion event; exact polling, hot-swap, low-level/high-level overlap and
  callback reentrancy deserve hardware-derived timing fixtures.
- Some CD-ROM entry points are dummies or unimplemented, and other intentionally
  unused dispatch slots are present. Each callable API needs an explicit
  implemented/unsupported/verified inventory, rather than a compatibility
  percentage based on the number of non-null pointers.
- Kernel patch detection, exception layout, heap/libc corner cases, PAL/Japanese
  games and broader save/load/reset coverage require additional regressions.

Use independently written fixtures and public behavioral documentation for
future changes; retain notices for any openly licensed reference adaptations.
