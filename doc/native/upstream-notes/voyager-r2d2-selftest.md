# HP-15C self-test reports Error 9 (note for upstream Nonpareil)

For Eric Smith's Nonpareil. Draft only; not sent.

## Symptom

On the HP-15C, the power-on self-test (hold ON, press ×, release ON) ends in
**Error 9** instead of `-8,8,8,8,8,8,8,8,8,8,`. The 10C, 11C, 12C and 16C pass.
This has been the case since commit b1315e70 (31 Oct 2022). `src/voyager_lcd.c`
has not changed since that commit, so the note and patch below apply to it
directly.

## What b1315e70 changed

`voyager_display_bitmap_read()` serves R2D2 display registers 9 and A. It used to
return the low six bits as the complement of bit 7. b1315e70 made them read as
zero and kept the complement under `#if 0`:

> Someone said back in 2005 that the low 6 bits read back as the complement of
> bit 7, but I don't think that is correct, as it makes the Voyager on-divide
> display test yield incorrect displays.

`voyager_r2d2_install()` installs that read function at `index*0x10 + 9` and
`+ 0x0a` for every R2D2. On the 15C that includes the second chip (1LH1-0302,
registers 0x19 and 0x1a), which has no LCD driver bonded out.

## Why the 15C's second chip needs the complement

The ROM is not the problem: every stock Voyager ROM chip, both 15C chips
included, has a 10-bit end-around-carry checksum of 0x001, and the self-test's
ROM pass succeeds. The 15C fails in the RAM test of its second chip.

1. The test runs once for chip 0 with s10 clear, then sets s10 (ROM 0x1771) and
   repeats for chip 1. With s10 set, the walk starts at 0x1a with s11 set
   (0x17a7–0x17aa). It then visits 0x1a, 0x19, skips 0x18, and continues
   through 0x17–0x10 and 0xdf–0xc0.
2. At each register the walk writes the running pattern (held in M), reads it
   back into M and restores the original contents (0x17b7–0x17bc). So any
   difference in a read-back carries forward. Pass 1 uses `55555555555555`,
   pass 2 uses `aaaaaaaaaaaaaa`.
3. After 0x19 the firmware corrects the expected value (0x17c2–0x17cb). It
   loads 0x2a, negates it on pass 1 (s4 clear) and adds it to M's X field.
   So the firmware expects the walk to have changed the pattern by +0x2a on
   the 0x55 pass and by −0x2a on the 0xaa pass.
4. Complement-of-bit-7 read-back on 0x1a gives exactly that:
   - `…555` reads back as `…57f` (+0x2a).
   - `…aaa` reads back as `…a80` (−0x2a).
   - 0x19 then returns the value unchanged.

   Reading the low bits as zero instead gives `…555` → `…540`, so the pass-1
   compare at 0x173b fails (A = `…5555`, M = `…5516`) and the test shows Error 9.
5. Chip 0's walk starts at 0x07 and never touches 0x09/0x0a, so its pass says
   nothing about the LCD chip's registers.

Keeping zero read-back on the LCD chip, and using the complement only on a chip
without an LCD, satisfies both the ON/÷ display test that motivated b1315e70 and
the 15C self-test. I have not checked real hardware. This is what the 15C
firmware requires of that chip.

## Minimal patch

Against `src/voyager_lcd.c` as of b1315e70:

```diff
@@ -304,6 +304,35 @@ static void voyager_display_bitmap_read (nut_reg_t *nut_reg UNUSED,
 }
 
 
+// Display registers 9 and A of an R2D2 whose LCD driver is not bonded out
+// (the HP-15C's second chip, addresses 0x19-0x1a).  Their low six bits read
+// back as the complement of bit 7.  The 15C self-test (ON/x) depends on it:
+// its RAM walk of the second chip passes the test pattern through 0x1a and
+// 0x19 and then corrects the expected value by -0x2a on the 0x55 pass and
+// +0x2a on the 0xaa pass, exactly what this read-back produces.  The chip
+// with the LCD keeps voyager_display_bitmap_read (low bits read as zero),
+// which the ON/divide display test relies on.
+static void voyager_unbonded_lcd_read (nut_reg_t *nut_reg,
+				       int addr,
+				       reg_t *reg)
+{
+  int i;
+  for (i = 0; i < WSIZE; i++)
+    (*reg) [i] = nut_reg->ram [addr] [i];
+
+  if ((*reg) [1] & 0x8)
+    {
+      (*reg) [1] &= 0xc;
+      (*reg) [0] =  0x0;
+    }
+  else
+    {
+      (*reg) [1] |= 0x3;
+      (*reg) [0] =  0xf;
+    }
+}
+
+
 static void voyager_display_init_lcd_map(sim_t *sim)
 {
   calcdef_t *calcdef = sim->calcdef;
@@ -354,8 +383,10 @@ chip_t *voyager_r2d2_install (sim_t           *sim,
   sim->proc->create_ram (sim, io_base, 3);
   nut_reg->ram_read_fn  [io_base    ] = nut_ram_read_zero;
   nut_reg->ram_write_fn [io_base    ] = nut_ram_write_ignore;
-  nut_reg->ram_read_fn  [io_base + 1] = voyager_display_bitmap_read;
-  nut_reg->ram_read_fn  [io_base + 2] = voyager_display_bitmap_read;
+  nut_reg->ram_read_fn  [io_base + 1] = index ? voyager_unbonded_lcd_read
+                                              : voyager_display_bitmap_read;
+  nut_reg->ram_read_fn  [io_base + 2] = index ? voyager_unbonded_lcd_read
+                                              : voyager_display_bitmap_read;
 
   return chip;
 }
```

## Results with the patch

| Model | ON/× |
|---|---|
| 10C, 11C, 12C, 16C | `-8,8,8,8,8,8,8,8,8,8,` (unchanged) |
| 15C | `-8,8,8,8,8,8,8,8,8,8,` (was Error 9) |

- The ON/÷ display test produces the same segment sequence as before on the 11C
  and 15C.
- No other upstream model has a second R2D2, so nothing else changes.
- The memory-patched 15C variant used in Nonpareil-native, and a third-party 16C
  port, still show Error 9. That is correct: their modified ROMs no longer
  checksum to 0x001.
