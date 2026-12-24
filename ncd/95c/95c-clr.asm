; Parts from 6797.asm (ncd/67-97), Copyright 2007, 2008, 2022 Eric Smith <spacewar@gmail.com>
; HP-95C (reconstructed): CLEAR A-D (OH PDF 113-114, 129).
; ROM bank 2, block @17 (@7400-). In PRGM mode g CLEAR A, b, C or d clears
; that program (its steps go, the programs after it move down) and puts
; the pointer at its marker. In RUN it only cancels the g (kd_clr).
;
; Entered through bank 1's @6030 (bank2 on), with C[1:0] = 14-17 (CLEAR A-D); it returns through b2_exit to bank 1's return. The
; pointer's program becomes P, and its last step is deleted until it is
; the marker: each pass is pg_del's (95c-prog.asm: the length, the cached
; last step) and the 97's delete of one step (del, @5717; copied here as
; cl_del1, which the shared include does not let us call: it goes on to
; the 97's display). The returns are forgotten, as at any GTO from the
; keyboard. B is the 97's, kept in M1 as `del` keeps it; C and A are free.
; The Woodstock's return stack has two levels: the gate is one, so every
; call here is a leaf.

	.org @7400

cl_s3:	0 -> c[w]		; block 3 selected
	p <- 1
	load constant 3
	c -> data address
	return

pg_clr:	binary
	p <- 0			; C[1:0] = 14-17: the program (0-3)
	c - 1 -> c[p]
	c - 1 -> c[p]
	c - 1 -> c[p]
	c - 1 -> c[p]
	0 -> a[w]
	c -> a[p]		; A[0] = P
	b exchange c[w]		; C = the caller's B
	m1 exchange c		; M1 = the caller's B
	jsb cl_s3
	register -> c 10	; 0x3a: C[12] := P
	p <- 12
	0 -> c[p]
cl_p:	p <- 0
	if a[p] # 0
	  then go to cl_p1
	go to cl_p9
cl_p1:	a - 1 -> a[p]
	p <- 12
	c + 1 -> c[p]
	p <- 0
	go to cl_p
cl_p9:	c -> register 10
	delayed rom @15
	jsb cl_cache		; its step 000 and last step
	register -> c 10
	c -> register 13	; the pointer to its last step (C[2:0])

cl_lp:	jsb cl_s3
	register -> c 13
	c -> a[w]		; A[x] = the pointer
	register -> c 10
	shift right c[w]
	shift right c[w]
	shift right c[w]	; C[x] = its step 000
	a - c -> c[x]
	if c[x] = 0
	  then go to cl_done	; at the marker
	delayed rom @15
	jsb cl_dec		; the length - 1
	register -> c 10
	delayed rom @15
	jsb cl_prev
	c -> register 10	; the cached last step
	register -> c 13
	if c[xs] # 0            ; flash once per seven deleted steps (one RAM word)
          then go to cl_delete
        jsb cl_flash
        register -> c 13
cl_delete: jsb cl_del1          ; the step goes
	jsb cl_s3		; (the delete left the data address on a program register)
	register -> c 13
	delayed rom @15
	jsb cl_prev
	c -> register 13	; the pointer back one
	go to cl_lp

cl_done: jsb cl_s3
	register -> c 10
	shift right c[w]
	shift right c[w]
	shift right c[w]
	0 -> c[ms]		; the marker's PC, no returns
	c -> register 13
	m1 -> c
	b exchange c[w]		; B = the caller's
	0 -> c[w]
	delayed rom @14
	go to b2_exit

; delete the step at the PC in C[x]: the 97's del (@5717), the steps after
; it move down one. Uses A, B, C, P; a leaf.
cl_del1: p <- 1
cl_d0:	p - 1 -> p
	p - 1 -> p
	c - 1 -> c[xs]
	if n/c go to cl_d0
	c -> a[w]
	c -> data address
	data -> c
	a exchange c[w]
	shift left a[wp]
	shift left a[wp]
	p <- 1
	c -> a[wp]
	go to cl_d2
cl_d1:	c -> data address
	b exchange c[wp]
	data -> c
	a exchange c[wp]
	rotate left a		; rotate A left 12 digits
	rotate left a
	rotate left a
	rotate left a
	rotate left a
	rotate left a
	rotate left a
	rotate left a
	rotate left a
	rotate left a
	rotate left a
	rotate left a
	c -> data address
	b -> c[wp]
	a exchange c[w]
	c -> data
	b -> c[w]
cl_d2:	c - 1 -> c[wp]
	if c[p] # 0
	  then go to cl_d1
	a exchange c[w]
	c -> data address
	shift right c[w]
	shift right c[w]
	c -> data
	return

; OH p. 110: a long CLEAR blinks zeros. Blank the sign cell, and leave
; the display off while A and B are reused for memory compaction.
cl_flash: 0 -> c[w]
        p <- 2
        load constant 15
        c -> a[w]
        0 -> b[w]
        display off
        display toggle
        0 -> c[w]
        p <- 1
        load constant 12
cl_lit: c - 1 -> c[x]
        if n/c go to cl_lit
        display off
        return
