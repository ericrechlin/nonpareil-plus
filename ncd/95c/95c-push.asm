; HP-95C (reconstructed): a subroutine call pushes a return.
; Bank 1, block @06. Called by the user-key calls (pgx, 95c-prog.asm) and,
; through g_psh, by GSB n (95c.asm, op_gto).
;
; The PC register (block 3 selected): its PC is pushed, with this program
; in its register digit (+ 4 x program; pg_pop, 95c-run.asm, takes it out),
; and its PC field is left 000. Three returns pending already: SEE 3 (OH
; PDF 175 / p. 171). Uses A, C, P. Leaf.
pg_push_frame: register -> c 13
	c -> a[w]		; three pending (C[11:9] # 0)?
	p <- 8
	0 -> c[wp]
	if c[w] # 0
	  then go to pgp_s3
	register -> c 10
	p <- 12
pgp_1:	if c[p] = 0
	  then go to pgp_2
	c - 1 -> c[p]
	p <- 1
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
	p <- 12
	go to pgp_1
; SST of a call executes through its matching return, including nested
; calls (OH p. 172). s1 stays set through this run. The otherwise unused
; F1 digit in the status register counts only calls made during this SST.
pgp_2:  if 0 = s 1
          then go to pgp_shift
        register -> c 14
        p <- 2
        if 1 = s 2
          then go to pgp_depth
        0 -> c[p]
        1 -> s 2
pgp_depth: c + 1 -> c[p]
        c -> register 14
pgp_shift: shift left a[w]
	shift left a[w]
	shift left a[w]
	a exchange c[w]
	c -> register 13
	return
pgp_s3:	0 -> c[w]		; (L1172)
	p <- 9
	load constant 3
	c -> register 11
	delayed rom @02
	go to see_x


; C (block 3 selected) is the PC register, popped: write it back without
; the calling program, which becomes this program (0x3a C[12]). Leaf.
pg_pop_frame:	c -> a[w]
	0 -> c[w]
	p <- 1
	load constant 3
	p <- 1
pp_1:	if a >= c[p]
	  then go to pp_2	; the register digit >= 3: 4 x program left
	0 -> c[x]		; C[12] = the program
	a exchange c[w]
	c -> register 13
	register -> c 10
	p <- 12
	0 -> c[p]
	a + c -> c[w]
	c -> register 10
        if 0 = s 1
          then go to pop_done
        if 0 = s 2
          then go to pop_done
        register -> c 14
        p <- 2
        c - 1 -> c[p]
        c -> register 14
        if c[p] # 0
          then go to pop_done
        0 -> s 2                ; the caller's next instruction waits for SST
pop_done: return
pp_2:	a - 1 -> a[p]
	a - 1 -> a[p]
	a - 1 -> a[p]
	a - 1 -> a[p]
	p <- 12
	c + 1 -> c[p]
	p <- 1
	go to pp_1
