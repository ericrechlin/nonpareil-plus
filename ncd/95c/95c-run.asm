; HP-95C (reconstructed): running within a program (spec
; section 5, D6, D7). Bank 1, block @13 after the key decoder. Entered from
; bank 0 through the gateways g_run, g_rtn, g_at0 and g_crs (95c.asm).
;
; A pending return keeps the calling program with its PC: the PC's register
; digit (C[1], 1 or 2) plus 4 x the program (pgx_p, 95c-prog.asm). pg_pop
; takes it out again.

; ---- the end of a program while running (from L0125, after each step,
; before the PC moves on; a jsb from bank 0 page 0). OH PDF 170 / p. 166:
; the end acts as a RTN. A pending return: back to the calling step (the
; PC then moves on from it). None: halt, the pointer on the last step (D6).
pg_run:	if 1 = s 1		; SST (RUN): the last step executed leaves the pointer on it too (OH PDF 134 / p. 130:
	  then go to pr_end	;   "set at the final step, step A-005")
	if 0 = s 2
	  then go to pr_ret	; not running
pr_end:
	delayed rom @10
	jsb pg_sel
	register -> c 10
	c -> a[x]		; A[x] = the last step's PC
	register -> c 13
	a - c -> a[x]
	if a[x] # 0
	  then go to pr_ret	; not there
	0 -> c[s]		; pop, as the 97's RTN does
	shift right c[w]
	shift right c[w]
	shift right c[w]
	if c[w] = 0
	  then go to pr_hlt
	jsb pg_pop
	delayed rom @10
	jsb pg_cache
	go to pr_end		; the call can itself be its program's last step
pr_ret:	return			; (page 0: bank 0 again)
pr_hlt:	delayed rom @06         ; natural end, the PC kept
	go to br_end

; ---- RTN with a return pending (from L7310: C is the PC register,
; popped; block 3 selected). Then on as the 97's RTN: halt if SST.
pg_rtn:	jsb pg_pop
	delayed rom @10
	jsb pg_cache
	if 0 = s 2
	  then go to prt_h
	delayed rom @00
	go to neutral_b
prt_h:	delayed rom @00
	go to halt

pg_pop: delayed rom @06
        go to pg_pop_frame

; ---- R/S and SST (RUN) from step 000 move to step 1 first (run_stop,
; sst): this program's step 000 is the PC of the step before it, which
; is not run. An empty program has nothing to run or step: stop (L0063).
; A jsb from bank 0 page 0.
;
; SST and R/S (RUN) after the last step has run (pa_r, on to pa_w in
; 95c.asm block @12, where there is room): "pressing SST begins
; program execution with the instruction in the next step of program memory
; from wherever the calculator is set" (OH PDF 133 / p. 129), and after the
; last step "the HP-95C is set at the final step" (PDF 134 / p. 130). The
; next step is the marker: SST moves to step 000 and runs nothing, so a
; one-step x^2 program from 2 shows 4.00, 4.00, 16.00, 16.00, 256.00 (a
; 95C owner's calculator). The last step ran when the fetch checkpoint
; (0x0a, fetch_save) holds this PC. s1 cleared: shown while held, then X,
; as BST in RUN. R/S there goes on from step 000 to step 1 and runs the
; whole program again: with A = 1, +, from 5 R/S shows 6.00, then 7.00
; (the owner's calculator; spec D6).
pg_at0:	delayed rom @10
	jsb pg_sel
	register -> c 10
	c -> a[w]
	shift right a[w]
	shift right a[w]
	shift right a[w]	; A[x] = step 000's PC
	a - c -> c[x]
	if c[x] = 0
	  then go to pa_e	; empty
	register -> c 13
	a - c -> a[x]
	if a[x] # 0
	  then go to pa_r	; not at step 000
	delayed rom @10
	jsb pc_next
	c -> register 13
	return
pa_r:	delayed rom @12		; SST after the last step ran (pa_w, 95c.asm)
	go to pa_w
pa_e:	0 -> s 1
	0 -> s 2
	delayed rom @00
	go to L0063

; ---- RTN from the keyboard (the 97's clear_return_stack; block 3
; selected): the returns are forgotten, the PC to this program's step 000.
pg_crs:	register -> c 10
	shift right c[w]
	shift right c[w]
	shift right c[w]
	0 -> c[m]		; (C[13] is 0 from the shifts)
	c -> register 13
	delayed rom @00
	go to neutral_b
