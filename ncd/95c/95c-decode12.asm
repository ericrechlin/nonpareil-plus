; HP-95C (reconstructed) key decoder, part 5: bank 1 block @12, after the key
; table (95c-keys.asm): STO ., RCL . and JUMP. See 95c-decode.asm.

; STO . and RCL .: d 0-4 one run, d = 5 one byte, d 6-9 cancel
kd_stod:			; (kd_dot is jumped to, not called: the
kd_rcld:			;   return stack has only two levels)
kd_dot:	delayed rom @17
	jsb kd_digit		; A = 0x1d, C = 0
	p <- 0
	load constant 10
	p <- 0
	a + c -> c[p]		; d + 10: carry if d >= 6
	if n/c go to kd_dot1
	delayed rom @13
	go to kd_cancel
kd_dot1:	0 -> c[w]
	p <- 0
	load constant 11
	p <- 0
	a + c -> c[p]		; d + 11: carry if d = 5
	if n/c go to kd_dot2
	0 -> c[w]		; d = 5: STO .5 0xfe (state 9: s4 s8),
	p <- 1			;   RCL .5 0xff (state 10: s6 s8)
	load constant 15
	load constant 14
	if 1 = s 4
	  then go to t_emit
	p <- 0
	load constant 15
	delayed rom @13
	go to kd_emit
kd_dot2:	0 -> c[w]		; d 0-4: STO . + 0x8a, RCL . + 0x6a
	p <- 1
	load constant 6
	if 0 = s 4
	  then go to kd_dot3
	p <- 1
	load constant 8
kd_dot3:	p <- 0
	load constant 10
	delayed rom @17
	go to kd_add

; JUMP X n (states 18-21): X = s4 + 2 s7; k = X - (this program) mod 4
; (jx_rel, 95c-prog.asm, turns the letter into k).
; k = 0 is GTO n; k = 1-3 is byte number (k-1)*10 + n counted from 0xaa in
; runs of six (0x?a-0x?f).
kd_jumpx:	delayed rom @17
	jsb kd_digit		; A = 0x1d, C = 0
	delayed rom @11
	jsb jx_rel		; s4, s7 := k
	0 -> c[w]		; (jx_rel used C)
	if 1 = s 4
	  then go to kd_jx1
	if 1 = s 7
	  then go to kd_jx2
	p <- 1			; k = 0: GTO n, + 0xc0
	load constant 12
	delayed rom @17
	go to kd_add
kd_jx1:	p <- 1			; A = d
	a - 1 -> a[p]
	if 1 = s 7
	  then go to kd_jx3
	go to kd_jxb		; k = 1: d
kd_jx2:	p <- 1
	a - 1 -> a[p]
	p <- 0			; k = 2: d + 10
	load constant 10
	go to kd_jxa
kd_jx3:	p <- 1			; k = 3: d + 20
	load constant 1
	load constant 4
kd_jxa:	a + c -> c[x]
	c -> a[x]
kd_jxb:	0 -> c[w]		; C = 0xaa, then count A steps
	p <- 1
	load constant 10
	load constant 10
kd_jxl:	a - 1 -> a[x]
	if n/c go to kd_jxs
	delayed rom @13
	go to kd_emit
kd_jxs:	c + 1 -> c[x]
	p <- 0
	if c[p] # 0
	  then go to kd_jxl
	load constant 10	; 0x?0: on to the next run, 0x?a
	go to kd_jxl

t_emit:	delayed rom @13
	go to kd_emit
