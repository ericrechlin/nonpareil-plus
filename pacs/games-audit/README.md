# Games source and acceptance audit

`inventory.json` pins the complete unchanged Teenix archive and all78 members:
37 HPP sides,19 program numbers /20 sets (Space War1+2). The archive includes
listings/artwork/index material, none of which is executed by the importer.
`games.zip` is the unchanged source. Only the17 sides in
`../cards-hp67-97-games/manifest.xml` have acceptance in this batch.

The `.examples` files check seeded/deterministic final displays. `.plan` files
separately check ordered timed output and actual MAN-mode printer glyphs/PBMs.
No timed key-input game is qualified. The Games driver uses stock-ROM physical
keys and the existing Standard paper decoder without editing shared helpers.

Primary manual revision, exact PDF hash, inventory counts, selected examples,
negative fixtures and reproduction are documented in
[Games Pac report](../../doc/native/games-pac.md). `reviewed-pages.json` pins
source page renders; `evidence/primary/edition.png` retains the RevA mark.
`evidence/acceptance/suite.log` records all21 bounded process checks passing.
The source SST dumps are observational archive readbacks, not certificates of
independent manual listing equality. Accepted source words remain unchanged.

The next checkpoint adds NIM (W-mode), The Dealer and selected Biorhythms routines, with combined evidence in
`evidence/acceptance-next/`. `GA17.plan` is an **unqualified negative scenario**:
HP67 passes, but HP97 prints148.091110*** where PDF124 has no print marker.
`evidence/negative/bowling-paper-mismatch/` preserves both complete logs and
observed histories/paper. No Bowling payload is in the accepted manifest.

Blackjack fixed-seed two-game continuation is in `GA01.plan`; its dedicated
full-suite evidence is `evidence/acceptance-blackjack/`. Physical `store E`
uses the stock ROM. An optional sixth `observe` field asserts a separate97
LCD sequence (`_` denotes blank), independent of the actual printer assertions.
Timed shuffle input remains unqualified.
