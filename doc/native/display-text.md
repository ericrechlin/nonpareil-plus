# Display text decoding

`np_display_text` supplies clipboard and accessible text from the currently
rendered segment patterns. HP-41C/CV/CX use their actual NCD character generator,
whose uppercase letters occupy codes 0x01–0x1A rather than ASCII 0x41–0x5A.
The decoder translates that character map before matching. The HP-41 letter O
is distinct from its slashed zero; an unmatched 14-segment glyph no longer falls
through to the seven-segment digit table. ASCII punctuation is mapped explicitly;
period, comma and colon remain separate LCD punctuation bits. The goose symbols
at 0x2C/0x2E are not mistaken for commas or periods.

This reverses visible shapes, not program strings or CPU registers. Identical
shapes therefore have a canonical spelling: C precedes `[`, and lowercase v
precedes w. Special glyphs without an ASCII spelling remain `?`; no claim of a
complete Unicode rendering is made. The seven-segment models retain their
existing digit-first ambiguity rules and decoder behavior.

Focused tests load real prepared 41C/CV/CX NCDs and cover every uppercase and
lowercase glyph, O versus zero, punctuation, unsupported symbols, separate radix
bits, annunciators, blank display and `PRG IN HEPAX`. These deterministic pattern
tests complement module/firmware examples; they do not replace their execution
checks. No LCD timing, CPU behavior, segment images or register values change.
