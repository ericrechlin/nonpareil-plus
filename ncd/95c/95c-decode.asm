; HP-95C (reconstructed) key decoder. It replaces the
; 97's decoder: a key and the pending prefix give a step byte
; (ncd/95c/95c-steps.tsv), which goes to the 97's execute-or-insert path at
; L1554, or a prefix to wait on, or a keyboard action (SST, BST, DELETE,
; PRINT and CLEAR A-D). Bank 1: block @13 (@5400-@5735, the 97's card
; reader space) and, for the operand states, block @16 (@7040-@7177).
;
; Entry kd95 (from L15773, the 97's decoder entry): C is the PICK keycode
; register, P is 1. The key's slot (block @12, 95c-keys.asm) loads C with the
; key's data (tools/gen_95c_tables.py):
;   C[5:4] its step byte alone, C[3:2] after f, C[1:0] after g;
;   C[8], C[7], C[6] (alone, f, g): 1 if that byte is a special action;
;   C[9] its class as an operand: 1 a digit (its byte is 0x1d), 2 '.',
;        3 '+', 4 '-', 5 'x', 6 '/', 7 I, 8 Sigma+, 9-12 A b C d.
;
; The pending prefix is a state number 0-22 in s4 (1), s6 (2), s7 (4), s8 (8)
; and s10 (16), with s13 set while one is pending, as the 97 keeps its
; prefixes: clear_misc_flags clears them when an operation completes, and
; the PRGM-mode display path keeps them while s13 is set (L0527).
;   0 none   1 f    2 g    3 STO   4 RCL  5 STO+  6 STO-  7 STOx  8 STO/
;   9 STO.  10 RCL. 11 FIX 12 SCI 13 ENG 14 GTO 15 GSB 16 LBL 17 JUMP
;  18-21 JUMP A b C d (the letter chosen)  22 GTO . (keyboard positioning)
; A key that means nothing in the pending state cancels the prefix and is not
; used (spec D12).
;
; An operand step is the key's own byte (a digit: 0x1d) plus a constant
; (95c-steps.tsv: each family is at most two runs): STO 0x80, RCL 0x60,
; STO+ 0xb0, STO- 0x90, STOx 0xd0, STO/ 0x70, GTO 0xc0, GSB 0xa0, LBL 0xe0,
; FIX 0x50, SCI 0x5a or (d >= 6) 0x42, ENG 0x7a or 0xe4, STO. 0x8a or (d = 5)
; 0xfe, RCL. 0x6a or 0xff. JUMP counts from 0xaa (D23).

	.org @5400		; the state table: offset = state
	go to kd_s0
	go to kd_s1
	go to kd_s2
	go to b_sto
	go to b_rcl
	go to b_stoar		; STO+
	go to b_stoar		; STO-
	go to b_stoar		; STOx
	go to b_stoar		; STO/
	go to b_stod
	go to b_rcld
	go to b_fix
	go to b_sci
	go to b_eng
	go to b_gto
	go to b_gsb
	go to b_lbl
	go to b_jump
	go to b_jumpx		; JUMP A
	go to b_jumpx		; JUMP b
	go to b_jumpx		; JUMP C
	go to b_jumpx		; JUMP d
	go to b_gto		; GTO . (state 22: the GTO operands, but kd_gto does not insert in PRGM mode)

; entry: the PICK keycode register holds the key's hardware keycode in
; C[2:1], and the template makes it the key's handbook keycode: it is the
; offset of the key's slot (block @12)
kd95:	c -> a[w]
	delayed rom @06
	jsb break_clear
	binary
	p <- 5
	delayed rom @12
	a -> rom address

; the key's data is in C: dispatch on the state (A[2:1] = state)
kd_got:	0 -> a[w]
	p <- 1
	if 0 = s 4
	  then go to kd_g1
	a + 1 -> a[p]
kd_g1:	if 0 = s 6
	  then go to kd_g2
	a + 1 -> a[p]
	a + 1 -> a[p]
kd_g2:	if 0 = s 7
	  then go to kd_g3
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
kd_g3:	if 0 = s 8
	  then go to kd_g4
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
	a + 1 -> a[p]
kd_g4:	if 0 = s 10
	  then go to kd_g5
	p <- 2
	a + 1 -> a[p]
kd_g5:	a -> rom address	; block @13, offset = state

; states 0, 1, 2: the key alone, after f, after g
kd_s0:	p <- 8
	if c[p] # 0
	  then go to kd_s0a
	0 -> s 3		; the 97's rule: a digit or . is not printed as
	p <- 9			;   it is keyed (s3; L14346, L14365)
	c - 1 -> c[p]
	if c[p] = 0
	  then go to kd_s0d	; class 1: a digit
	c - 1 -> c[p]
	if c[p] # 0
	  then go to kd_s0e	; not class 2 (.)
kd_s0d:	1 -> s 3
kd_s0e:	jsb kd_take54
	go to kd_emits
kd_s0a:	jsb kd_take54
	go to kd_act
kd_s1:	p <- 7
	if c[p] # 0
	  then go to kd_s1a
	jsb kd_take32
	go to kd_emit
kd_s1a:	jsb kd_take32
	go to kd_act
kd_s2:	p <- 6
	if c[p] # 0
	  then go to kd_s2a
	jsb kd_take10
	go to kd_emit
kd_s2a:	jsb kd_take10
	go to kd_act

; C[1:0] := C[5:4], C[3:2] or C[1:0]; everything else 0
kd_take54:
	shift right c[w]
	shift right c[w]
kd_take32:
	shift right c[w]
	shift right c[w]
kd_take10:
	0 -> c[m]
	0 -> c[xs]
	0 -> c[s]
	return

; a special action: C[1:0] is its number
kd_act:	c -> a[w]
	shift left a[w]
	p <- 2
	a + 1 -> a[p]
	a + 1 -> a[p]
	delayed rom @17
	a -> rom address	; block @17, offset 0x20 + action

kd_pfx:	1 -> s 13
kd_wait: 0 -> c[w]		; back to the key wait, as the 97's
	delayed rom @00		;   prefixes do (L14274)
	go to L0142

kd_cancel:
	jsb kd_zs
	0 -> s 13
	go to kd_wait

kd_zs:	0 -> s 4		; clear the state
	0 -> s 6
	0 -> s 7
	0 -> s 8
	0 -> s 10
	return

; ---- a step: C[1:0] is its byte, the rest 0
kd_emit:	jsb kd_zs
	0 -> s 13
	0 -> s 3
kd_emit3:
	delayed rom @03		; execute it, or insert it in PRGM mode
	go to L1554
kd_emits:			; (s3 already set)
	jsb kd_zs
	0 -> s 13
	go to kd_emit3

; bridges to the operand states in block @17
b_sto:	delayed rom @17
	go to kd_sto
b_rcl:	delayed rom @17
	go to kd_rcl
b_stoar:	delayed rom @17
	go to kd_stoar
b_stod:	delayed rom @12
	go to kd_stod
b_rcld:	delayed rom @12
	go to kd_rcld
b_fix:	delayed rom @17
	go to kd_fix
b_sci:	delayed rom @17
	go to kd_sci
b_eng:	delayed rom @17
	go to kd_eng
b_gto:	delayed rom @17
	go to kd_gto
b_gsb:	delayed rom @17
	go to kd_gsb
b_lbl:	delayed rom @17
	go to kd_lbl
b_jump:	delayed rom @17
	go to kd_jump
b_jumpx:	delayed rom @12
	go to kd_jumpx
