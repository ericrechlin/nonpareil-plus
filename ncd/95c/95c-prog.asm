; HP-95C (reconstructed): partitions (spec section 5). Bank 1,
; @4000-@4643 (the 97's keyboard tables, which the 95C's decoder replaces).
;
; Program memory keeps the 97's layout (D23): 200 one-byte steps from
; register 0x2f down, a PC being the 97's (C[2] the byte 6..0, C[1:0] the
; register; 000 is before step 1). The four programs A, b, C, d follow one
; another: program X is the steps after the lengths of the programs before
; it. Its step 000 (its marker) is therefore the PC of the step before its
; first, which is also the last step of the program before it: the PC alone
; cannot say which program it is in, so this program is kept too.
;
; Block 3 (registers the 97 has and the 95C does not use):
;   0x31, 0x32, 0x39, 0x3c  the lengths of A, b, C, d (0x33-0x38 are R.0-R.5, spec D33) (BCD, C[2:0], 0-200)
;   0x3a  C[12] this program (0-3); C[5:3] the PC of its step 000; C[2:0]
;         the PC of its last step (= its step 000 when it is empty)
;   0x30  scratch, read and written as "data" after selecting 0x30 (a
;         "register" access moves the data address to that register)
;   0x3b  scratch: idx2pc and pc2idx, and the A that pg_inc and pg_ins keep
; The two PCs in 0x3a are a cache, recomputed (pg_cache) whenever this
; program or a length before or in it changes, so that running, SST, BST
; and the label search compare PCs and never count steps.
;
; The Woodstock's return stack has two levels: a routine here called with
; jsb from code already one level down must not call anything.

	.org @4000

; data address 0x30: block 3, scratch register 0x30. Leaf.
pg_sel:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	return

; ---- 0x3a := this program, the PC of its step 000 and the PC of its last
; step, from the lengths. A leaf (it calls nothing), so that code already
; one level down (the end of a program, RTN) can call it. Uses A, C, P, s3;
; scratch 0x30 (the steps before this program) and 0x3b; selects block 3.
;
; A step number i (BCD, 0-200) is the PC: 000 for 0; else, i - 1 being 7 q
; + r, register 0x2f - q, byte 6 - r.
pg_cache:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	register -> c 10	; s := the lengths before this program
	0 -> a[w]
	decimal
	p <- 12
	if c[p] = 0
	  then go to pgc_s	; A
	register -> c 1
	a + c -> a[x]		; + LA
	register -> c 10
	p <- 12
	c - 1 -> c[p]
	if c[p] = 0
	  then go to pgc_s	; b
	register -> c 2
	a + c -> a[x]		; + Lb
	register -> c 10
	p <- 12
	c - 1 -> c[p]
	c - 1 -> c[p]
	if c[p] = 0
	  then go to pgc_s	; C
	register -> c 9
	a + c -> a[x]		; d: + LC
pgc_s:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	a exchange c[w]
	c -> data		; 0x30 := s
	a exchange c[w]
	0 -> s 3		; first the step-000 PC, then the last step's
; A[x] (BCD) -> C[x] the PC
pgc_cv:	0 -> c[w]
	if a[x] # 0
	  then go to pgc_c1
	go to pgc_cd
pgc_c1:	decimal
	a - 1 -> a[x]
	p <- 2
	load constant 6
	load constant 2
	load constant 15
	c -> register 11	; the PC of step 1
pgc_c2:	0 -> c[w]
	p <- 0
	load constant 7
	if a >= c[x]
	  then go to pgc_c3
	register -> c 11	; the rest r: byte 6 - r
	binary
pgc_c5:	a - 1 -> a[x]
	if n/c go to pgc_c6
	go to pgc_cd
pgc_c6:	c - 1 -> c[xs]
	if n/c go to pgc_c5
pgc_c3:	a - c -> a[x]		; - 7
	register -> c 11
	binary
	c - 1 -> c[x]		; the register after
	c -> register 11
	decimal
	go to pgc_c2
