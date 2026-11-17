; HP-95C (reconstructed) key decoder, part 2: the operand states' class
; tables, bank 1 block @16 (@7040-@7177). See 95c-decode.asm. kd_t jumps here
; with A[2:1] = 0x20 + 16 * table + class (STO 0, RCL 1, GTO 2, GSB 3,
; JUMP 4); C is the key's data with C[9] cleared.

	.org @7040		; STO
	go to c_cancel		; 0 not an operand
	go to c_ston		; 1 digit: STO n
	go to c_set9		; 2 .: STO . (state 9)
	go to c_set5		; 3 +: STO+ (state 5)
	go to c_set6		; 4 -
	go to c_set7		; 5 x
	go to c_set8		; 6 /
	go to c_stoi		; 7 I: STO I
	go to c_cancel		; 8 Sigma+
	go to c_cancel		; 9 A
	go to c_cancel		; 10 b
	go to c_cancel		; 11 C
	go to c_cancel		; 12 d

	.fillnop @7060		; RCL
	go to c_cancel
	go to c_rcln		; 1 digit: RCL n
	go to c_set10		; 2 .: RCL . (state 10)
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_rcli		; 7 I: RCL I (the I step, D22)
	go to c_rcls		; 8 Sigma+: RCL Sigma+
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel

	.fillnop @7100		; GTO
	go to c_cancel
	go to c_gton		; 1 digit: GTO n
	go to c_set22		; 2 .: GTO . (state 22)
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_gtoa		; 9 A: GTO A
	go to c_gtob
	go to c_gtoc
	go to c_gtod

	.fillnop @7120		; GSB
	go to c_cancel
	go to c_gsbn		; 1 digit: GSB n
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_gsbx		; 9-12 A-d: the user-key call, as the key alone
	go to c_gsbx
	go to c_gsbx
	go to c_gsbx

	.fillnop @7140		; JUMP
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_cancel
	go to c_set18		; 9 A: JUMP A (state 18)
	go to c_set19
	go to c_set20
	go to c_set21

; out of this block
c_cancel:	delayed rom @13
	go to kd_cancel
c_pfx:	delayed rom @13
	go to kd_pfx
c_emit:	delayed rom @13
	go to kd_emit
c_add:	delayed rom @17
	go to kd_add

; a digit's step: C := the key's byte 0x1d, A := the same, C[1] := the
; constant's high digit (loaded by the caller), then kd_add
c_dig:	delayed rom @13
	jsb kd_take54
	c -> a[w]
	0 -> c[w]
	p <- 1
	return
c_ston:	jsb c_dig
	load constant 8		; STO n: + 0x80
	go to c_add
c_rcln:	jsb c_dig
	load constant 6		; RCL n: + 0x60
	go to c_add
c_gton:	jsb c_dig
	load constant 12	; GTO n: + 0xc0
	go to c_add
c_gsbn:	jsb c_dig
	load constant 10	; GSB n: + 0xa0
	go to c_add
c_gsbx:	delayed rom @13		; GSB A-d: the key's own byte
	jsb kd_take54
	go to c_emit

; one byte: C := 0, P := 1, then two loads
c_one:	0 -> c[w]
	p <- 1
	return
c_stoi:	jsb c_one
	load constant 9		; STO I 0x9f
	load constant 15
	go to c_emit
c_rcli:	jsb c_one
	load constant 7		; I 0x7f
	load constant 15
	go to c_emit
c_rcls:	jsb c_one
	load constant 0		; RCL Sigma+ 0x0f
	load constant 15
	go to c_emit
c_gtoa:	jsb c_one
	load constant 1		; GTO A 0x1f
	load constant 15
	go to c_emit
c_gtob:	jsb c_one
	load constant 2		; GTO b 0x2e
	load constant 14
	go to c_emit
c_gtoc:	jsb c_one
	load constant 2		; GTO C 0x2f
	load constant 15
	go to c_emit
c_gtod:	jsb c_one
	load constant 3		; GTO d 0x33
	load constant 3
	go to c_emit

; new states: clear the old one, set the new one's bits
c_zs:	delayed rom @13
	jsb kd_zs
	return
c_set5:	jsb c_zs		; STO+ s4 s7
	1 -> s 4
	1 -> s 7
	go to c_pfx
c_set6:	jsb c_zs		; STO- s6 s7
	1 -> s 6
	1 -> s 7
	go to c_pfx
c_set7:	jsb c_zs		; STOx s4 s6 s7
	1 -> s 4
	1 -> s 6
	1 -> s 7
	go to c_pfx
c_set8:	jsb c_zs		; STO/ s8
	1 -> s 8
	go to c_pfx
c_set9:	jsb c_zs		; STO . s4 s8
	1 -> s 4
	1 -> s 8
	go to c_pfx
c_set10:	jsb c_zs		; RCL . s6 s8
	1 -> s 6
	1 -> s 8
	go to c_pfx
c_set18:	jsb c_zs		; JUMP A s6 s10
	1 -> s 6
	1 -> s 10
	go to c_pfx
c_set19:	jsb c_zs		; JUMP b s4 s6 s10
	1 -> s 4
	1 -> s 6
	1 -> s 10
	go to c_pfx
c_set20:	jsb c_zs		; JUMP C s7 s10
	1 -> s 7
	1 -> s 10
	go to c_pfx
c_set21:	jsb c_zs		; JUMP d s4 s7 s10
	1 -> s 4
	1 -> s 7
	1 -> s 10
	go to c_pfx
c_set22:	jsb c_zs		; GTO . s6 s7 s10
	1 -> s 6
	1 -> s 7
	1 -> s 10
	go to c_pfx
