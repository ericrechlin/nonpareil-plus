# HP-65 Machine Design Pac 1

Programs whose primary-manual listing was hand-transcribed, keyed through the
HP-65 ROM, written to a virtual card, freshly reloaded and checked against the
manual's published examples. All 35 programs and 40 sides are available. The
Kinetic Energy uses g NOP at step 76, correcting the printed CODE. Free
Vibrations keeps CODE g R↓ at step 34 because either roll gives the same
solution. No archived HP-65 program bytes are known for this pac.

Payloads are ROM-written captures. Transcriptions, scenarios, hashes, logs and
exclusion evidence are in [../verification-hp65-machine](../verification-hp65-machine/README.md).
Coverage is selected published examples, not exhaustive domains or branches.

MD 1-10B1 is the one card not taken from the manual. The manual prints only the A1
listing of program 10 (Progression of Four Bar System, card 1); the physical card is the B
printing, and its listing was supplied separately. It is a different, shorter program (92
steps). It was checked CODE against KEYS, keyed through the HP-65 ROM and run on the
manual's worked example: all 49 card-1 answers reproduce exactly. Details are in the
verification folder.
