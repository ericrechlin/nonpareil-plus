# HP-65 Navigation Pac 1 — accepted subset

Programs whose primary-manual listing was hand-transcribed, keyed through the
HP-65 ROM, written to a virtual card, freshly reloaded and checked against the
manual's published examples. No archived HP-65 program bytes are known for this
pac; the manual listing is the only source.

Payloads are ROM-written captures. Transcriptions, scenarios, hashes, logs and
exclusion evidence are in [../verification-hp65-navigation](../verification-hp65-navigation/README.md).
Coverage is selected published examples, not exhaustive domains or branches.

NAV 1-27A is the skeleton program of Appendix 6 (Star Almanac Cards). The manual prints
no data on it and pictures no card; the user inserts a star's four values from the table
on page 95. It is not a verified program.

NAV 1-16B is the one card not taken from the manual. The manual prints only the A
listing of program 16 (Sunrise, Sunset, and Twilight); the physical card is the B
printing, and its 99-step listing was supplied separately. It was checked CODE against
KEYS, keyed through the HP-65 ROM and run on the manual's example: it gives 6.3114
where the A card gives the printed 6.3058. The formula gives 6h31m14s, so the B card
agrees with the arithmetic; the A listing's printed answer is about 16 seconds early.
Details are in the verification folder.
