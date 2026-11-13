# W&W RAMBOX I and II

The 0.7 preview implements MOD hardware code 8 for the HP-41C/CV/CX;
this is not included in the published 0.6 preview. The portable core provides
the behavior to both frontends; no host driver is required. One RAMBOX can be
installed at a time.

HEPAX can be installed after RAMBOX, matching V41. Its physical home page is
independent of the UI slot, and ROMBLK moves only HEPAX ROM pages while leaving
covered RAMBOX memory at its original addresses. The reverse loading order is
rejected when RAMBOX's fixed pages collide with HEPAX; install RAMBOX first.
This does not imply complete V41 peripheral parity.

RAMBOX I supplies pages 8–F in one bank. RAMBOX II supplies the same pages in
two banks. The supplied V41 MOD files put the operating ROM at page 8 and
writable memory at pages 9–F. Install RAMBOX before other modules occupying
these addresses. A module's UI slot remains distinct from its fixed ROM-page
placement: RAMBOX spans multiple physical port pairs.

## First start

After `MEMORY LOST`, the original firmware can ask `CLR RAMBOX?` and then
`TEST RAMBOX?`. These are modal ROM prompts: ordinary calculator keys are
ignored until a recognized answer is entered. Use J/Y for yes or N for no;
on the calculator face these are the ALPHA-letter positions (Y is the multiply
key, N is ENTER). A desktop keyboard can send `y` or `n` directly. Clearing
initializes RAMBOX memory; choose N to retain existing contents. Choose N at
the test prompt to skip the self-test and return to normal calculation.

