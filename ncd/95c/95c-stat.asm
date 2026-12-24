; Parts from 6797.asm (ncd/67-97), Copyright 2007, 2008, 2022 Eric Smith <spacewar@gmail.com>
; HP-95C (reconstructed): L.R., y-hat, %Sigma and CLEAR Sigma, in bank 1 block
; @05 (spec D41-D44). H.MS- is bank 0's (op_hms_minus).
;
; Reached from the 97's execute dispatch (table @7060 and cl_sig) through the
; stub @7000 (bank 0), the bank toggle g_math @1777 and its twin, bank 1 @2000
; (a go to mdisp, in 95c-search.asm's block). Entered with a go to: no return
; level is used, so a routine here may call two levels deep, as the 97's do.
; The ops end with a go to into page 0 (op_done, L0076), which puts the bank
; bit back to 0 (a jump below @2000 leaves bank 1: 95c-dsp.asm).
;
; The shared math package (6797math.asm, bank 0 page 1) cannot be called from
; bank 1, whose own page 1 is these words. So mul, div, add and the normalize
; they end with are COPIED here (m_mul, m_div, m_add, m_norm), word for word,
; with the one change that the normalize's patch (L4015) is inline. The shared
; file stays the source; tests/hp95c.c compares the copies with the originals.
;
; The statistics registers are block 3 (0x30) registers 3-8 (spec D33: R.k = 0x33 + k):
; 3 n (R.0), 4 Sigma x, 5 Sigma x^2, 6 Sigma y, 7 Sigma y^2, 8 Sigma xy (the 97's
; Sigma+, 95c.asm op_sigma_plus). Scratch: block 3 registers 0 (as data, after s_b3) and 11.
;
; Entry: C = x (B too), A[2:0] = the opcode << 4 (L6046), decimal mode.

; ---- the dispatch (block @04): A[2] = 4 or 5, A[1] the opcode's low digit
mdisp:  binary
        0 -> c[w]
        p <- 2
        load constant 5
        p <- 2
        if a >= c[xs]
          then go to md_cl		; 0x5f CLEAR Sigma
        0 -> c[w]
        p <- 1
        load constant 12
        p <- 1
        if a >= c[p]
          then go to md_yh		; 0x4c y-hat
        0 -> c[w]
        p <- 1
        load constant 6
        p <- 1
        if a >= c[p]
          then go to md_lr		; 0x46 L.R.
        delayed rom @05			; 0x45 %Sigma
        go to s_pc
md_cl:  delayed rom @05
        go to s_cl
md_yh:  delayed rom @05
        go to s_yh
md_lr:  delayed rom @05
        go to s_lr

        .fillnop @2400			; block @05

; ---- selects block 3 (the statistics registers, scratch). Leaf.
s_b3:   0 -> c[w]
        p <- 1
        load constant 3
        c -> data address
        return

; ---- CLEAR Sigma (0x5f): registers 3-8 (R.0-R.5) to zero, the rest as it was. The stack
; and lift are unchanged (L0076, as CLEAR STACK).
s_cl:   jsb s_b3
        0 -> c[w]
        c -> register 3
        c -> register 4
        c -> register 5
        c -> register 6
        c -> register 7
        c -> register 8
        delayed rom @00
        go to L0076

; ---- %Sigma (0x45): x := 100 x / Sigma x (R.1); the rest of the stack stays,
; x goes to LAST x. SEE 5 when Sigma x = 0 (OH PDF 94; the error list, PDF 188).
s_pc:   b -> c[w]
        m2 exchange c			; LAST x := x
        jsb s_b3
        register -> c 4
        if c[m] # 0
          then go to pc_1
        go to s_err
pc_1:   c -> register 11
        m2 -> c
        c -> a[w]
        0 -> c[w]
        p <- 12
        load constant 1
        p <- 0
        load constant 2			; 1.0 E 2
        decimal
        jsb m_mul			; C = 100 x
        c -> a[w]
        register -> c 11
        jsb m_div			; / Sigma x
        go to s_done

s_err:  m2 -> c			; restore input X on acknowledgment of SEE 5 (OH p. 42)
        delayed rom @02
        go to err0
s_done: delayed rom @00
        go to op_done

; ---- L.R. (0x46) and y-hat (0x4c), in the HP-91's order (its ROM, L4246-
; L4071, traced at its mul, div and add): each step rounds to ten digits, as
; the copies below do. With
;   D' = Sx Sx / n - Sx2   (minus the D of the book's formulas; 0 is SEE 5)
;   B' = Sx Sy / n - Sxy
;   N  = (Sxy Sx / Sy - Sx2) Sy / n, or Sxy Sx / n when Sy = 0 (the 91 skips
;        the division, the subtraction and the multiplication then)
; L.R. is Y := B = B' / D', X := A = N / D' (Z and T stay), and y-hat is
; X := (N + B' x) / D' in one division, not A + B x. Both save the input x in
; LAST x (OH Appendix C). n = 0 is SEE 5 before any division (m_div does not
; check its divisor). The book prints these results on p. 96-98 (spec D41).
; s10 marks y-hat (s5 is not free: the ACT sets it).
s_yh:   1 -> s 10
        go to s_ab
s_lr:   0 -> s 10
s_ab:   b -> c[w]
        m2 exchange c			; LAST x := x
        decimal
        jsb s_b3
        register -> c 3			; n = 0 is SEE 5 whatever the sums are
        if c[m] # 0
          then go to ab_0
        go to s_err
ab_0:   register -> c 4			; D' = Sx Sx / n - Sx2
        c -> a[w]
        jsb m_mul
        c -> a[w]
        register -> c 3
        jsb m_div
        c -> a[w]
        register -> c 5
        0 - c - 1 -> c[s]
        jsb m_add_n
        if c[m] # 0
          then go to ab_1
        go to s_err
ab_1:   m1 exchange c			; M1 = D'
        register -> c 4			; B' = Sx Sy / n - Sxy
        c -> a[w]
        register -> c 6
        jsb m_mul
        c -> a[w]
        register -> c 3
        jsb m_div
        c -> a[w]
        register -> c 8
        0 - c - 1 -> c[s]
        jsb m_add_n
        c -> a[w]			; A = B'
        if 1 = s 10
          then go to ab_y
        m1 -> c
        jsb m_div			; L.R.: B = B' / D'
        go to ab_2
ab_y:   m2 -> c
        jsb m_mul			; y-hat: B' x
ab_2:   c -> register 11		; scratch 11 = B (L.R.) or B' x (y-hat)
        register -> c 8			; N
        c -> a[w]
        register -> c 4
        jsb m_mul			; Sxy Sx
        c -> a[w]
        register -> c 6
        if c[m] = 0
          then go to ab_3		; Sy = 0
        jsb m_div
        c -> a[w]
        register -> c 5
        0 - c - 1 -> c[s]
        jsb m_add_n
        c -> a[w]
        register -> c 6
        jsb m_mul
        c -> a[w]
ab_3:   register -> c 3
        jsb m_div			; C = N
        c -> a[w]
        if 1 = s 10
          then go to ab_yh
        m1 -> c
        jsb m_div			; A = N / D'
        m1 exchange c			; L.R.: Y := B, X := A
        register -> c 11
        stack -> a
        c -> stack
        m1 -> c
        go to s_done
ab_yh:  register -> c 11		; y-hat: (N + B' x) / D'
        jsb m_add_n
        c -> a[w]
        m1 -> c
        jsb m_div
        go to s_done

; ---- copies of 6797math.asm's mul (S3033-S3104 as mul), div (S3120, S3122-
; L3153 as m_div) and add with normalize (add-S3253's S3235), word for word
; but for labels and the normalize patch (L4015) being inline. m_add_n is the
; 97's addax. Calls: two deep at most (m_mul, m_div, m_add_n each call one leaf).
m_mul:  0 -> b[w]
        a exchange b[m]
        jsb m_s47
        jsb m_s104
m_n35:  p <- 12			; the 97's S3035
        0 -> b[w]
        a -> b[x]
        a + b -> a[wp]
        if n/c go to m_n44
        c + 1 -> c[x]
        a + 1 -> a[p]
m_n44:  a exchange c[m]
        c -> a[w]
        return

m_s47:  a + c -> c[x]
        p <- 3
        a - c -> c[s]
        if n/c go to m_n54
        0 - c -> c[s]
m_n54:  0 -> a[w]
        go to m_mpy100

m_mpy90: a + b -> a[w]
m_mpy100: c - 1 -> c[p]
        if n/c go to m_mpy90
        if p = 12
          then go to m_n72
        p + 1 -> p
        shift right a[w]
        go to m_mpy100

m_n70:  c + 1 -> c[x]
        shift right a[w]
m_n72:  return

m_s104: if a[s] # 0
          then go to m_n70
        return

m_div:  jsb m_s122
        go to m_n35

m_s122: 0 -> b[w]
        b exchange c[m]
        a - c -> c[s]
        if n/c go to m_n127
        0 - c -> c[s]
m_n127: a - c -> c[x]
        0 -> a[x]
        0 -> a[s]
        0 -> c[m]
        p <- 12
        go to m_div140

m_div130: c + 1 -> c[p]
m_div140: a - b -> a[w]
        if n/c go to m_div130
        a + b -> a[w]
        p - 1 -> p
        if p # 2
          then go to m_n153
        a + 1 -> a[ms]
        b exchange c[x]
        0 -> c[x]
        go to m_n151

m_n150: a - 1 -> a[ms]
m_n151: if a >= b[w]
          then go to m_n150
m_n153: shift left a[w]
        if p # 13
          then go to m_div140
        0 -> a[w]
        a exchange c[w]
        a exchange c[s]
        b exchange c[x]
        go to m_norm

m_add_n: jsb m_add
        go to m_n35

m_add:  p <- 12
        0 -> b[w]
        a + 1 -> a[xs]
        a + 1 -> a[xs]
        c + 1 -> c[xs]
        c + 1 -> c[xs]
        if a >= c[x]
          then go to m_add4
        a exchange c[w]
m_add4: a exchange c[m]
        if c[m] = 0
          then go to m_add5
        a exchange c[w]
m_add5: b exchange c[m]
m_add6: if a >= c[x]
          then go to m_add1
        shift right b[w]
        a + 1 -> a[x]
        if b[w] = 0
          then go to m_add1
        go to m_add6

m_add1: c - 1 -> c[xs]
        c - 1 -> c[xs]
        0 -> a[x]
        a - c -> a[s]
        if a[s] # 0
          then go to m_add13
        a + b -> a[w]
        if n/c go to m_s104
m_add13: if a >= b[m]
          then go to m_add14
        0 - c - 1 -> c[s]
        a exchange b[w]
m_add14: a - b -> a[w]

m_norm: p <- 12			; the 97's S3235
        if a[wp] # 0
          then go to m_n244
        0 -> c[x]
m_n241: return

m_n244: if a[p] # 0
          then go to m_n241
        shift left a[wp]
        binary			; the patch (L4015): a[s] is counted in binary
        a + 1 -> a[s]
        decimal
        c - 1 -> c[x]
        nop			; (a go to after arithmetic is a carry test)
        go to m_n244
