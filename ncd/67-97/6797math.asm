; HP-67/97 math package, shared by the HP-67, HP-97 and the reconstructed HP-95C (ncd/95c).
; Moved verbatim from 6797.asm (2026-11-16): it must assemble to the same words at
; the same addresses for the 67 and 97 (doc/native/assembler-output-sha256.txt, 97-old.obj).

;------------------------------------------------------------------
; Start of math package (almost same as 19C/29C)
;------------------------------------------------------------------

S2636:  0 -> a[w]		; 1/x
        p <- 12
        a + 1 -> a[p]
        if c[m] = 0
          then go to err0_x
        delayed rom @06
        go to L3117

L2645:  0 -> c[w]		; isz, or dsz if ???
        p <- 12
        c + 1 -> c[p]
        a exchange c[w]
        jsb S2424
        jsb sto_over
        if c[xs] = 0
          then go to L2656
        0 -> c[w]
L2656:  delayed rom @15
        go to op_x_ne_0

; increment PC
incpc0: p <- 1			; get PC (reg 3D)
        load constant 3
        c -> data address
        register -> c 13
	
        c - 1 -> c[xs]		; decrement (advance) byte
        if n/c go to incpc8	;   if no underflow, done

        p <- 2			; wrap to byte 6
        load constant 6
	
        p <- 0			; decrement (advance) low nib of addr
        c - 1 -> c[p]		;   if no underflow, done
        if n/c go to incpc8	;   
        load constant 15

        p <- 1			; inspect high nib of addr
        if c[p] = 0		; already zero?  (should never happen?)
          then go to incpc7
        c - 1 -> c[p]		; decrement (advance) high nib of addr
        if c[p] # 0		;   if not zero, done
          then go to incpc8
        1 -> s 3		; set wrap flag
incpc7: load constant 2		; force back to beginning
incpc8: delayed rom @00
        go to incpc9

op_percent:
	y -> a			; percent
        a - 1 -> a[x]		; reduce exponent by 2
        a - 1 -> a[x]
        delayed rom @06
        jsb mulax
L2713:  delayed rom @00
        go to op_done

op_pct_chg:			; 0x24 %CH
	y -> a
        1 -> s 13
        if a[w] # 0
          then go to L2723
        delayed rom @02
        go to err0

L2723:  m2 exchange c		; save Lastx
        m2 -> c
        jsb S2424
        y -> a
        a exchange c[w]
        a + 1 -> a[x]
        a + 1 -> a[x]
        delayed rom @06
        jsb S3120
        go to L2713

        nop
        nop
        nop

xft130: 0 -> c[w]		; part of factorial code, compare L1122 in 27
        c + 1 -> c[p]
        shift right c[w]
        c + 1 -> c[s]
        b exchange c[w]
xft140: if b[p] = 0
          then go to xft150
        shift right b[wp]
        c + 1 -> c[x]
xft150: 0 -> a[w]
        a - c -> a[p]
        if n/c go to xft170
        shift left a[w]
xft160: a + b -> a[w]
        if n/c go to xft160
xft170: a - c -> a[s]
        if n/c go to xft190
        shift right a[wp]
        a + 1 -> a[w]
        c + 1 -> c[x]
xft180: a + b -> a[w]
        if n/c go to xft180
xft190: a exchange b[wp]
        c - 1 -> c[p]
        if n/c go to xft140
        c - 1 -> c[s]
        if n/c go to xft140
        shift left a[w]
        a -> b[x]
        0 -> c[ms]
        a + b -> a[wp]
        a + c -> a[w]
        a exchange c[ms]
L3001:  delayed rom @00
        go to op_done

op_fact:
	p <- 12			; 0x21 n!
        if c[s] # 0
          then go to err0_x
        if c[xs] # 0
          then go to err0_x
        c -> a[w]
xft110: a -> b[w]
        shift left a[ms]
        if a[wp] # 0
          then go to xft120
        jsb save_lastx
        a + 1 -> a[x]
        if a >= c[x]
          then go to xft130
        c + 1 -> c[xs]
        if n/c go to L3001
xft120: a - 1 -> a[x]
        if n/c go to xft110
err0_x: delayed rom @02
        go to err0

mulxy:  stack -> a		; multiply Y
mulax:  jsb save_lastx
mul:    0 -> b[w]		; compare L2415 in 27
        a exchange b[m]
S3033:  jsb S3047
        jsb S3104
S3035:  p <- 12			; compare L2455 in 27
        0 -> b[w]
        a -> b[x]
        a + b -> a[wp]
        if n/c go to L3044
        c + 1 -> c[x]
        a + 1 -> a[p]
L3044:  a exchange c[m]
        c -> a[w]
        return

S3047:  a + c -> c[x]		; compare L2621 in 27
        p <- 3
        a - c -> c[s]
        if n/c go to L3054
        0 - c -> c[s]
L3054:  0 -> a[w]
        go to mpy100

S3056:  p <- 0
        go to L3054

mpy90:  a + b -> a[w]		; add multiplicand to partial product
mpy100: c - 1 -> c[p]
        if n/c go to mpy90
        if p = 12
          then go to L3072
        p + 1 -> p
        shift right a[w]
        go to mpy100

L3070:  c + 1 -> c[x]
        shift right a[w]
L3072:  return

S3073:  a exchange b[w]
S3074:  jsb S3056
        m1 -> c
        go to S3104

S3077:  m1 exchange c		; compare L2654 in 27
        b -> c[w]
        jsb S3056
        m1 -> c
        c + c -> c[x]
S3104:  if a[s] # 0		; compare L2661 in 27
          then go to L3070
        return

