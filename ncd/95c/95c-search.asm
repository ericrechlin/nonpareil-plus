; HP-95C (reconstructed): the label search of GTO n, GSB n and JUMP X n, a
; register at a time (spec D24, D40). Bank 1, @2000-: reached from bank 0's
; op_gto (95c.asm) with a jsb to the bank toggle g_scn @6030, whose twin
; (bank 1 @6031) comes here. It returns through b_ret, so it calls nothing.
;
; In:  M1 [1:0] the label byte (0xf0 + n), [4:2] the step the search starts
;      from (the PC, shifted left two digits). A program's lengths and PCs are
;      those of the partitions (95c-prog.asm): register 0x3a C[5:3] the PC of
;      the program's step 000 (Z), C[2:0] the PC of its last step (E).
; Out: s3 = 1: the label's PC is in register 0x3d C[2:0] (the returns above
;      it are kept); s3 = 0: no such label, nothing changed. M1 as it came.
;
; The order is D4: from the step after the start to the last step (phase 1),
; then from step 001 back to the start (phase 2: nothing after the start
; matches, so it is the steps up to it). Phase 2 starts after Z.
; A PC is C[2] the byte (6 first in a register, down to 0) and C[1:0] the
; register (0x2f for step 1, down; step 000 of A is PC 0, taken as register
; 0x30 here). A register holds its bytes 6..0 as nibble pairs [1:0] .. [13:12].
;
; Working state while it scans:
;   M1 [1:0] r the register being read, [3:2] the label, [6:4] E (byte at
;      [6], register [5:4]); the call's M1 is kept in register 0x3b.
;   A the register's data, shifted right two digits a byte; P = 1.
;   C [1:0] the label, [13] the byte number k of the byte at A[1:0].
; A byte of the label's value or more is checked on (ge); the rest (the
; most) cost six words executed.

        go to mdisp			; @2000: the twin of g_math (bank 0 @1777), 95c-stat.asm
scan:   binary
        0 -> s 3			; phase 1
        m1 -> c
        c -> a[w]
        0 -> c[w]
        p <- 1
        load constant 3
        c -> data address		; block 3
        a exchange c[w]
        c -> register 11		; 0x3b := M1 (the label, the start)
        register -> c 10		; Z, E
        c -> a[w]
        shift right a[w]
        shift right a[w]
        shift right a[w]		; A[2:0] = Z
        a - c -> a[x]
        if a[x] # 0
          then go to sc1
        go to miss			; an empty program has no label
sc1:    c -> a[w]
        shift left a[w]
        shift left a[w]
        shift left a[w]
        shift left a[w]			; E at [6:4]
        a exchange c[w]
        m1 exchange c			; M1 := that; C := the call's M1
        c -> a[w]
        shift left a[w]
        shift left a[w]			; A[3:2] = the label
        m1 -> c
        p <- 3
        a exchange c[wp]
        m1 exchange c			; M1 := the working word (r = 0)
        register -> c 11
        shift right c[w]
        shift right c[w]		; C[2:0] = the start (T)
; ---- from the step after T: its register first (tinit); C[2:0] = T
tinit:  p <- 1
        if c[wp] # 0
          then go to ti1
        load constant 3			; step 000 of A (PC 0): register 0x30
ti1:    p <- 1
        c -> data address
        c -> a[w]			; A = T
        m1 -> c
        a exchange c[wp]
        m1 exchange c			; M1 [1:0] := the register
        if a[xs] # 0
          then go to ti2
        go to nr			; T is byte 0: the next register
ti2:
        0 -> c[w]
        p <- 2
        load constant 6
        p <- 13
        load constant 6
        a exchange c[w]
        a - c -> a[xs]			; A[2] = 6 - T.k bytes to leave, A[13] = 6
        m1 -> c
        shift right c[w]
        shift right c[w]
        p <- 1
        a + c -> a[wp]			; A[1:0] = the label
        data -> c
sk:     shift right c[w]
        shift right c[w]
        a - 1 -> a[s]
        a - 1 -> a[xs]
        if n/c go to sk			; 7 - T.k bytes left behind, k = T.k - 1
        a exchange c[w]			; A the data, C [13] k, [1:0] the label
        p <- 1
; ---- the bytes of the register, k down to 0
bl:     if a >= c[wp]
          then go to ge
bn:     shift right a[w]
        shift right a[w]
        c - 1 -> c[s]
        if n/c go to bl
        go to nr
; ---- the byte is the label or above it
ge:     a - c -> a[wp]
        if a[wp] # 0
          then go to bn
; a match at byte k of register r. It counts unless it is after E: in E's
; own register, below E's byte.
        c -> a[w]
        rotate left a
        rotate left a
        rotate left a			; A[2] = k
        m1 -> c				; C[1:0] = r
        a exchange c[xs]		; C[2:0] = the PC, C[6:4] = E
        c -> a[w]
        shift right a[w]
        shift right a[w]
        shift right a[w]
        shift right a[w]		; A[2:0] = E
        p <- 1
        a - c -> a[wp]
        if a[wp] # 0
          then go to acc		; not E's register
        a exchange c[xs]
        if a >= c[xs]
          then go to acx		; k >= E's byte
        go to pend
acx:    a exchange c[xs]
; ---- found: the PC to register 13, M1 as it came
acc:    c -> a[w]
        0 -> c[w]
        p <- 1
        load constant 3
        c -> data address
        register -> c 13
        a exchange c[x]
        c -> register 13
        register -> c 11
        m1 exchange c
        1 -> s 3
        delayed rom @17
        go to b_ret
; ---- the next register, unless this was E's
nr:     m1 -> c
        c -> a[w]
        shift right a[w]
        shift right a[w]
        shift right a[w]
        shift right a[w]		; A[1:0] = E's register
        p <- 1
        a - c -> a[wp]
        if a[wp] # 0
          then go to nr1
        go to pend
nr1:    c - 1 -> c[wp]
        c -> data address
        m1 exchange c			; M1 [1:0] := r - 1
        data -> c
        c -> a[w]
        m1 -> c
        shift right c[w]
        shift right c[w]		; C[1:0] = the label
        p <- 13
        load constant 6
        p <- 1
        go to bl
; ---- the end of a phase: phase 1 goes on from step 001 (after Z)
pend:   if 1 = s 3
          then go to miss
        1 -> s 3
        0 -> c[w]
        p <- 1
        load constant 3
        c -> data address
        register -> c 10
        shift right c[w]
        shift right c[w]
        shift right c[w]		; C[2:0] = Z
        go to tinit
miss:   0 -> c[w]
        p <- 1
        load constant 3
        c -> data address
        register -> c 11
        m1 exchange c			; M1 as it came
        0 -> s 3
        delayed rom @17
        go to b_ret
