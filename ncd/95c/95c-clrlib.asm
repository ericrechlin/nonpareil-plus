; HP-95C (reconstructed): copies of the partitions' leaf helpers pg_cache, pc_prev
; and pgl_dec (95c-prog.asm, bank 1 page 2), for CLEAR A-D (95c-clr.asm). GENERATED
; text, kept by hand: the bank 2 chip on page 2 (the printer, D34) hides bank 1 page 2
; while the overlay is on, so bank 2 code cannot call them there. Labels cl_*, cgc_*,
; cpp_*, cpl_*. If 95c-prog.asm changes these, change them here.

cl_cache:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	register -> c 10	; s := the lengths before this program
	0 -> a[w]
	decimal
	p <- 12
	if c[p] = 0
	  then go to cgc_s	; A
	register -> c 1
	a + c -> a[x]		; + LA
	register -> c 10
	p <- 12
	c - 1 -> c[p]
	if c[p] = 0
	  then go to cgc_s	; b
	register -> c 2
	a + c -> a[x]		; + Lb
	register -> c 10
	p <- 12
	c - 1 -> c[p]
	c - 1 -> c[p]
	if c[p] = 0
	  then go to cgc_s	; C
	register -> c 9
	a + c -> a[x]		; d: + LC
cgc_s:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	a exchange c[w]
	c -> data		; 0x30 := s
	a exchange c[w]
	0 -> s 3		; first the step-000 PC, then the last step's
; A[x] (BCD) -> C[x] the PC
cgc_cv:	0 -> c[w]
	if a[x] # 0
	  then go to cgc_c1
	go to cgc_cd
cgc_c1:	decimal
	a - 1 -> a[x]
	p <- 2
	load constant 6
	load constant 2
	load constant 15
	c -> register 11	; the PC of step 1
cgc_c2:	0 -> c[w]
	p <- 0
	load constant 7
	if a >= c[x]
	  then go to cgc_c3
	register -> c 11	; the rest r: byte 6 - r
	binary
cgc_c5:	a - 1 -> a[x]
	if n/c go to cgc_c6
	go to cgc_cd
cgc_c6:	c - 1 -> c[xs]
	if n/c go to cgc_c5
cgc_c3:	a - c -> a[x]		; - 7
	register -> c 11
	binary
	c - 1 -> c[x]		; the register after
	c -> register 11
	decimal
	go to cgc_c2
cgc_cd:	binary			; C[x] = the PC
	if 1 = s 3
	  then go to cgc_e
	c -> a[w]		; the step-000 PC to 0x3a C[5:3]; C[2:0] := 0
	shift left a[w]
	shift left a[w]
	shift left a[w]
	register -> c 10
	p <- 5
	0 -> c[wp]
	a + c -> c[w]
	c -> register 10
	register -> c 10	; e := s + this program's length
	p <- 12
	if c[p] = 0
	  then go to cgc_la
	c - 1 -> c[p]
	if c[p] = 0
	  then go to cgc_lb
	c - 1 -> c[p]
	if c[p] = 0
	  then go to cgc_lc
	register -> c 12
	go to cgc_l
cgc_la:	register -> c 1
	go to cgc_l
cgc_lb:	register -> c 2
	go to cgc_l
cgc_lc:	register -> c 9
cgc_l:	c -> a[w]
	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	data -> c		; s
	decimal
	a + c -> a[x]
	binary
	1 -> s 3
	go to cgc_cv
cgc_e:	c -> a[w]		; the last step's PC to 0x3a C[2:0]
	register -> c 10
	a exchange c[x]
	c -> register 10
	return

cl_prev:	binary
	c -> a[w]
	0 -> c[w]
	p <- 2
	load constant 6
	if a >= c[xs]
	  then go to cpp_6
	a exchange c[w]		; byte below 6: byte + 1
	c + 1 -> c[xs]
	return
cpp_6:	a exchange c[w]		; byte 6: byte 0 of the register before,
	0 -> c[xs]		;   unless this is step 1 (register 0x2f)
	c + 1 -> c[x]
	c -> a[w]
	0 -> c[w]
	p <- 1
	load constant 3
	if a >= c[x]
	  then go to cpp_0	; register 0x30: it was step 1
	a exchange c[w]
	return
cpp_0:	a exchange c[w]
	0 -> c[x]
	return

; this program's length +1 (cl_inc) or -1 (cl_dec), decimal. Block 3

cl_dec:	1 -> s 3
cl_rw:	register -> c 10
	p <- 12
	if c[p] = 0
	  then go to cpl_a
	c - 1 -> c[p]
	if c[p] = 0
	  then go to cpl_b
	c - 1 -> c[p]
	if c[p] = 0
	  then go to cpl_c
	register -> c 12	; d
	decimal
	if 1 = s 3
	  then go to cpl_dd
	c + 1 -> c[x]
	c -> register 12
	return
cpl_dd:	c - 1 -> c[x]
	c -> register 12
	return
cpl_a:	register -> c 1
	decimal
	if 1 = s 3
	  then go to cpl_da
	c + 1 -> c[x]
	c -> register 1
	return
cpl_da:	c - 1 -> c[x]
	c -> register 1
	return
cpl_b:	register -> c 2
	decimal
	if 1 = s 3
	  then go to cpl_db
	c + 1 -> c[x]
	c -> register 2
	return
cpl_db:	c - 1 -> c[x]
	c -> register 2
	return
cpl_c:	register -> c 9
	decimal
	if 1 = s 3
	  then go to cpl_dc
	c + 1 -> c[x]
	c -> register 9
	return
cpl_dc:	c - 1 -> c[x]
	c -> register 9
	return