save_lastx:
	m2 exchange c
        m2 -> c
        return

S3112:  c -> a[w]		; square
        go to mulax

S3114:  if c[m] = 0		; divide
          then go to err0_x
        stack -> a
L3117:  jsb save_lastx
S3120:  jsb S3122
        go to S3035

S3122:  0 -> b[w]
        b exchange c[m]
S3124:  a - c -> c[s]
        if n/c go to L3127
        0 - c -> c[s]
L3127:  a - c -> c[x]
        0 -> a[x]
        0 -> a[s]
S3132:  0 -> c[m]
        p <- 12
        go to div140

div130: c + 1 -> c[p]
div140: a - b -> a[w]
        if n/c go to div130
        a + b -> a[w]
        p - 1 -> p
        if p # 2
          then go to L3153
        a + 1 -> a[ms]
        b exchange c[x]
        0 -> c[x]
        go to L3151

L3150:  a - 1 -> a[ms]
L3151:  if a >= b[w]
          then go to L3150
L3153:  shift left a[w]
        if p # 13
          then go to div140
        0 -> a[w]
        a exchange c[w]
        a exchange c[s]
        b exchange c[x]
        go to S3235

S3163:  0 -> a[w]
        a + 1 -> a[s]
        0 - c -> c[x]
        shift right a[w]
        go to S3132

addxy:  stack -> a		; add Y
addax:  jsb add
        go to S3035

add:    p <- 12			; add routine
        0 -> b[w]		; zap
        a + 1 -> a[xs]		; offset exp
        a + 1 -> a[xs]		; can handle +- 200 exp
        c + 1 -> c[xs]
        c + 1 -> c[xs]
        if a >= c[x]		; compare exps
          then go to add4
        a exchange c[w]		; smaller in c
add4:   a exchange c[m]		; smaller in am
        if c[m] = 0		; look for zero
          then go to add5
        a exchange c[w]		; smaller in cm, answer exp c
add5:   b exchange c[m]		; smaller in b, extend to 13
add6:   if a >= c[x]		; when exps are equal
          then go to add1
        shift right b[w]	; line up smaller number
        a + 1 -> a[x]		; up smaller exp
        if b[w] = 0		; fall out of b
          then go to add1
        go to add6

add1:   c - 1 -> c[xs]
        c - 1 -> c[xs]
        0 -> a[x]
        a - c -> a[s]
        if a[s] # 0
          then go to add13
        a + b -> a[w]
        if n/c go to S3104
add13:  if a >= b[m]
          then go to add14
        0 - c - 1 -> c[s]
        a exchange b[w]
add14:  a - b -> a[w]

; normalize a 13-digit floating point result
; compare S3237 in 19C/29C, L2745 in 27
S3235:  p <- 12
        if a[wp] # 0
          then go to L3244
        0 -> c[x]
L3241:  return

L3242:  delayed rom @10		; patch for normalize bug
        go to L4015

L3244:  if a[p] # 0
          then go to L3241
        shift left a[wp]
        go to L3242


S3250:  if 0 = s 4
          then go to L3253
        0 - c - 1 -> c[s]
L3253:  jsb S3235
        go to S3035

sqrt:  if c[s] # 0		; square root
          then go to err0_x
        jsb save_lastx
L3260:  0 -> a[w]
        a exchange c[m]
        jsb sqrt_sub
        go to L3253

sqrt_sub:
	a -> b[w]			; compare L1171 in 27
        b exchange c[w]
        c + c -> c[w]
        c + c -> c[w]
        a + c -> c[w]
        b exchange c[w]
        0 -> c[ms]
        c -> a[w]
        c + c -> c[x]
        if n/c go to sqr30
        c - 1 -> c[m]
sqr30:  c + c -> c[x]
        a + c -> c[x]
        p <- 0
        if c[p] # 0
          then go to sqr50
        shift right b[w]
sqr50:  shift right c[w]
        a exchange c[x]
        0 -> c[w]
        a exchange b[w]
        p <- 13
        load constant 5
        shift right c[w]
        go to sqr100

sqr60:  c + 1 -> c[p]
sqr70:  a - c -> a[w]
        if n/c go to sqr60
        a + c -> a[w]
        shift left a[w]
        p - 1 -> p
sqr100: shift right c[wp]
        if p # 0
          then go to sqr70
        0 -> c[p]
        a exchange c[w]
        b exchange c[w]
        return

op_rcl_sigma:			; 0x0f RCL Sigma
	m2 exchange c
        p <- 1
        load constant 3
        c -> data address
        register -> c 6
        stack -> a
        c -> stack
        register -> c 4
        go to L3001

; H/HMS conversions - to H if s8=0, to HMS if s8=1
hms_conv:  b exchange c[w]
        jsb hms_conv_sub
        go to L3001

; HMS+
hms_plus:
	jsb save_lastx
        go to L3352

; HMS-
; entry point unused?
        jsb save_lastx
        0 - c - 1 -> c[s]
L3352:  b exchange c[w]
        jsb hms_conv_sub
        stack -> a
        c -> stack
        a exchange b[w]
        jsb hms_conv_sub
        jsb addxy
        delayed rom @05
        jsb $over0
        1 -> s 8
        go to hms_conv

hmsm20: a + c -> a[wp]
        shift right c[wp]
        if c[wp] # 0
          then go to hmsm20
        return

hms_conv_sub:
	if b[m] = 0			; compare L1575 in 27
          then go to hms120
        p <- 12
        b -> c[x]
        c + 1 -> c[x]
        c + 1 -> c[x]
        if c[xs] # 0
          then go to L3450