pgc_cd:	binary			; C[x] = the PC
	if 1 = s 3
	  then go to pgc_e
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
	  then go to pgc_la
	c - 1 -> c[p]
	if c[p] = 0
	  then go to pgc_lb
	c - 1 -> c[p]
	if c[p] = 0
	  then go to pgc_lc
	register -> c 12
	go to pgc_l
pgc_la:	register -> c 1
	go to pgc_l
pgc_lb:	register -> c 2
	go to pgc_l
pgc_lc:	register -> c 9
pgc_l:	c -> a[w]
	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	data -> c		; s
	decimal
	a + c -> a[x]
	binary
	1 -> s 3
	go to pgc_cv
pgc_e:	c -> a[w]		; the last step's PC to 0x3a C[2:0]
	register -> c 10
	a exchange c[x]
	c -> register 10
	return

; ---- the PC moves on one step, within this program: from its last step
; to its step 000 (SST and BST stay in a program, spec D7; running reaches
; the program's end at pgr_end). The 97's incpc comes here (bank 0 entry
; g_inc); it returns through bank 0 (b_ret), or goes on to the 97's incpc
; (b_inc97). A is kept (the 97's incpc changes only C and P; its callers,
; such as the insert at L5616, keep data in A), in scratch 0x3b.
pg_inc:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	a exchange c[w]
	c -> register 11	; 0x3b := A
	register -> c 13	; the PC
	c -> a[w]
	register -> c 10
	a - c -> c[x]		; this PC minus the last step's
	if c[x] # 0
	  then go to pgi_97	; not the last step: the 97's incpc
	register -> c 10	; the last step: to step 000
	shift right c[w]
	shift right c[w]
	shift right c[w]	; C[2:0] = the step-000 PC
	a exchange c[x]		; A = the PC register with it
	a exchange c[w]
	c -> register 13
	register -> c 11	; A back
	a exchange c[w]
	delayed rom @17
	go to b_ret
pgi_97:	register -> c 11	; A back
	a exchange c[w]
	delayed rom @17
	go to b_inc97

; C[x] := the PC after the PC C[x] (000 -> step 1). Uses P. Leaf.
pc_next:	binary
	if c[x] # 0
	  then go to pcn_1
	p <- 2
	load constant 6
	load constant 2
	load constant 15
	return
pcn_1:	c - 1 -> c[xs]		; the next byte
	if n/c go to pcn_9
	p <- 2			; byte 0 was the last: byte 6 of the
	load constant 6		;   register after
	c - 1 -> c[x]
pcn_9:	return

; C[x] := the PC before the PC C[x] (step 1 -> 000). Uses A, P. Leaf.
pc_prev:	binary
	c -> a[w]
	0 -> c[w]
	p <- 2
	load constant 6
	if a >= c[xs]
	  then go to pcp_6
	a exchange c[w]		; byte below 6: byte + 1
	c + 1 -> c[xs]
	return
pcp_6:	a exchange c[w]		; byte 6: byte 0 of the register before,
	0 -> c[xs]		;   unless this is step 1 (register 0x2f)
	c + 1 -> c[x]
	c -> a[w]
	0 -> c[w]
	p <- 1
	load constant 3
	if a >= c[x]
	  then go to pcp_0	; register 0x30: it was step 1
	a exchange c[w]
	return
pcp_0:	a exchange c[w]
	0 -> c[x]
	return

; this program's length +1 (pgl_inc) or -1 (pgl_dec), decimal. Block 3
; selected. Uses P, s3. Leaf (pg_ins and pg_del run one level down).
pgl_inc:	0 -> s 3
	go to pgl_rw
pgl_dec:	1 -> s 3
pgl_rw:	register -> c 10
	p <- 12
	if c[p] = 0
	  then go to plr_a
	c - 1 -> c[p]
	if c[p] = 0
	  then go to plr_b
	c - 1 -> c[p]
	if c[p] = 0
	  then go to plr_c
	register -> c 12	; d
	decimal
	if 1 = s 3
	  then go to plr_dd
	c + 1 -> c[x]
	c -> register 12
	return
plr_dd:	c - 1 -> c[x]
	c -> register 12
	return
plr_a:	register -> c 1
	decimal
	if 1 = s 3
	  then go to plr_da
	c + 1 -> c[x]
	c -> register 1
	return
plr_da:	c - 1 -> c[x]
	c -> register 1
	return
plr_b:	register -> c 2
	decimal
	if 1 = s 3
	  then go to plr_db
	c + 1 -> c[x]
	c -> register 2
	return
plr_db:	c - 1 -> c[x]
	c -> register 2
	return
plr_c:	register -> c 9
	decimal
	if 1 = s 3
	  then go to plr_dc
	c + 1 -> c[x]
	c -> register 9
	return
plr_dc:	c - 1 -> c[x]
	c -> register 9
	return


; ---- power-on (95c.asm reset2, through g_pwr; spec section 1, D17).
; Continuous Memory: the memory is kept when register 0x31 (A's length)
; holds the signature, its unused digits C[12:3] all 9s, written at a cold
; start. Warm: the stack, LAST X (reset1) and any error cleared, the
; pointer to A-000 with no returns, and the trig mode back (pw_trg, block
; @12). Cold: pw_cold (block @17) clears the memory and shows SEE 1.
pg_pwr:	clear regs
	jsb pg_sel
	register -> c 1
	c -> a[w]
	decimal
	0 -> c[w]
	c - 1 -> c[m]
	a - c -> c[m]
	if c[m] # 0
	  then go to pw_cl
	0 -> c[w]
	c -> register 13
	register -> c 10
	p <- 12
	0 -> c[p]
	c -> register 10
	jsb pg_cache
	clear status
	delayed rom @12
	go to pw_trg
pw_cl:	delayed rom @17
	go to pw_cold

	.fillnop @4400		; block @11: the editing hooks

; ---- insert (L1554 in PRGM mode, bank 0 entry g_ins): memory full is
; SEE 2 and nothing is lost (OH PDF 137); else this program grows by one
; and its last step moves on one. Then the 97's insert.
pg_ins:	0 -> c[w]		; (A is kept, in 0x3b: the 97's insert
	p <- 1			;   carries the step in it)
	load constant 3
	c -> data address
	a exchange c[w]
	c -> register 11
	register -> c 1		; the four lengths
	c -> a[w]
	decimal
	register -> c 2
	a + c -> a[x]
	register -> c 9
	a + c -> a[x]
	register -> c 12
	a + c -> a[x]
	0 -> c[w]
	p <- 2
	load constant 2		; 200
	a - c -> c[x]
	binary
	if c[x] = 0
	  then go to pg_see2
	delayed rom @10
	jsb pgl_inc
	register -> c 10
	delayed rom @10
	jsb pc_next
	c -> register 10
	register -> c 11	; A back
	a exchange c[w]
	delayed rom @06		; mark the insert for the TRACE verification (pgi_mk, @3000)
	go to pgi_mk
pg_see2:	0 -> c[w]		; SEE 2, nothing inserted (block 3
	p <- 9			;   selected; L1172)
	load constant 2
	c -> register 11
	delayed rom @02
	go to see_x

; ---- DELETE (kd_del, PRGM mode): not at step 000; else this program
; shrinks by one and its last step moves back one. Then the 97's delete.
pg_del:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	register -> c 13	; at step 000?
	c -> a[w]
	register -> c 10
	shift right c[w]
	shift right c[w]
	shift right c[w]
	a - c -> c[x]
	if c[x] = 0
	  then go to pgd_no
	delayed rom @10
	jsb pgl_dec
	register -> c 10
	delayed rom @10
	jsb pc_prev
	c -> register 10
	0 -> c[w]
	delayed rom @01
	go to del_x
pgd_no:	delayed rom @13
	go to kd_cancel

; ---- BST (kd_bst): back one step, within this program: at its step 000
; the pointer stays (OH PDF 133); step 1 goes to step 000 (the 97's BST
; would go round to the end of memory). Then the step is shown, as the 97's
; BST does (L0044; in RUN mode while the key is held).
pg_bst:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	register -> c 13
	c -> a[w]
	register -> c 10
	shift right c[w]
	shift right c[w]
	shift right c[w]
	a - c -> c[x]
	if c[x] = 0
	  then go to pgb_st	; at step 000: it stays
	register -> c 13
	delayed rom @10
	jsb pc_prev
	c -> register 13
pgb_st:	0 -> c[w]
	delayed rom @00
	go to L0044




; ---- GTO A-d (bytes 1f 2e 2f 33) and the user-key calls A-d (34 36 3a
; 3b; 95c-steps.tsv), from the 97's execute dispatch through the bank 0
; stubs, which set P := the program X (0-3). OH PDF 126, 144, 191-192.
;   GTO X running: X's step 000, and on (the returns stay pending).
;   GTO X from the keyboard: the pointer to X's step 000; no run, and the
;     returns are forgotten.
;   X running: a call to X's top: this step, with this program, is pushed
;     (three returns; a fourth is SEE 3). D8: also X within X.
;   X from the keyboard: X runs from its top (the returns forgotten).
; SST (RUN) of either is as running. s8 (a 97 operand flag, free while a
; step executes) marks a call.
;   pg_jmp (s6; a jsb from bank 0, back through b_ret): JUMP X n, P = k:
;     X := this program + k (mod 4), and the PC to X's step 000, as GTO X
;     does; the label search (95c.asm, op_gto) goes on from there.
pg_jmp:	1 -> s 6
	0 -> s 8
	go to pgx
pg_gto:	0 -> s 8
	go to pgx0
pg_cal:	1 -> s 8
pgx0:	0 -> s 6
pgx:	0 -> c[w]
pgx_1:	if p # 0
	  then go to pgx_9
	c -> a[w]		; A[13] = X
	delayed rom @10
	jsb pg_sel
	a exchange c[w]
	c -> register 11	; 0x3b := X
	if 0 = s 8
	  then go to pgx_x	; GTO: nothing pushed
	if 1 = s 2
	  then go to pgx_p
	if 0 = s 1
	  then go to pgx_x	; from the keyboard: nothing pushed
pgx_p:	delayed rom @12		; push this step (pg_push; SEE 3)
	jsb pg_push
pgx_x:	register -> c 11	; this program := X
	shift right c[w]	; A[12] = X (JUMP: k)
	c -> a[w]
	p <- 12
	if 0 = s 6
	  then go to pgx_y
	register -> c 10	; JUMP: X := this + k, mod 4
	a + c -> a[p]
	0 -> c[w]
	load constant 4
	p <- 12
	if a >= c[p]
	  then go to pgx_m
	go to pgx_y
pgx_m:	a - c -> a[p]
pgx_y:	register -> c 10
	p <- 12
	0 -> c[p]
	a + c -> c[w]
	c -> register 10
	delayed rom @10
	jsb pg_cache
	register -> c 10	; the PC := X's step 000
	shift right c[w]
	shift right c[w]
	shift right c[w]
	c -> a[x]
	0 -> c[w]		; (from the keyboard: no returns)
	if 1 = s 2
	  then go to pgx_4
	if 0 = s 1
	  then go to pgx_5
pgx_4:	register -> c 13
pgx_5:	a exchange c[x]
	c -> register 13
	if 1 = s 6
	  then go to pgx_bk	; JUMP: back to the label search
	if 1 = s 2
	  then go to pgx_on
	if 1 = s 1
	  then go to pgx_on
	if 1 = s 8
	  then go to pgx_rn	; X from the keyboard: it runs
pgx_on:	delayed rom @00		; on (L0125: the end of an empty X, or
	go to neutral_b		;   the PC moves on to X's step 1)
pgx_rn:	delayed rom @00
	go to run_stop
pgx_9:	c + 1 -> c[s]		; C[13] := P
	p - 1 -> p
	go to pgx_1
pgx_bk:	delayed rom @17
	go to b_ret

; (jx_rel's two flag steps, @11; see jx_rel, 95c.asm)
jx_a:	1 -> s 4
	if 1 = s 7
	  then go to jx_b
	1 -> s 7
	go to jx_l
jx_b:	0 -> s 7
	go to jx_l
