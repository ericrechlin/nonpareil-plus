# HP-19C final exponent digit

The canonical HP-19C skin declares fourteen display positions instead of
thirteen. The unchanged Woodstock scan produces the final exponent digit in
slot 13 (zero based). Both `np_render` and `np_display_text` use the KML digit
count, so the old skin omitted that digit from the rendered display and the
text used by Copy. No CPU, scan, renderer, or clipboard implementation changed.

The existing geometry accommodates fourteen positions: digit offset 21 plus
14 × 17 pixels is 259, within the 277-pixel display rectangle. Generated
landscape skins preserve the digit count and display geometry.

`tests/hp19c_display.c` enters `1 EEX 2 3` and `1 EEX CHS 2 3` through actual
host-key mappings into fresh bundled-ROM simulations. It checks complete
positive/negative exponent text, the independently known seven-segment pattern
for final digit 3, and rendered pixels in that digit's rectangle. Temporarily
blanking only that segment slot must change those pixels. It also checks digit
and display bounds. No state file or OS clipboard is touched.

Compile against a matching existing native build (`BUILD`):

```sh
cc -std=c11 -Wall -Wextra -Werror -DNP_NATIVE -DHAS_DEBUGGER \
  -Isrc -Inative -IBUILD tests/hp19c_display.c \
  BUILD/libnonpareil_core.a -lxml2 -lm -lpthread -o hp19c-display
```

Use an isolated prepared `19c` directory with the corrected canonical KML and
its required images/NCD, then run:

```sh
./hp19c-display /path/to/19c/19c.kml
python3 tools/layouts.py --model /path/to/19c --orientation landscape
./hp19c-display /path/to/19c-landscape/19c.kml
```

Actual native validation on 2026-11-13 passed both skins (four ROM executions,
positive and negative exponent for each). The unmodified layout generator
retained all fourteen positions. Restoring only `digits 13` in the isolated
stock skin made the same test exit 1 at the complete-text assertion. Evidence:
`/tmp/np-hp19c-display-results.log`. This is native rendered-pixel and text
acceptance, not a claim of GUI clipboard interaction or new packaged assets.