hms110: p - 1 -> p
        if p # 0
          then go to hms130
hms120:  b -> c[w]
        return

hms130: c - 1 -> c[x]			; compare L1454 in 27
        if n/c go to hms110
hms140: 0 -> c[w]
        b -> c[m]
        if 0 = s 8
          then go to hrs100
        p + 1 -> p
        if p # 13
          then go to hms150
        jsb hmsmp
        go to hms160

hms150: p + 1 -> p			; compare L1467 in 27
        jsb hmsmp
        p - 1 -> p
hms160: p - 1 -> p
        jsb hmsmp
        c -> a[w]
        b -> c[w]
        go to L3446

hrs100: 0 -> a[w]			; compare L1726 in 27
        jsb hmsdv
        p + 1 -> p
        if p = 13
          then go to hrs120
        p + 1 -> p
hrs120: jsb hmsdv
        shift left a[w]
        a + c -> a[w]
        b exchange c[w]
        delayed rom @06
        jsb S3104
L3446:  delayed rom @06
        go to L3253

L3450:  if b[xs] = 0
          then go to hms120
        go to hms140

hmsdv:  shift right c[wp]		; compare L1550 in 27
        a + c -> c[wp]
hmsmp:  c -> a[wp]
        shift right c[wp]
        c + c -> c[wp]
        c + c -> c[wp]
        a - c -> c[wp]
        if 0 = s 8
          then go to hmsm20
        0 -> a[w]
        c -> a[x]
        a + c -> c[w]
        0 -> c[x]
        return

op_e_to_x:
	0 -> a[w]		; e^x
        delayed rom @06
        jsb save_lastx
        a exchange c[m]
L3475:  b exchange c[w]
        delayed rom @10
        jsb lnc10
        b exchange c[w]
        1 -> s 8
        jsb S3575
        b exchange c[w]
L3504:  jsb S3664
        b exchange c[w]
        jsb S3563
        if p # 5
          then go to L3504
        p <- 13
        load constant 7
        a exchange c[s]
        b exchange c[w]
        go to L3521

L3516:  a -> b[w]			; compare L3426 in 27
        c - 1 -> c[s]
        if n/c go to L3535
L3521:  shift right a[wp]
        a exchange c[w]
        shift left a[ms]
        a exchange c[w]
        a - 1 -> a[s]
        if n/c go to L3516
        a exchange b[w]
        a + 1 -> a[p]
        delayed rom @06
        jsb S3250
        go to L3621

L3534:  shift right a[wp]		; eca21? compare L3443 in 27
L3535:  a - 1 -> a[s]			; eca22? compare L3444 in 27
        if n/c go to L3534
        0 -> a[s]
        a + b -> a[w]
        a + 1 -> a[p]
        if n/c go to L3516
        shift right a[wp]
        a + 1 -> a[p]
        if n/c go to L3521

L3546:  a exchange c[w]
        delayed rom @10
        jsb lnc10
        b exchange c[w]
        0 -> c[w]
L3553:  a exchange c[w]
        delayed rom @06
        jsb save_lastx
        delayed rom @06
        jsb S3047
        0 -> c[m]
        go to L3475

L3562:  c + 1 -> c[s]			; compare L3660 in 27
S3563:  a - b -> a[w]
        if n/c go to L3562
        a + b -> a[w]
        shift left a[w]
        shift right c[ms]
        b exchange c[w]
        p - 1 -> p
        return

L3573:  c + 1 -> c[x]			; compare L3465 in 27
        shift right a[w]
S3575:  if c[xs] = 0
          then go to L3636
        if a[s] # 0
          then go to L3573
        0 - c -> c[x]
        if c[xs] = 0
          then go to L3624
        0 -> c[m]
        0 -> a[w]
        c + c -> c[x]
        if n/c go to L3626
L3610:  0 -> c[wp]
        if c[s] # 0
          then go to L3620
        c - 1 -> c[w]
        0 -> c[xs]
        1 -> s 3
        if 1 = s 4
          then go to L3621
L3620:  0 -> c[s]
L3621:  delayed rom @00
        go to op_done

L3623:  shift right a[w]		; compare L3515 in 27
L3624:  c - 1 -> c[x]
        if n/c go to L3623
L3626:  0 -> c[x]
L3627:  if c[s] = 0
          then go to L3634
        a exchange b[w]
        a - b -> a[w]
        0 - c - 1 -> c[x]
L3634:  0 -> c[ms]
        return

L3636:  a exchange c[w]
        shift left a[wp]
        shift left a[wp]
        shift left a[wp]
        a exchange c[w]
        go to L3645

L3644:  c + 1 -> c[x]			; compare L3535 in 27
L3645:  a - b -> a[w]
        if n/c go to L3644
        a + b -> a[w]
        c - 1 -> c[m]
        if n/c go to L3653
        go to L3627

L3653:  a exchange c[w]			; compare L3546 in 27
        shift left a[x]
        a exchange c[w]
        shift left a[w]
        if 0 = s 8
          then go to L3645
        if c[xs] # 0
          then go to L3610
        go to L3645

S3664:  0 -> c[w]			; compare L3557 in 27
        if p = 12
          then go to lnc2
        c - 1 -> c[w]
        load constant 4
        c + 1 -> c[w]
        0 -> c[s]
        shift right c[w]
        if p = 10
          then go to lncd1
        if p = 9
          then go to lncd2
        if p = 8
          then go to lncd3
        if p = 7
          then go to lncd4
        if p = 6
          then go to lncd5
        p + 1 -> p
        return

