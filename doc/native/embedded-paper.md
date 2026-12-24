# Embedded printer paper

Printing skins can display the newest rows of the same tape used by the
separate paper window and PBM export. Windows, Android and WebAssembly receive
these pixels from `np_render`; there is no platform-specific paper overlay.
Printing and clearing paper invalidate the calculator image even if its LCD
has not changed. The view never consumes or truncates the full paper history.

A skin can declare one top-level rectangle:

```
paper offset 358 6 size 222 48 end
```

Coordinates are absolute skin pixels. Width/height must be positive, and the
rectangle must fit the decoded background. The loaded skin rejects intersections
with the display, buttons or switches, including sizes inferred from their PNGs.
The renderer uses the existing 168-column tape as the roll every surface
shows: the paper feeds up one whole line before the first line prints, so
the roll opens with one blank line, and each printed
line is a slot of ten dot rows, two blank feed rows above its eight ink rows. The stored tape bytes stay the ROM columns. Scaled
uniformly with nearest-neighbor sampling, newest rows at the bottom. The
same rows are the Printer tab's tape on the Web, Android's Printer paper
sheet and the PBM and PNG exports. Skins without the declaration render
exactly as before.

The 91/92/97 use the vacant upper-right area beside their display. Since 0.14
the HP-10 face has the real printer window above
the keyboard, and its paper area is that window, one pixel per printer dot. The
supplied 19C artwork did not depict a printer area. Its added schematic rear
tray extends the canvas upward by 96 pixels; all original faceplate/overlay
pixels and control coordinates translate downward together. It is an artwork
addition, not a photographic reconstruction. `tools/add_paper_trays.py` recreates
that asset idempotently from the original image. Original KML image credits
and licenses apply to the derived artwork.

## Orientation

The optional global declaration is `orientation "horizontal"` or
`orientation "vertical"`. Other values and duplicate declarations are rejected.
Without a declaration, PNG loading and skin preflight infer horizontal when
width is at least height, otherwise vertical. `np_skin_info` returns the decoded
canvas width/height and resolved orientation. This is presentation metadata;
it does not change the calculator model or saved machine state.

## Validation

`np-embedded-paper-test` checks malformed metadata, rectangle bounds and control
intersections, newest-row selection, unchanged tape contents and unchanged
pixels outside the paper region; on a synthetic four-line window, the roll
from a cleared tape to one that has filled the window, dot by dot. Passing
the six prepared printer KMLs runs real firmware printing (the HP-95C through
its listing) and verifies that the visible paper is the roll, opening with
the blank line, and clear/repaint behavior.
`--legacy` followed by existing KMLs validates inferred orientation and renders
unmodified skins. The tray-generation check also compares the translated
faceplate and overlay pixels exactly against the originals.
