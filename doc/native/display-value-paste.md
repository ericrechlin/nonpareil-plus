# Display values and validated paste key plans

`native/display_value.h` supplies shared helpers; it does not access a system
clipboard, dispatch GUI events, write registers, run instructions, or change
pause state. Existing `np_display_text` / Copy Display as Text is unchanged.

`np_display_value(app, out, size)` returns NUMBER, TEXT, EMPTY, or ERROR.
Numbers use a dot radix and optional `E` exponent. Text is trimmed at both
ends. It converts the visible digits, not hidden precision in X. Actual HP-41CV
ROM key tests produce ` 1,114_      ` -> `1114` and ` 1,114     12` ->
`1.114E15`. A full-mantissa Voyager display ` 1.234567 12` becomes
`1.234567E12`, preserving the display's precision. Messages such as XEQ and
Pr Error remain text rather than being interpreted as numbers.

The HP-41 radix follows user flag 28, as in V41's `Dialogs.cpp` radix handling.
ALPHA mode is read from the LCD annunciator register. A trailing underscore is
removed only when its preceding text matches the stored ALPHA suffix: a stored
literal underscore remains. Tests separately cover a literal underscore and a
literal underscore followed by a cursor. Arbitrary prompt glyphs cannot always
be distinguished from literal text; unmatched underscores are preserved.
Other models validate the complete visible numeric string under both radix
conventions. Grouped HP-12C displays `1,234.56` and `1.234,56` therefore both
copy as `1234.56`, and paste accepts only the corresponding locale's grouping.
A lone separator with three following digits can be either a radix or grouping;
without a firmware mode flag this is ambiguous. Copy retains that text, and
paste refuses punctuation until the radix becomes observable. Arbitrary error
text does not establish a locale merely by containing a comma or period. Whitespace is never silently joined into digits.

`np_value_number(text, radix, display, out, size)` is a bounded strict parser.
It validates grouped thousands, decimal placement, signs and optional exponent
before producing output. Display mode additionally accepts a final numeric
entry cursor and a separate exponent field. Ordinary paste does not accept
those display-only forms. It uses digit strings, not a locale-sensitive or
binary floating-point conversion. Invalid inputs, insufficient buffers and null
arguments fail without returning a partial value; output is cleared when a
nonzero writable buffer is provided.

`np_paste_plan(app, text, &plan, error, error_size)` returns a complete bounded
list of physical calculator key taps. Numeric lines are separated by CR, LF or
CRLF; ENTER occurs **between** values, never implicitly at the end. One terminal
newline is accepted; empty interior lines are rejected. Negative mantissas use
CHS; exponents use EEX and CHS. HP-41 ALPHA uses ordinary letter, shifted digit
and supported punctuation keys without toggling ALPHA. Unsupported characters
reject the entire plan. Lowercase ASCII input follows ordinary host typing and
produces uppercase ALPHA letters.

Plans contain at most 1024 taps from at most 4096 input bytes. Numeric input is
conservatively limited to ten entered mantissa digits and a two-digit normalized
exponent; excess precision/range is rejected instead of silently truncated.
Known program/shift modes, hardware PRGM switches, an off display, debugger
pause and I/O pause are rejected. There is no automatic clear, stack reset,
ENTER after the final item, or forced RUN. Existing partial entry therefore
behaves exactly as subsequent normal typing would.

The caller must release any held input, replay each tap with normal paced
physical down/up events, and cancel on model/state replacement, mode changes,
user interference, pause/breakpoint, close, or focus/lifecycle loss. The returned
simulator pointer is an identity check, not a lifetime guarantee. Never replay
the whole plan in a blocking loop or resume the CPU to defeat a breakpoint.

## Current scope and evidence

Copy conversion is exercised on all 39 prepared stock models. Numeric key plans
are exercised on 35 RPN selections, with direct decimal entry on models without
verified EEX keys and negative scientific entry on the others. HP-41C/CV/CX
also exercise grouping, comma radix, ALPHA, invalid-line rollback, paused refusal
and newline stack sequencing. Parser canaries and deterministic malformed-input
coverage run under ASan/UBSan. These are helper/ROM checks, not Windows clipboard
or asynchronous replay acceptance.

HP-01, HP-10 and the two HP-16C configurations currently reject paste explicitly:
watch/adding-machine and integer/base mode semantics need separate verified
profiles. Exponent paste is also rejected where no EEX mapping is verified
(including HP-10C and financial models without an EEX key). Custom KML scripted
or conflicting host mappings reject instead of executing scripts during plan
construction. The HP-80 CHS profile uses physical key 43, confirmed by the
patent ROM `chs1` entry at octal 072 and the NCD mapping. Canonical HP-19C skins
must include the repaired fourteenth display position; a visibly truncated
legacy skin is rejected by value conversion instead of yielding a wrong exponent.

Build `np-display-value-test`, then run:

```
ctest --test-dir build/value-asan -R '^display-value-' --output-on-failure
```

The test executable also supports `model.kml -1.25E-3` for a direct normal-key
probe, and `model.kml --display-smoke` for conversion admission alone. The optional
fourth argument supplies the expected *visible* numeric value when the display
has fewer mantissa positions than the entered number.

## Grouped-locale review regression

The first helper checkpoint incorrectly treated any non-41 comma as a radix.
An actual HP-12C `1234.56` entry exposed the failure: the displayed `1,234.56`
was returned as text. The follow-up tests execute the real ROM ON/decimal chord
and verify both decimal conventions, wrong-locale rejection, unchanged numeric
values, actual FIX 0 grouped integers (the 12C retains an explicit radix), a synthetic
missing-radix ambiguity control, and a nonnumeric punctuation negative control.
Additional financial-family probes enter `1234.56` on HP-22/37E/38C/38E/70/80/92.
These tests configure the decimal mode through keys, without writing firmware
flags or replacing the display. Only the missing-radix/error-text negative controls supply synthetic segment
values; the positive grouped displays and locale changes are real ROM.

A follow-up cursor regression distinguishes the zero-length-prefix case:
stored `_` with a lone visible `_` remains literal text; stored `_` with `__`
loses only the cursor; empty ALPHA with `_` becomes EMPTY. These three controls
use explicit synthetic LCD/stored-ALPHA fixtures and do not claim physical
keyboard entry of underscore. A nonempty ALPHA register cannot establish a
cursor from an empty matching prefix alone.