lncd2:  p <- 7			; ln(1.01)
        jsb load33		; compare lnc50 in -41
        load constant 0
        load constant 8
        load constant 5
        load constant 3
        load constant 1
        load constant 7
        p <- 10
        return

lncd3:  p <- 5			; ln(1.001)
        jsb load33		; compare lnc60 in -41
        load constant 3
        load constant 0
        load constant 8
        load constant 4
        p <- 9
        return

lncd4:  p <- 3			; ln(1.0001)
        jsb load33		; compare lnc70 in -41
        jsb load33
        p <- 8
        return

lncd5:  p <- 1			; ln(1.00001)
        jsb load33		; compare lnc80 in -41
        p <- 7
        return

load33: load constant 3
        load constant 3
        return

lncd1:  p <- 9			; ln(1.1)
        load constant 3		; compare lnc40 in -41
        load constant 1
        load constant 0
        load constant 1
        load constant 7
        load constant 9
        load constant 8
        load constant 0
        load constant 4
        load constant 3
        p <- 11
        return

        nop

; Block of entry points to the model-specific bank 1 ROM

S3764:  bank toggle
        bank toggle		; not used
L3766:  bank toggle
L3767:  bank toggle
L3770:  bank toggle
L3771:	bank toggle		; used only in 97 - key decode

op_wdata_x:
	bank toggle		; WDATA

        bank toggle		; not used
L3774:  bank toggle
L3775:  bank toggle
        bank toggle		; not used


lnc2:   p <- 11			; load ln(2) - compare lnc30 in -41

	.org @4000	; from ROM/RAM p/n 1818-0551

        load constant 6
        load constant 9
        load constant 3
        load constant 1
        load constant 4
        load constant 7
        load constant 1
        load constant 8
        load constant 0
        load constant 5
        load constant 6
        p <- 12
        return

; patch for normalize bug
; original code at L3242 did the increment of a[s]
; in decimal mode, but in 13-bit arithmetic the shift
; count can be greater than 9
L4015:  binary
        a + 1 -> a[s]
        decimal
        c - 1 -> c[x]
        delayed rom @06
        go to L3244

lnc10:  0 -> c[w]		; ln(10)
        p <- 12
        load constant 2
        load constant 3
        load constant 0
        load constant 2
        load constant 5
        load constant 8
        load constant 5
        load constant 0
        load constant 9
        load constant 2
        load constant 9
        load constant 9
        load constant 4
        p <- 12
        return

; logarithm (s6=0 for natural log, s6=1 for log base 10)

L4044:  p <- 12
        if c[w] = 0
          then go to L4173
        if c[s] # 0
          then go to L4213
        delayed rom @06
        jsb save_lastx
L4053:  if c[x] = 0		; compare L3065 in 27
          then go to L4251
        c + 1 -> c[x]
        0 -> a[w]
        a - c -> a[m]
        if c[x] = 0
          then go to L4267
L4062:  shift right a[wp]
        a -> b[s]
        p <- 13
L4065:  p - 1 -> p
        a - 1 -> a[s]
        if n/c go to L4065
        a exchange b[s]
        0 -> c[ms]
        go to L4076

L4073:  shift right a[w]	; compare L3113 in 27
        c + 1 -> c[p]
L4075:  a exchange b[s]
L4076:  a -> b[w]
        binary
        a + c -> a[s]
        m1 exchange c
        a exchange c[s]
        shift left a[w]
L4104:  shift right a[w]
        c - 1 -> c[s]
        if n/c go to L4104
        decimal
        m1 exchange c
        a + b -> a[w]
        shift left a[w]
        a - 1 -> a[s]
        if n/c go to L4073
        c -> a[s]
        a - 1 -> a[s]
        a + c -> a[s]
        if n/c go to L4124
L4121:  a exchange b[w]
        shift left a[w]
        go to L4136

L4124:  if p = 1			; compare L3144 in 27
          then go to L4121
        c + 1 -> c[s]
        p - 1 -> p
        a exchange b[w]
        a exchange b[s]
        shift left a[w]
        go to L4075

L4134:  c - 1 -> c[s]			; compare L3154 in 27
        p + 1 -> p
L4136:  b exchange c[w]
        delayed rom @07
        jsb S3664
        shift right a[w]
        b exchange c[w]
        go to L4145

L4144:  a + b -> a[w]
L4145:  c - 1 -> c[p]
        if n/c go to L4144
        if c[s] # 0
          then go to L4134
        if p = 12
          then go to L4273
        0 -> c[w]
        jsb S4345
L4155:  delayed rom @06
        jsb S3235
        0 -> a[s]
        if 0 = s 7
          then go to L4163
        0 - c - 1 -> c[s]
L4163:  if 1 = s 10
          then go to L4744
        if 1 = s 6		; base 10 log?
          then go to logb10	;   yes, adjust
L4167:  delayed rom @06
        jsb S3035
L4171:  delayed rom @00
        go to op_done

L4173:  if 0 = s 10
          then go to L4202
        stack -> a
        if a[m] # 0
          then go to L4204
L4200:  c -> stack
        a exchange c[w]
L4202:  delayed rom @02
        go to err0

L4204:  if a[s] # 0
          then go to L4200
        a exchange c[w]
        delayed rom @06
        jsb save_lastx
        0 -> c[w]
        go to L4171

L4213:  if 0 = s 10
          then go to L4202
        stack -> a
        a -> b[w]
        if a[xs] # 0
          then go to L4200
        a + 1 -> a[x]
