LodePNG version 20250506, extracted unchanged from Emu48 1.68 source:
https://www.hpcalc.org/hp48/pc/emulators/e48sp68.zip
Files LODEPNG.C and LODEPNG.H are stored here with lowercase names.
Upstream project: https://github.com/lvandeve/lodepng

SHA-256 of the extracted bytes:
3d9d0b99e913d44670fd900141ae468da9b46b86abc11224b821df0b77cb616d lodepng.c
b735b7e0357319973e9488d520d7f270d734a6e9e1bf924fb1d5b8d26d7e97ce lodepng.h

The original permissive license is retained at the top of both source files.
The native build disables encoder, ancillary metadata, error strings and the
large CRC lookup tables. native/png_crc.c supplies a 64-byte-table CRC-32.
