# Native skins and keyboard commands

Native frontends open prepared Nonpareil KML files with their matching
same-basename NCD and referenced PNG assets. Windows can open these through
its file dialog or command line; **Select skin** changes presentation while
preserving the live calculator. Android provides per-model Auto/Natural/explicit
layout choices and a bounded flat-ZIP installer for compatible calculator or
skin packages. The installer validates filenames, KML, PNG dimensions and the
candidate calculator before replacing the active selection; see
[Android layouts and imports](android-layouts.md). The browser offers the
bundled stock and variant layouts, also preserving the live calculator when
changing skins; it does not expose the Android ZIP installer.

These are Nonpareil KML skins, not Emu48 KML. General NUI/NCZ archives and
arbitrary ZIP layouts are not supported. Android's accepted skin ZIP structure
and V41 configuration ZIP files are separate formats.

Keyboard scancode sections execute `map` and nested `ifpressed` commands.
Their behavior follows upstream Nonpareil's `src/csim.c`: `ifpressed` selects
the then branch for the current host key-down event and the else branch for
key-up. Its historical numeric operand does not select a calculator key.
`map` accepts a zero source operand as a wildcard; a nonzero operand must
match the KML scancode section. Destination keys must exist in the skin.
Enter and Backspace retain native-to-X11 scancode aliases; uppercase input
falls back to lowercase only when no exact scancode section exists.

All selected command lists are collected before dispatch. Evaluation permits
at most 32 nested conditions, 1024 visited nodes/scancode sections, and 256
maps per event. Exceeding a limit discards that event's command actions and
releases any held calculator key. This bounds cyclic in-memory graphs as well
as unusually large skins. HP-41C/CV/CX input tracks separate physical owners and
implements the Nut keyboard rollover scanner; see [keyboard rollover](keyboard-rollover.md)
for the tested transition and cancellation behavior. Voyager and other
architectures retain their existing single-key/debounce behavior. Skins should
provide matching key-up maps to balance their key-down actions.

Skin preflight rejects parsed executable commands that native input does not
implement: `press`, `release`, `setflag`, `resetflag`, `menuitem`, and `ifflag`.
It checks both branches of nested `ifpressed` lists. Nonempty button `ondown`
and `onup` hooks are rejected even when their contents are otherwise supported
`map` commands, because native pointer handling does not dispatch these hooks.
Errors identify the command and decimal scancode, or the hook and button keycode,
for example `Unsupported KML command 'press' in scancode 113.`

This check walks the existing parser's retained command tree. Comments and
quoted metadata containing command names do not trigger it; syntax errors remain
parser errors. Switch-position `onselect`/`ondeselect` are not productions in the
current grammar, so this change does not invent support or separate validation
for those tokens. `nohold` remains accepted: the parser stores it, but neither
upstream Nonpareil nor native code currently consumes it; no new semantics or
rejection rule is inferred. The supported `map`, `ifpressed`, default PNG overlay
composition and virtual-button pointer exclusion remain unchanged. Transparency
metadata is still accepted without promising a shaped native window. Custom
pressed-image effects remain unsupported; native input uses its existing key
highlight.

The new rejection applies to `np_skin_preflight()`: presentation-only Select skin
and Android bundle validation call this before publication/trial opening. A
rejection leaves the current calculator intact. Initial `np_open()` callers that
do not run preflight retain their existing behavior; this change does not claim
universal rejection on every calculator-open path, session-policy changes, or
Emu48 command compatibility. It does not modify `app.c`, the parser, or frontends.

`np-kml-commands-test` exercises the existing supported input behavior.
`np-skin-preflight-test` covers all six rejected commands directly and in nested
then/else branches, mixed case, both button hooks, precise diagnostics, comments,
quoted metadata, supported constructs and bounded/null error buffers.
`np-skin-switch-test` verifies that executable-profile rejection preserves the
live simulator/artwork, RAM/CPU registers, modules, breakpoints, trace, paper,
speed, run state and released-input state. These are native tests; no device ZIP
import or GUI run is claimed by this checkpoint.

Validation from isolated base `c6a8ea3`: all 39 canonical KMLs staged with their
assets and all 78 prepared Android KMLs pass preflight; the existing layout test
also opens/restores all 39 stock/variant pairs. Preflight, skin switching and
keyboard-command tests pass under ASan/LSan/UBSan with leak detection enabled.
The production/negative fixtures use the real parser, not keyword matching.
See [validation manifest](kml-preflight-evidence.json) for asset and log hashes.

## Pressed keys

A pressed key is shaded: every pixel of its button rectangle is darkened by
half (`np_render`, `native/app.c`). On the stock bitmap skins of the HP-35
(its three stock ones), 45, 55, 70 and 80 the shade also takes one skin pixel
round the rectangle, because their keys sit in a dark well that reaches into
that pixel, and left unshaded it is lighter than a black key . The rectangle alone still takes the press. A
bitmap skin is rendered at its own size and scaled whole by each frontend, so
the pixel scales with the key. The stock HP-65 and 67 skins show no such rim
and are unchanged. An adaptive face's keys shade their `cover`
instead: [adaptive faces](adaptive-skins-poc.md).