L4222:  a - 1 -> a[x]
        shift left a[ms]
        if a[m] # 0
          then go to L4245
        if a[x] # 0
          then go to L4240
        a exchange c[s]
        c -> a[s]
        c + c -> c[s]
        c + c -> c[s]
        a + c -> c[s]
        if c[s] = 0
          then go to L4241
        1 -> s 4
L4240:  0 -> c[s]
L4241:  b exchange c[w]
        c -> stack
        b exchange c[w]
        go to L4053

L4245:  if a[x] # 0
          then go to L4222
        a exchange b[w]
        go to L4200

L4251:  c -> a[w]
        a - 1 -> a[p]
        if a[m] # 0
          then go to L4257
        0 -> c[w]
        go to L4163

L4257:  delayed rom @06
        jsb S3235
        delayed rom @06
        jsb S3122
        a + c -> a[s]
        a - 1 -> a[s]
L4265:  0 -> c[x]
        go to L4062

L4267:  1 -> s 7
        delayed rom @06
        jsb S3235
        go to L4265

L4273:  if c[x] = 0
          then go to L4155
        c - 1 -> c[w]
        b exchange c[w]
        0 -> b[m]
        jsb lnc10
        a exchange c[w]
        a - c -> c[w]
        if b[xs] = 0
          then go to L4306
        a - c -> c[w]
L4306:  a exchange c[w]
        b exchange c[w]
        if c[xs] = 0
          then go to L4313
        0 - c - 1 -> c[w]
L4313:  a exchange c[wp]
L4314:  p - 1 -> p
        shift left a[w]
        if p # 1
          then go to L4314
        p <- 12
        if a[p] # 0
          then go to L4334
        shift left a[m]
L4324:  a exchange c[w]
        a exchange c[s]
        delayed rom @06
        jsb mpy100
        delayed rom @06
        jsb S3104
        0 -> c[m]
        go to L4163

L4334:  a + 1 -> a[x]
        p - 1 -> p
        go to L4324

logb10: b exchange c[w]		; convert ln result to log base 10
        jsb lnc10
        b exchange c[w]
        delayed rom @06
        jsb S3132
        go to L4167

S4345:  p + 1 -> p
S4346:  c - 1 -> c[x]
        if p # 12
          then go to S4345
        return

op_r_to_p:			; 0x09 R->P: rectangular to polar conversion
	y -> a
        m2 exchange c		; save Lastx
        m2 -> c
        if c[m] = 0
          then go to L4463
        if c[s] = 0
          then go to L4364
        1 -> s 7
        1 -> s 10
        0 -> c[s]
L4364:  delayed rom @06
        jsb S3122
        0 -> a[s]
L4367:  delayed rom @05
        jsb overf3
        0 -> s 3
        if p # 13
          then go to L4467
        if c[w] # 0
          then go to inv_trig
        stack -> a
        m2 -> c
        c -> stack
        0 -> c[w]

; Entry point: inverse trig functions
; s 6 set for arcsin
; s 10 set for arccos
; neither set for arctan

inv_trig:
	0 -> a[w]
        0 -> b[w]
        c -> a[m]
L4405:  if c[s] = 0
          then go to L4417
        1 -> s 4
        if 0 = s 13
          then go to L4417
        if 0 = s 10
          then go to L4417
        0 -> s 10
        1 -> s 7
        0 -> s 4
L4417:  p <- 12
        if c[xs] = 0
          then go to L4616
        jsb S4511
        if 0 = s 6
          then go to L4630
        jsb S4740
        0 -> c[w]
        a -> b[w]
        b exchange c[w]
        shift right a[w]
        a + 1 -> a[p]
        0 - c -> c[wp]
        if n/c go to L4450
        a exchange b[w]
        a exchange c[w]
        delayed rom @06
        jsb S3235
        m1 exchange c
        a exchange c[w]
        delayed rom @06
        jsb S3074
        c - 1 -> c[x]
        delayed rom @06
        jsb sqrt_sub
L4450:  b exchange c[w]
        a exchange b[w]
        m2 -> c
        a exchange c[w]
        delayed rom @06
        jsb S3124
        0 -> a[s]
        if c[xs] # 0
          then go to L4630
        a exchange b[w]
        go to L4624

L4463:  c + 1 -> c[xs]
        a exchange c[s]
        if a[w] # 0
          then go to L4367
L4467:  a exchange b[w]
        stack -> a
        b exchange c[w]
        c -> stack
        b exchange c[w]
        delayed rom @06
        jsb S3077
        delayed rom @13
        jsb S5544
        a exchange b[w]
        a exchange c[w]
        m2 -> c
        delayed rom @06
        jsb S3033
        stack -> a
        c -> stack
        m1 -> c
        go to L4405

S4511:  if 0 = s 13
          then go to L4515
        m2 exchange c		; save Lastx
        m2 -> c
L4515:  return

L4516:  a -> b[w]
        if b[w] = 0
          then go to L4534	; patched, was "then goto L4541" in old ROM
        a - 1 -> a[p]
        if a[w] # 0
          then go to L4621
        a exchange c[w]		; patched, was "a exchange b[w]" in old ROM
        if 0 = s 6
          then go to L4532
        jsb toggle_s10
        0 -> c[w]
        go to L4534

L4532:  delayed rom @12
        jsb trc10
L4534:  a exchange c[w]
        jsb S4511
        0 -> c[w]
L4537:  delayed rom @10
        jsb S4346
L4541:  b exchange c[w]
        delayed rom @12
        jsb trc10
        c + c -> c[w]
        shift right c[w]
        b exchange c[w]
        if 0 = s 10
          then go to L4563
        jsb S4741
        b exchange c[w]
        a exchange c[w]
        a - c -> c[w]
        a exchange c[w]
        b exchange c[w]
        0 -> c[w]
        delayed rom @06
        jsb S3235
        0 -> a[s]
