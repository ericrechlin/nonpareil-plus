# HP-65 / HP-67-97 application pac card library — catalog

Inventory of the ten HP-67/97 pacs and fifteen HP-65 pacs requested, with the
real data situation as of November 13, 2026. **No program bytes are invented**:
entries are archived HP-65 data, ROM-written checked HP-97 listings, exact
Teenix conversions, or explicitly disclosed manual-derived corrections.
Aviation AV25 changes two instructions to match the manual CODE column;
its original remains a negative control. Math08/13/14/33 also have disclosed
manual corrections, with preserved originals and numerical failure controls. Sunset checks use independent manual
equations rather than published numerical examples.
This November 13 inventory counted **488 loadable sides** across seventeen runtime collections.
Release 0.11 remains frozen at 134 sides. The original 25-pac scope accounts
for 420 development sides; the archived Standard collection adds 26 and the separate manual-edition collections add 42.
These counts do not imply complete pacs or exhaustive program verification.

| Integrated collection | Programs / scope | Sides |
| --- | --- | ---: |
| HP-65 Standard | All 20 archived programs checked against two editions | 20 |
| HP-65 EE1 | 29 original archive sides, two Reed Relay sides, nine more Teenix sides and one corrected alternative | 41 |
| HP-65 Aviation I | 29/29 programs; published examples, custom workflows and sunset-equation checks | 31 |
| HP-65 Math I | 40/40 programs; selected examples and custom workflows | 40 |
| HP-67/97 Business Decisions | 22/22 programs; selected published examples | 39 |
| HP-67/97 Math I | 19/19 programs; selected published examples | 39 |
| Teenix EE | 18/18 programs on both models; 35 archive and two manual-derived sides | 37 |
| Extra Standard | 13/15 programs run on both models; official variants under audit | 26 |
| HP-67 Standard Rev D manual derivatives | 11/15 programs; four ambiguous listings excluded | 21 |
| HP-97 Standard Rev C manual derivatives | 11/15 programs; model-specific paper checks | 21 |
| Teenix Statistics I | 21/21 programs; selected published examples, three direct-only workflows | 46 |
| Teenix Mechanical Engineering I | 23/23 programs; 02/10/23 direct-only, no printer claim | 50 |
| HP-65 Math II | 18/37 programs; 19 manual-keyed sides, 57 distinct published examples | 19 |
| Teenix Civil Engineering I | 18/18 programs; 17 stamping workflows, one four-side direct workflow | 35 |
| HP-67/97 Games archive | 10/19 programs; selected numeric, timed display and actual paper checks | 17 |
| HP-67/97 Clinical manual derivatives | 3/19 programs; actual paper and timed-display checks; CL03 excluded | 6 |
| **Total** | **Original request remains incomplete** | **488** |

Older BD19-only and
88-side checkpoints describe earlier evidence, not this inventory.


## HP-67/97 pacs (Business, Math and EE selected-example coverage)

| pac | manual | programs | listing source |
| --- | --- | --- | --- |
| Business Decisions | manuals-hp67-97/67-business.pdf | 22 | **22/22 programs executable; 39 sides; see programs.json** |
| Civil Engineering I | manuals-hp67-97/67-civil.pdf | 18 | 18/18 programs, 33 archive and two manual-derived sides; see cards-hp67-97-ce1 |
| Clinical Lab / Nuclear Medicine | manuals-hp67-97/67-clinical.pdf | 19 | 3/19 programs, six primary-manual ROM-written sides; see cards-hp67-97-clinical |
| Electrical Engineering I | manuals-hp67-97/67-ee.pdf | 18 | **18/18 programs, 35 archive + two manual-derived sides; see cards-hp67-97-ee1** |
| Games | manuals-hp67-97/67-games.pdf | 19 | 10/19 programs, seventeen exact archive sides; see cards-hp67-97-games |
| Mechanical Engineering I | manuals-hp67-97/67-me.pdf | 23 | **23/23 programs, 48 archive + two manual-derived sides; see cards-hp67-97-me1** |
| Math | manuals-hp67-97/67-math.pdf | 19 | **19/19 programs executable; 39 exact source sides** |
| Navigation I | manuals-hp67-97/67-navigation.pdf | not yet audited | full listings appendix |
| Statistics I | manuals-hp67-97/67-stat.pdf | 21 | **21/21 programs, 46 exact source sides; see cards-hp67-97-stat1** |
| Surveying | manuals-hp67-97/67-surveying.pdf | 19 | full listings appendix |

Counts above (except Navigation, not audited) were checked against the
manual introduction text on November 13, 2026. Program listings are present,
but OCR includes ambiguous digits and opcodes; it cannot be imported without
checking the scans and testing numerical results. All 22 Business Decisions
programs (39 sides), all 19 Math programs (39 sides), and 18 EE programs
(37 sides) have selected examples tested on both models. Statistics has all 21 programs (46 sides) with selected examples. Mechanical has 23 programs (50 sides). Civil has selected coverage for 18/18 programs (35 sides); Games has ten programs (17 sides) with selected checks;
Clinical has three programs (six sides); Navigation and Surveying remain manual-only. The received HP-67
Standard Pac is outside the requested ten: its 26 sides are included in the
488-side development total, but it does not complete another pac from that original list.
See `sources/teenix/inventory.json` for exact archive hashes and member sizes.

## Extra HP-67/97 Standard Pac

