# Imported-skin preflight

`np_skin_preflight(path, info, error, error_size)` validates imported PNG skins
without constructing a simulator or decoding pixel data. It uses the native
KML parser, so keyword case, `bitmap` aliases, comments and adjacent quoted
strings have the same meaning as in the actual loader.

On success, `info->model` contains the exact parsed model identifier and
`info->decoded_bytes` contains the conservative image-memory budget charge.
Callers must check the model against the intended installation target. On
failure, `info` is zeroed and the optional error buffer is terminated. Calls
must be serialized, like other uses of the inherited KML parser.

The import policy requires flat image filenames (no directories, drive names,
control characters, empty names, `.` or `..`; maximum 240 bytes). It checks every
referenced background, overlay, key, segment, annunciator and switch-position
image. PNG signature, IHDR fields and header CRC are inspected before decoding;
each encoded image is limited to 8 MiB and each dimension to 4096 pixels.

The aggregate charge is limited to 64 MiB. Every reference is counted, including
repeated references to the same file. A conservative 24 bytes per pixel plus
8 bytes per row accounts for 16-bit samples, inflate/filter scratch and output
conversion. The final frame, generated annunciators and segment mask are
charged separately. Encoded input has its separate 8 MiB limit. This is a
bounded import policy, not a measurement of the emulator's entire memory use.

Preflight is not proof that image pixel data or the NCD can load. The caller
must still trial-open the staged calculator and retain it only on success.
The importer must also bound archive input/extraction and prevent filesystem
changes between validation and installation. Existing trusted local skins
continue to use the ordinary loader; no filename policy is silently applied
to them.

`np-skin-preflight-test` covers parser aliases/case/adjacent quotes, comments,
traversal in different image roles, missing files, invalid headers/CRC,
zero/oversized dimensions, embedded NUL bytes in binary KML fixtures,
repeated-reference budget exhaustion and error
buffer boundaries. Its header-only synthetic PNGs intentionally cannot decode:
they demonstrate that preflight inspects metadata without decoding pixels.
All 37 prepared model skins and all 36 generated opposite-orientation variants
passed preflight. Focused ASAN/UBSAN, Windows-host
and Android-emulator tests passed. Generated variants are checked separately
while their generator is under review.