L4563:  if 0 = s 7
          then go to L4567
        jsb S4741
        a + b -> a[w]
L4567:  0 -> c[s]
        if 1 = s 0
          then go to L4604
        c + 1 -> c[x]
        c + 1 -> c[x]
        delayed rom @06
        jsb S3132
        0 -> a[s]
        if 1 = s 14
          then go to L4604
        a -> b[w]
        shift right b[w]
        a - b -> a[w]
L4604:  delayed rom @06
        jsb S3250
        if 1 = s 13
          then go to L4171
        stack -> a
        c -> stack
        0 -> a[s]
        a exchange c[w]
        delayed rom @00
        go to op_done

L4616:  if c[x] = 0
          then go to L4516
        a exchange b[w]
L4621:  if 1 = s 6
          then go to L4202
        jsb S4511
L4624:  delayed rom @06
        jsb S3163
        0 -> a[s]
        jsb toggle_s10
L4630:  p <- 12
        m1 exchange c
        m1 -> c
        0 -> c[ms]
L4634:  c + 1 -> c[x]
        if c[x] = 0
          then go to L4645
        c + 1 -> c[s]
        p - 1 -> p
        if p # 6
          then go to L4634
        m1 -> c
        go to L4541

L4645:  m1 exchange c
        0 -> c[w]
        c + 1 -> c[s]
        shift right c[w]
        go to L4666

L4652:  a exchange c[w]
        m1 exchange c
        c + 1 -> c[p]
        c -> a[s]
        m1 exchange c
L4657:  shift right b[w]
        shift right b[w]
        a - 1 -> a[s]
        if n/c go to L4657
        0 -> a[s]
        a + b -> a[w]
        a exchange c[w]
L4666:  a -> b[w]
        a - c -> a[w]
        if n/c go to L4652
        m1 exchange c
        c + 1 -> c[s]
        m1 exchange c
        a exchange b[w]
        shift left a[w]
        p - 1 -> p
        if p # 6
          then go to L4666
        b exchange c[w]
        delayed rom @06
        jsb S3132
        go to L4706

L4705:  shift right a[wp]
L4706:  a - 1 -> a[s]
        if n/c go to L4705
        0 -> a[s]
        0 -> c[x]
        m1 exchange c
        p <- 7
L4714:  b exchange c[w]
        jsb S4750
        b exchange c[w]
        go to L4721

L4720:  a + b -> a[w]
L4721:  c - 1 -> c[p]
        if n/c go to L4720
        shift right a[w]
        0 -> c[p]
        if c[m] = 0
          then go to L4537
        p + 1 -> p
        go to L4714


toggle_s10:			; compare brts10 in 41C
	if 1 = s 10
          then go to clear_s10
        1 -> s 10
        return

clear_s10:
	0 -> s 10
        return


S4737:  shift right a[w]
S4740:  c + 1 -> c[x]
S4741:  if c[x] # 0
          then go to S4737
        return

L4744:  a exchange b[w]
        stack -> a
        delayed rom @07
        go to L3553

S4750:  0 -> c[w]
        c - 1 -> c[w]
        0 -> c[s]
        if p = 12
          then go to L4771
        if p = 11
          then go to L5012
        if p = 10
          then go to L5020
        if p = 9
          then go to L5026
        if p = 8
          then go to L5032
        p <- 0
L4766:  load constant 7
        p <- 7
        return

L4771:  p <- 10
        load constant 6
        load constant 6
        load constant 8		; compare to atcd1 in 25.asm
        load constant 6
        load constant 5
        load constant 2
        load constant 4
        load constant 9
        load constant 1
        load constant 1
        load constant 6
        go to L5062

six_fill:
	load constant 6		; fill word to end with sixes
        if p = 0
          then go to L4766
        go to six_fill

L5012:  p <- 8
        jsb six_fill
        p <- 4
        load constant 8
        p <- 11
        return

L5020:  p <- 6
        jsb six_fill
        p <- 0
        load constant 9
        p <- 10
        return

L5026:  p <- 4
        jsb six_fill
        p <- 9
        return

L5032:  p <- 2
        jsb six_fill
        p <- 8
        return

S5036:  0 -> c[w]		; load 180/4
        p <- 12
        load constant 4
        load constant 5
        go to L5062

trc10:  p <- 12			; load pi/4
        0 -> c[w]
        load constant 7
        load constant 8
        load constant 5
        load constant 3
        load constant 9
        load constant 8
        load constant 1
        load constant 6
        load constant 3
        load constant 3
        load constant 9
        load constant 7
        load constant 5
L5062:  p <- 12
        return


op_p_to_r:
	1 -> s 13		; polar to rectangular conversion
        1 -> s 6
        1 -> s 10
        stack -> a
        go to L5072

; trigonometric functions (SIN, COS, TAN)
trig:   c -> a[w]
L5072:  m2 exchange c		; save Lastx
        m2 -> c
        a exchange c[w]
        0 -> a[w]		; compare trg100 in 41C
        0 -> b[w]
        a exchange c[m]
        if c[s] = 0
          then go to trg130
        1 -> s 7
        if 1 = s 10
          then go to trg120
        1 -> s 4
trg120: 0 -> c[s]
trg130: b exchange c[w]
        if 1 = s 0
          then go to trg240
        if 0 = s 14
          then go to trg135
        a exchange c[w]
        c -> a[w]
        shift right c[w]
        a - c -> a[w]