Programs SD01–SD13 have selected published-example verification on fresh HP-67
and HP-97 instances: **13/15 programs, 26 sides**. The collection contains
24 exact archive sides and two disclosed ROM-written Calculus sides. Examples
include Moving Average data-card write/read, Calendar Functions, and the
Calculus root/derivative scenario. See the [source and evidence record](cards-hp67-97-standard/README.md)
and [program inventory](cards-hp67-97-standard/programs.json) for per-program limits.
SD14 Moon Rocket Lander still needs a controlled scenario; SD15 Diagnostic
has an unresolved source-identity audit: the archive omits two HP-97 manual
instructions despite matching its final value. Neither is an accepted library
entry. Separate manual-derived HP-67 and HP-97 collections now include 11/15 programs on 21 sides each, including separately
verified Triangle and Diagnostic. Programs03/04/10/13 remain excluded because
of ambiguous manual operands. The original archive
Diagnostic remains excluded; see
[the identity audit](../doc/native/standard-pac-identities.md).

## HP-65 pacs

| pac | status | actual data | manual |
| --- | --- | --- | --- |
| Standard Pac | **20 distinct archived programs checked against two editions** | cards-hp65-standard/STD*.txt | manuals-hp65/65-standard.pdf |
| Electrical Engineering Pac 1 | **35 numbered programs checked; 40 sides + one corrected alternative** | cards-hp65-ee1/EE1*.txt | manuals-hp65/65-ee1.pdf |
| Math Pac 1 | 40/40 programs with scoped checks | cards-hp65-math1; remaining HPP candidates | manuals-hp65/65-math1.pdf |
| Math Pac 2 | 18/37 programs, 19/40 sides; octal, base conversions and complex operations | cards-hp65-math2 | manuals-hp65/65-math2.pdf |
| Stat Pac 1 | manual-only | — | manuals-hp65/65-stat1.pdf |
| Stat Pac 2 | manual-only | — | manuals-hp65/65-stat2.pdf |
| Electrical Engineering Pac 2 | manual-only | — | manuals-hp65/65-ee2.pdf |
| Finance Pac 1 | manual-only | — | manuals-hp65/65-finance.pdf |
| Navigation Pac 1 | manual-only | — | manuals-hp65/65-navigation.pdf |
| Aviation Pac 1 | 29/29 programs with scoped checks | cards-hp65-aviation; remaining HPP candidates | manuals-hp65/65-aviation.pdf |
| Chemical Engineering Pac 1 | manual-only | — | manuals-hp65/65-chemical.pdf |
| Machine Design Pac 1 | manual-only | — | manuals-hp65/65-machinedesign.pdf |
| Medical Pac 1 | manual-only | — | manuals-hp65/65-medical.pdf |
| Stress Analysis Pac 1 | manual-only | — | manuals-hp65/65-stress.pdf |
| Surveying Pac 1 | manual-only | — | manuals-hp65/65-surveying.pdf |

Reed Relay adds two verified sides in `cards-hp65-ee1`. The new
Aviation, Math and Reed Relay scenarios have 397 exact ROM assertions across 70 programs. The HPP
decoder is qualified by 43 complete archived overlaps covering 59 opcodes;
three discrepant EE1 sources remain quarantined. Conversion alone is not
execution verification.

The original 49 sides are an archive inventory, not proof that either pac is complete.
`help-index.txt` records the inherited title mapping. STD01A (Personal
Investment) and STD01B (Day of the Week) are different programs, not a
multi-side sequence. All 49 sides load. The EE1 subset now has its dedicated
[35-program verification](verification-hp65-ee1/README.md). For Standard, all 20 distinct archived programs now have selected numerical
checks (147 ROM assertions) against the original and June 1974 manuals; see
[Standard verification](verification-hp65-standard/README.md). STD08A includes
212°F → 373.15 K (original manual printed p.27). Its labels are
transcribed from p.26. Other numerical examples remain outstanding. Archived CARD sections supply
A–E labels for all 49 entries; EE110A1 key E has malformed HTML and remains
blank pending manual comparison.

## Sources

- HP-65 card data: Hewlett-Packard programs transcribed by Greendyk,
  https://archived.hpcalc.org/greendyk/hp65-cards/, 49 PROG-format card sides, unmodified.
- Teenix archives: Hewlett-Packard programs transcribed by Teenix, https://www.teenix.org/
  (see `sources/teenix/README.md`).
- Manuals: https://literature.hpcalc.org/ community scans (URLs in each
  directory's README).

## Missing / disclosed

- Archived extra Standard has 13/15 programs. Separate HP-67 and HP-97 manual
  derivatives each have 11/15 programs; equivalence and remaining
  manual listings are not fully established.
- Business, HP-67/97 Math and EE have selected examples for all numbered programs,
  not every branch. EE includes two explicitly manual-derived Output sides;
  rejected archived counterparts remain preserved as negative controls.
- Statistics has selected examples for all 21 programs. Mechanical has all 23 programs; Civil has all 18 programs; Games has ten programs with selected checks and Clinical has three selected programs and two pacs remain manual-only.
- HP-65 Aviation and Math I have scoped checks for all numbered programs,
  including disclosed manual corrections. Reed Relay adds two sides to the
  original 49-side Standard/EE1 archive; EE1 now has selected checks for all 35 numbered programs (230 assertions),
  using the separately labeled manual-corrected EE18 where the original fails.
  Standard now has selected checks for all 20 archived programs across two
  editions; this is not exhaustive mode coverage. Math2 has eighteen of 37 programs (19 of 40 sides); ten other requested HP-65 pacs remain manual-only.
- Data-card, printer, alternate-mode and exhaustive branch coverage remain
  limited to the per-program evidence records.
