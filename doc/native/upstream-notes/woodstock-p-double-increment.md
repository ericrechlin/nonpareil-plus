# HP-34C cannot reach labels in half its low program registers (note for upstream Nonpareil)

For Eric Smith's Nonpareil. Draft only; not sent.

## Symptom

On the HP-34C, GTO/GSB to a label fails with **Error 4** when the label sits in steps 106-112, 120-126,
134-140, 148-154, 162-168, 176-182, 190-196 or 204-210. Labels in the other 7-step blocks are found. HP's
own application books put labels there, for example the Surveying book's Curve Solutions (LBL 0 at step
152). This is upstream's `src/proc_woodstock.c` as of cb0ac783 (October 2024, the current GitHub master).

## Where it comes from

`op_test_p_eq_0_after_double_inc()` approximates something the real Woodstock/Spice CPU does with the
`p` register. When `if p # 0` immediately follows two `p + 1 -> p`, and only at the known label-search
addresses (@06102 19C/29C, @06132 67/97, @05217 34C bank 1), it treats p = 1 as well as p = 0 as "equal
to 0". In the emulator, p counts 0-13 and wraps 13 -> 0. A byte scan that walks the odd digits 1, 3, ..., 13
therefore reaches 0 and then 1 on the double increment. On the hardware that loop ends, and the hack
makes it end with p = 1.

The 19C/29C and 67/97 label searches do not care what p is when the loop ends. Their "advance to next word"
code reloads p first (`p <- 0` at 29C L6141, `p <- 1` at 67/97 L6171).

The 34C does care. Its label search (bank 1 @05154-@05226) ends the scan and immediately tests `c[p]` to
step the register address down. A low digit of 0 (address 0x10) means "decrement twice", which skips
register 0x0f: the 34C's program memory runs 0x1e-0x10, then 0x0e-0x00, and 0x0f is a data register.

```
L15215: p + 1 -> p
        p + 1 -> p
        if p # 0              ; @05217: the hack's call site
          then go to L15164
        0 -> c[xs]
        c + 1 -> c[xs]        ; byte number = 1
        if c[p] # 0           ; @05223: meant to test the address's low digit
          then go to L15226
        c - 1 -> c[x]         ; address x0: skip the x f register
L15226: c - 1 -> c[x]
```

With p = 1, `c[p]` is the address's high digit. Above 0x10 that digit is 1, so the search steps down by
one, which happens to be right. At 0x10 it steps to 0x0f, which it should skip. Below 0x10 the high digit
is 0, so it always steps by two: 0x0f, 0x0d, 0x0b ... 0x01. The even registers are never read. An
instrumented run shows p = 1 at @05223 every time, and the RAM trace shows the reads 0x11, 0x10, 0x0f, 0x0d
when the label is in 0x0e.

SST, insert/delete and the program display use other routines, which skip 0x0f correctly. So the steps are
stored and shown correctly, and only the label search misses them.

## Fix applied in Nonpareil-native

The change is scoped to the 34C call site, so the other two behave exactly as before:

```diff
   // test p after double increment
   act_reg->carry = (act_reg->p != 0) && (act_reg->p != 1);
+  if ((act_reg->prev_pc == 05217) && (act_reg->p == 1))
+    act_reg->p = 0;
   return true;
```

HP's 34C programs need labels in those registers. So on the hardware, the `c[p]` test after this loop sees
the low digit, which is what p = 0 gives.

## Is a general model of the timing the better fix?

Probably yes, but it needs hardware evidence that we don't have. What the three sites show:
- At 19C/29C @06102 and 67/97 @06132, the loop must end when the emulator's p is 0 or 1. That is why the
  hack exists.
- At 34C @05217, after it ends, the next `c[p]` must act on digit 0.

A model in which the counter "wraps" to 0 and stays there for the rest of the increment pair satisfies all
three. A model in which the test only sees the value after the first increment does not: it ends with
p = 1, which is today's 34C bug. A plain 4-bit counter (13 -> 14 -> 15) does not work either, because p = 14
or 15 selects no digit, and the 34C's upper registers would then be skipped too. Choosing between candidate
models needs the ACT/Spice CPU documentation or a hardware trace. Until then the per-site behaviour is the
safe choice.

## The other call sites have no latent failure today

Nonpareil-native's test `np-program-loader-test --label-search` (CTest `program-loader-label-search`) puts
a label in every 7-step block of program memory and checks that GSB/A finds it:
- 34C: 30/30 blocks after the fix; 22/30 before it, missing exactly steps 108, 122, 136, 150, 164, 178, 192
  and 206.
- 29C: 14/14; 19C: 14/14, before and after.
- The 67 and 97 are card models, which the program loader does not support. Their code was checked by reading
  it instead: after the loop, L6171 reloads p.

No other code path reaches the hack: it prints "unexpected test P equal 0 after double increment" for any
other address, and no such message appears in the full test suite.