trg135: jsb S5036
        b exchange c[w]
        c - 1 -> c[x]
        if c[xs] # 0
          then go to trg140
        c - 1 -> c[x]
        if n/c go to trg140
        c + 1 -> c[x]
        shift right a[w]
trg140: b exchange c[w]
trg150: m1 exchange c
        m1 -> c
        c + c -> c[w]
        c + c -> c[w]
        c + c -> c[w]
        shift right c[w]
        b exchange c[w]
        if c[xs] # 0
          then go to trg180
        delayed rom @07
        jsb S3575
        0 -> c[w]
        b exchange c[w]
        m1 -> c
        c + c -> c[w]
        shift left a[w]
        if 0 = s 0
          then go to trg160
        shift right a[w]
        shift right c[w]
trg160: b exchange c[w]
trg170: a - b -> a[w]
        if n/c go to trg190
        a + b -> a[w]
trg180: b exchange c[w]
        m1 -> c
        b exchange c[w]
        if 0 = s 0
          then go to trg270
        if c[x] # 0
          then go to trg260
        shift left a[w]
        go to trg270

trg190: if 0 = s 10
          then go to trg220
        0 -> s 10
trg200:  if 1 = s 4
          then go to trg210
        1 -> s 4
        go to trg170

trg210: 0 -> s 4
        go to trg170

trg220: 1 -> s 10
        if 0 = s 6
          then go to trg200
        if 0 = s 7
          then go to trg230
        0 -> s 7
        go to trg170

trg230: 1 -> s 7
        go to trg170

trg240: jsb trc10
        go to trg150

trg250: a exchange b[w]
        a - b -> a[w]
        delayed rom @11
        jsb toggle_s10
        go to trg280

trg260: c + 1 -> c[x]
trg270: if c[xs] # 0
          then go to L5234
        a - b -> a[w]
        if n/c go to trg250
        a + b -> a[w]
trg280: delayed rom @06
        jsb S3235			; maybe equiv shf10 in 41C?
L5234:  0 -> a[s]
        if 1 = s 0
          then go to L5251
        b exchange c[w]
        m1 -> c
        b exchange c[w]
        delayed rom @06
        jsb S3132
        0 -> a[s]
        m1 exchange c
        jsb trc10
        delayed rom @06
        jsb S3073
L5251:  c - 1 -> c[x]
        m1 exchange c
        m1 -> c
        c + 1 -> c[x]
        if n/c go to trg310
        shift left a[w]
        go to trg330

L5260:  0 -> c[w]
        0 -> a[w]
        a + 1 -> a[p]
L5263:  delayed rom @06
        jsb S3250
        go to L5310

trg315: p <- 12
        m1 -> c
        if 1 = s 10
          then go to L5521
        if 0 = s 13
          then go to L5263
        b exchange c[w]
        m2 -> c
        delayed rom @13
        jsb S5602
        c -> stack
        m2 -> c
        a exchange b[w]
        delayed rom @06
        jsb S3033
L5305:  if 0 = s 4			; compare trg500 in 41C
          then go to L5310
        0 - c - 1 -> c[s]
L5310:  delayed rom @00
        go to op_done

trg305: p - 1 -> p
        if p = 6
          then go to trg315
trg310: c + 1 -> c[x]
        if n/c go to trg305
trg330: 0 -> c[w]
        b exchange c[w]
L5321:  delayed rom @11
        jsb S4750
        b exchange c[w]
        delayed rom @07
        jsb S3563
        if p # 6
          then go to L5321
        b exchange c[w]
        m1 exchange c
        shift right a[w]
        shift right a[w]
        0 -> c[w]
        p <- 12
        load constant 1
        m1 exchange c
        p <- 13
        load constant 6
        go to trg370

trg350: shift right a[wp]
        shift right a[wp]
trg360: a - 1 -> a[s]
        if n/c go to trg350
        0 -> a[s]
        m1 exchange c
        a exchange c[w]
        a - c -> c[w]
        a + b -> a[w]
        m1 exchange c
trg370: a -> b[w]
        c -> a[s]
        c - 1 -> c[p]
        if n/c go to trg360
        a exchange c[w]
        shift left a[m]
        a exchange c[w]
        if c[m] = 0
          then go to L5373
        c - 1 -> c[s]
        0 -> a[s]
        shift right a[w]
        go to trg370

L5372:  c + 1 -> c[x]
L5373:  c - 1 -> c[s]			; compare trg400 in 41C
        if n/c go to L5372
        0 -> c[s]
        m1 exchange c
        a exchange c[w]
        a - 1 -> a[w]
        m1 -> c
        if 1 = s 10
          then go to L5406
        0 - c -> c[x]			; compare trg415 in 41C
        a exchange b[w]
L5406:  if b[w] = 0			; compare trg420 in 41C
          then go to L5504
        delayed rom @06
        jsb S3132
        0 -> a[s]
        if 0 = s 6
          then go to L5263
        a -> b[w]
        p <- 1
        a + b -> a[p]
        if n/c go to L5430
        shift left a[w]
        a + 1 -> a[ms]
        if n/c go to L5431
        a + 1 -> a[s]
        shift right a[w]
        a -> b[w]
        c + 1 -> c[x]
L5430:  shift left a[w]
L5431:  a exchange c[ms]
        delayed rom @06
        jsb S3077
        jsb S5544
        if 0 = s 13
          then go to L5470
        b exchange c[w]
        a exchange b[w]
        m2 -> c
        a exchange c[w]
        delayed rom @06
        jsb S3124
        a exchange c[w]
        m1 exchange c
        a + c -> c[x]
        c -> stack
        m1 -> c
        a exchange c[w]
        jsb S5600
        stack -> a
        c -> stack
        m2 -> c
        a exchange c[x]
        0 -> a[x]
        shift right a[w]
        m1 exchange c
        delayed rom @06
        jsb S3073
        delayed rom @06
        jsb S3035
        go to L5542

