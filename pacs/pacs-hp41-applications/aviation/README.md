# HP-41C Aviation Pac

- Manual: `pacs/manuals-hp41-pacs/hp41-pac-aviation-en.pdf`
- SHA-256: `e0e5b70a014a0ea6ce8fb76677deb7adde18731961239bcb5ea6f9c4a0d21508`
- Title: HP-41C Aviation Pac (Hewlett-Packard, Corvallis, Oregon)
- Part number: 00041-90121 Rev. B (no date is printed)
- Module: `AVIATION.MOD`; model 41cv (no printer needed: the printed listings are read from the display)

Pages are the manual's printed numbers (PDF page = printed page + 4).

| # | Program | Pages | Examples | Script | Status |
|---|---------|-------|----------|--------|--------|
| 1 | Flight Management | 9-10 | 2 | `01 Flight Management.script` | 9 of 9 checks pass |
| 2 | General Aircraft Weight and Balance | 11-13 | 3 | `02 General Aircraft Weight and Balance.script` | 34 of 34 pass |
| 3 | Flight Plan | 14-19 | 1 | `03 Flight Plan.script` | 111 of 111 pass; includes a set-up of the Weight and Balance state (not in the manual's keystrokes) |
| 4 | Winds (In-Flight Winds, Headwinds and Crosswinds) | 20-23 | 2 | `04 Winds.script` | 12 of 12 pass; the page prints WIND=273.032 where the display shows the prompt WIND=273.032? (check uses the display) |
| 5 | Position by One or Two VORs | 24-27 | 2 | `05 Position by One or Two VORs.script` | 18 of 18 pass; display differs from the page in DIST VOR 12=? (shows DIST VOR12=?) and MH=289.? (shows MH=289.); the program names 1VOR and 2VOR are keyed with shift 1/2 |
| 6 | Mach Number and True Airspeed | 28-29 | 1 | `06 Mach Number and True Airspeed.script` | 6 of 6 pass |

Appendix A (Program Data, pages 30-31) has no examples.