This startup sequence is documented in section 1.6.4 of the
[W&W RAMBOX manual](https://literature.hpcalc.org/community/ww-rambox-de.pdf#page=18)
(printed page 16, PDF page 18), and matches the supplied V41 I/II ROM prompts.

## Bank switching and overlays

Instructions executed from a RAMBOX bank group have these effects:

| Instruction | Live page selection | Saved `HeaderCustom[0]` latch |
| --- | --- | --- |
| ENBANK1 | Both odd and even pages select bank 1 | Clear to 0 |
| ENBANK2 | Odd pages select bank 2 | Set bit 0 |
| ENBANK3 | Even pages select bank 2 | Set bit 1 |
| ENBANK4 | No immediate change | Set both bits |

The two banks must still belong to the RAMBOX group for that page to switch.
POWOFF preserves RAMBOX bank selection; a hardware reset returns live banks to
bank 1 without changing the saved parity latch. Bank numbers above are the
one-based MOD/V41 convention.

Later fixed-page modules can cover any RAMBOX page, including its operating
ROM. Automatic placement treats RAMBOX RAM as available and starts at page 8,
so the usual first free location is page 9. Covered pages retain their contents,
write protection, owning module, original file-page index and bank-group metadata.
They become visible again when the covering module is removed. Installing a
bank-1 overlay while bank 2 is selected does not forcibly change the active bank;
the overlay becomes visible when that page returns to bank 1.

Ordinary module ENBANK instructions require the target bank to have the same
owner and group. This intentionally differs from V41's unusual mixed-overlay
edge: its generic switcher accepts a target bank merely because some other bank
at that page belongs to the source group. The native rule prevents switching an
ordinary overlay into unrelated RAMBOX memory.

The low-level removal primitive supports page-only modules and can remove a
RAMBOX whose pages are partly covered. Chip-owning or main/extended-RAM-allocating
modules require the existing frontend configuration rebuild. Frontend removal
still resets calculator memory after confirmation. When RAMBOX removal makes
an overlay's old slot unsuitable, it tries the original slots and then at most
24 distinct assignments of remaining modules to slots. Each attempt uses a
fresh simulator; failure preserves the current configuration and trace.

## Persistence and failure handling

Native XML snapshots address module RAM by exact source-page index, including
covered pages. They preserve the CPU's live bank selections and the RAMBOX
parity latch independently. Old snapshots without source-page attributes remain
readable through the previous visible-address format.

Portable LOD export writes MOD2 sidecars containing all module pages, including
covered RAM and live write protection. It preserves page names, IDs, custom data
and the RAMBOX header latch. LOD import follows V41 by applying the parity latch
after restoring register records. A zero latch resets both parity groups;
nonzero latch bits select their corresponding groups without clearing the other
group. Thus an ENBANK4 snapshot can restore differently through LOD than through
native XML, matching V41's configuration loading behavior.

Invalid bank-latch values, occupied initial RAMBOX pages, duplicate RAMBOX
hardware, ordinary overlay collisions and unknown source-page identities are
rejected. Failed placement does not discard covered memory. Full configuration
replacement validates a separate simulator before replacing the live one.

## HEPAX coexistence

Load RAMBOX before HEPAX. The stock HEPAX and HEPAX Advanced modules use even
ROM pages; custom valid placement groups can choose an odd page. The controller
records the installed physical address independently of its logical UI slot.
For a relocated portable image, the first owned HEPAX RAM page identifies the
home address, matching V41's physical RAM-based reset behavior.

ROMBLK validates all four source ROM banks before changing memory. Each moved
ROM retains its owner, original file-page index and bank group. Its old backing
chain stays at the old address; the destination's chain becomes the ROM's new
backing. Thus moving over an occupied bank preserves the covered module, even
when the destination is outside RAMBOX. HEPAX's first hidden RAM page is revealed
at home when the ROM leaves and hidden again on return. Reset and deep sleep
return the ROM to that physical home. WPTOG only changes HEPAX RAM protection.

Native XML restores the live ROM position and owner-specific RAM. Portable LOD
sidecars describe HEPAX ROM at its physical home because V41 pairs the first RAM
record with the preceding ROM there. An inline comment on `:PC_REG` records the live ROMBLK
page for exact native reimport. V41 replaces that register line when saving
(standalone comments would survive), so importing
its snapshots reconstructs its normal first-free-page mapping (pages 5–F), unless
in deep sleep. This preserves physical RAM addresses and matches V41's loader;
V41 does not preserve arbitrary manual ROMBLK mappings through LOD. The original
UI slot is not used to infer the home address. If a foreign module occupies a
ROM-only HEPAX module's freed home, canonical LOD export declines before writing
files; native XML still preserves that layout. Failed
four-bank relocation and colliding reverse-order installation leave the existing
configuration intact. Peripheral removal continues to use a fresh simulator
transaction rather than detaching a chip with live CPU callbacks.

## Validation and reference

`np-rambox-test` always generates synthetic I/II fixtures. Optional arguments
accept the actual V41 `WWRAMBOXI.MOD` and `WWRAMBOXII.MOD` files:

```sh
np-rambox-test build/all-calculators/41cv/41cv.kml WWRAMBOXI.MOD WWRAMBOXII.MOD
```

`np-hepax-rambox-test` covers standard and Advanced HEPAX with both RAMBOX
versions, odd physical placement, foreign-bank overlays, protection, XML/LOD
restoration and reset. Actual unmodified combo ROMs also pass startup and
`2 ENTER 3 +` arithmetic.

Tests exercise isolated actual CPU instructions for bank switching, POWOFF and
WROM protection; hidden-page access, failed-load preservation, native snapshots,
portable LOD round trips, removal and trace lifetime. With actual module files,
the suite also boots each unmodified ROM, acknowledges its startup prompts and
checks arithmetic using the native X register. The complete suite passes under
Linux ASAN/UBSAN and on the Windows host. These checks do not claim exhaustive
execution of every RAMBOX application routine or physical hardware verification.

The opt-in `tools/test_v41_rambox.ps1` reference test also passes for both real
modules: native export, actual V41 load/save, then native reimport preserve
module metadata, visible and covered writable words, the bank latch and
uncovered bank selection with overlays on pages 8 and 9. It requires a local
V41 executable and refuses to run alongside an existing V41 process.

`tools/test_v41_hepax_rambox.ps1` additionally passes all four stock combinations
(Standard/Advanced HEPAX × RAMBOX I/II), with a foreign module on page 9. It checks
native ROM page 7, actual V41 Page View relocation to page 5, expiration of the
native inline mapping comment, and native reimport with every owned RAM page's
physical address and marker preserved. Advanced RAM remains on pages A–D and
does not overwrite the RAMBOX operating ROM or foreign page 9. The reference
load-order checks also confirm RAMBOX-first succeeds and a colliding reverse
order is rejected.

Behavior was checked against V41 R9O `HP41Kernel.cpp` (`Enbank`, `HardwareReset`,
`Subclass8`), `HP41File.cpp` (`isPageUsed`, `LoadMOD`, `ReconfigRamboxBS`) and the
W&W RAMBOX section of `Help/Help.txt`. That reference's RAMBOX implementation is
credited to Christoph Giesselink; original source notices remain intact.