L5470:  b exchange c[w]
        a exchange b[w]
        m1 -> c
        a exchange c[w]
        a - c -> c[x]
        0 -> a[x]
        shift right a[w]
        delayed rom @06
        jsb S3132
        0 -> c[s]
        delayed rom @12
        go to L5263

L5504:  0 -> c[w]
        if 1 = s 6
          then go to L5515
        c - 1 -> c[w]
        0 -> c[xs]
        1 -> s 3
        0 -> c[s]
        delayed rom @00
        go to op_done

L5515:  if 0 = s 13
          then go to L5260
        0 -> c[w]
        go to L5540

L5521:  if 1 = s 6
          then go to L5530
        a exchange b[w]
        delayed rom @06
        jsb S3163
        delayed rom @12
        go to L5263

L5530:  if 0 = s 13
          then go to L5260
        b exchange c[w]
        a exchange b[w]
        m2 -> c
        delayed rom @06
        jsb S3033
        jsb S5602
L5540:  c -> stack
        m2 -> c
L5542:  delayed rom @12
        go to L5305

S5544:  0 -> b[w]			; compare L3707 in 27
        b exchange c[x]
        p <- 12
        b -> c[w]
        c + c -> c[x]
        if n/c go to L5566
        b -> c[w]
        delayed rom @11
        jsb S4737
L5555:  a + 1 -> a[p]			; compare L3720 in 27
        if n/c go to L5561
        p + 1 -> p
        go to L5555

L5561:  delayed rom @06			; compare L3724 in 27
        jsb S3104
L5563:  0 -> b[w]			; compare L3726 in 27
        delayed rom @06
        go to sqrt_sub

L5566:  b -> c[w]			; compare L3736 in 27
L5567:  c - 1 -> c[x]
        if n/c go to L5573
        b -> c[w]
        go to L5555

L5573:  p - 1 -> p			; compare L3731 in 27
        if p # 0
          then go to L5567
        b -> c[w]
        go to L5563

S5600:  delayed rom @06
        jsb S3035
S5602:  if 0 = s 7			; compare trg500 in 41C
          then go to L5605
        0 - c - 1 -> c[s]
L5605:  delayed rom @05
        go to $over0

        rotate left a			; unused duplicate of code at S5710?
        rotate left a
        rotate left a
        rotate left a
        rotate left a
        rotate left a
        return

L5616:  p <- 1
        if 0 = s 3
          then go to L5625
        0 -> c[x]
        load constant 1
        c -> data
        go to L5706

L5625:  c -> data address
        b exchange c[w]
        m1 exchange c
        data -> c
        b exchange c[ms]
        b -> c[x]
        c + 1 -> c[xs]
        c + 1 -> c[xs]
        c + 1 -> c[xs]
        decimal
        0 - c - 1 -> c[xs]
        binary
        go to L5646

L5642:  p + 1 -> p
        p + 1 -> p
        shift left a[wp]
        shift left a[wp]
L5646:  c - 1 -> c[xs]
        if n/c go to L5642
        data -> c
        a exchange c[w]
        rotate left a
        rotate left a
        shift right a[wp]
        shift right a[wp]
        c -> a[p]
        p - 1 -> p
        c -> a[p]
        b -> c[w]
        go to L5672

L5663:  c -> a[w]
        c -> data address
        data -> c
        p <- 11
        a exchange c[wp]
        rotate left a
        rotate left a
L5672:  a exchange c[w]
        p <- 0
        c -> data
        a exchange c[w]
        c - 1 -> c[p]
        if n/c go to L5663
        p <- 1
        c - 1 -> c[p]
        if c[p] # 0
          then go to L5663
L5704:  m1 -> c
        b exchange c[w]
L5706:  delayed rom @00
        go to L0125

; rotate A left six digits - compare 19C/29C S5576
S5710:  rotate left a
        rotate left a
        rotate left a
        rotate left a
        rotate left a
        rotate left a
        return

; delete a program step

del:    if 0 = s 11			; program mode?
          then go to L5706		;   no, don't delete
        b exchange c[w]
        m1 exchange c
        delayed rom @00
        jsb getpc
        if c[x] = 0
          then go to L5704
        p <- 1
L5730:  p - 1 -> p
        p - 1 -> p
        c - 1 -> c[xs]
        if n/c go to L5730
        c -> a[w]
        c -> data address
        data -> c
        a exchange c[w]
        shift left a[wp]
        shift left a[wp]
        p <- 1
        c -> a[wp]
        go to L5760

L5745:  c -> data address
        b exchange c[wp]
        data -> c
        a exchange c[wp]
        jsb S5710			; rotate A left 12 digits
        jsb S5710			;    (= rotate A right 2 digits)
        c -> data address
        b -> c[wp]
        a exchange c[w]
        c -> data
        b -> c[w]
L5760:  c - 1 -> c[wp]
        if c[p] # 0
          then go to L5745
        a exchange c[w]
        c -> data address
        shift right c[w]
        shift right c[w]
        c -> data
        m1 -> c
        b exchange c[w]
        0 -> s 3
        delayed rom @02
        go to L1367

        nop
        nop
        nop

;------------------------------------------------------------------
; End of math package (almost same as 19C/29C)
;------------------------------------------------------------------
