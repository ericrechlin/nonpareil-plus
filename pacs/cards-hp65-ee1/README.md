# HP-65 Electrical Engineering Pac 1

The manifest contains all 35 numbered EE1 programs on 40 official sides and one
manual-corrected alternative. The 20 Standard sides are in [HP-65 Standard Pac](../cards-hp65-standard/README.md).

Greendyk transcribed the Hewlett-Packard programs. The 29 original archived EE1
listings were retrieved November 13, 2026. Their
source bytes are recorded in `SHA256SUMS`. Their two-line PROG headers were
joined once into the .prog files (see CONVERSION.md, not shipped).
[Greendyk archive](https://archived.hpcalc.org/greendyk/hp65-cards/)

The two Reed Relay originals came from the owner-supplied 51-listing
`hp65-cards.zip` (SHA-256
`97d0c51919c1ddb4dbef88f389db4af041fb6b4cb5d408047193b7f3e9b2bdcf`).
Their playable derivatives retain all 100 steps and omit trailing CARD/HELP
text. Both match the independent Teenix conversion. The manual examples on
pages 60–61 check the initial wire size and WS=40 override across a card change.

The nine sides for EE1 programs 27–35 are exact Teenix conversions.
`EE1-18A-corrected.prog` restores printed page 128 steps 67–71, producing
25.59. The archived `EE1-18A.prog` produces .0256. Both are selectable.
Pinned source bytes, selected numerical examples and original-source failure
controls accompany the collection. [EE1 verification](../verification-hp65-ee1/README.md)
and [Standard verification](../verification-hp65-standard/README.md).

The archive's 2017 copyright notice covers its web pages. The community
transcriptions are retained for private, non-commercial use with the emulator.
