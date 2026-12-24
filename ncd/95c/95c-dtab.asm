; HP-95C (reconstructed) PRGM keycode display table. GENERATED
; by tools/gen_95c_dtab.py from ncd/95c/95c-steps.tsv; do not edit. Included in
; ROM bank 2 (D28) by 95c.asm; see the generator for the format.

	.org @2000	; block @04: bytes 00-0f, 10-1f, 20-2f
	go to h_00
	go to h_01
	go to h_02
	go to h_03
	go to h_04
	go to h_05
	go to h_06
	go to h_07
	go to h_08
	go to h_09
	go to h_0a
	go to h_0b
	go to h_0c
	go to h_0d
	go to h_0e
	go to h_0f
	go to hr_10
	go to hr_10
	go to hr_10
	go to hr_10
	go to hr_10
	go to hr_10
	go to hr_10
	go to hr_10
	go to hr_10
	go to hr_10
	go to h_1a
	go to h_1b
	go to h_1c
	go to h_1d
	go to h_1e
	go to h_1f
	go to h_20
	go to h_21
	go to h_22
	go to h_23
	go to h_24
	go to h_25
	go to h_26
	go to h_27
	go to h_28
	go to h_29
	go to h_2a
	go to h_2b
	go to h_2c
	go to h_2d
	go to h_2e
	go to h_2f
h_00:
	p <- 1
	load constant 6
	load constant 4
	return
h_01:
	p <- 1
	load constant 4
	load constant 4
	return
h_02:
	p <- 1
	load constant 4
	load constant 2
	return
h_03:
	p <- 1
	load constant 4
	load constant 1
	return
h_04:
	p <- 1
	load constant 5
	load constant 1
	return
h_05:
	p <- 1
	load constant 6
	load constant 7
	return
h_06:
	p <- 1
	load constant 4
	load constant 3
	return
h_0e:
	p <- 1
	load constant 5
	load constant 3
	go to pf_61_4
h_0f:
	p <- 1
	load constant 6
	load constant 7
	go to pf_45_4
hr_10:
	shift right a[x]
	p <- 0
	a exchange c[p]
	return
h_1a:
	p <- 1
	load constant 6
	load constant 6
	return
h_1b:
	p <- 1
	load constant 2
	load constant 1
	return
h_1c:
	p <- 1
	load constant 2
	load constant 2
	return
h_1d:
	p <- 1
	load constant 2
	load constant 3
	return
h_1e:
	p <- 1
	load constant 2
	load constant 4
	return
h_20:
	p <- 1
	load constant 6
	load constant 4
	go to pf_61_4
h_24:
	p <- 1
	load constant 5
	load constant 1
	go to pf_62_4
h_25:
	p <- 1
	load constant 6
	load constant 7
	go to pf_61_4
pf_45_4:
	p <- 4
	load constant 4
	load constant 5
	return
pf_61_4:
	p <- 4
	load constant 6
	load constant 1
	return
pf_62_4:
	p <- 4
	load constant 6
	load constant 2
	return
pf_63_4:
	p <- 4
	load constant 6
	load constant 3
	return
h_07:
	p <- 0
	load constant 4
	go to pf_61_4
h_08:
	p <- 0
	load constant 4
	go to pf_62_4
h_09:
	p <- 0
	load constant 6
	go to pf_62_4
h_0a:
	p <- 0
	load constant 7
	go to pf_61_4
h_0b:
	p <- 0
	load constant 8
	go to pf_61_4
h_0c:
	p <- 0
	load constant 9
	go to pf_61_4
h_0d:
	p <- 0
	load constant 6
	go to pf_61_4
h_1f:
	p <- 0
	load constant 10
	go to pf_63_4
h_21:
	p <- 0
	load constant 2
	go to pf_62_4
h_22:
	p <- 0
	load constant 3
	go to pf_61_4
h_23:
	p <- 0
	load constant 3
	go to pf_62_4
h_26:
	p <- 0
	load constant 2
	go to pf_61_4
h_27:
	p <- 0
	load constant 5
	go to pf_61_4
h_28:
	p <- 0
	load constant 5
	go to pf_62_4
h_29:
	p <- 0
	load constant 1
	go to pf_61_4
h_2a:
	p <- 0
	load constant 7
	go to pf_62_4
h_2b:
	p <- 0
	load constant 8
	go to pf_62_4
h_2c:
	p <- 0
	load constant 9
	go to pf_62_4
h_2d:
	p <- 0
	load constant 1
	go to pf_62_4
h_2e:
	p <- 0
	load constant 11
	go to pf_63_4
h_2f:
	p <- 0
	load constant 12
	go to pf_63_4
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	.org @2400	; block @05: bytes 30-3f, 40-4f
h_30:
	p <- 1
	load constant 1
	load constant 1
	return
h_31:
	p <- 1
	load constant 1
	load constant 2
	return
h_32:
	p <- 1
	load constant 5
	load constant 5
	return
h_35:
	p <- 1
	load constant 1
	load constant 4
	return
h_37:
	p <- 1
	load constant 5
	load constant 9
	return
h_38:
	p <- 1
	load constant 4
	load constant 9
	return
h_39:
	p <- 1
	load constant 3
	load constant 9
	return
h_3c:
	p <- 1
	load constant 2
	load constant 4
	go to pf_61_5
h_3d:
	p <- 1
	load constant 3
	load constant 9
	go to pf_61_5
h_3e:
	p <- 1
	load constant 3
	load constant 5
	go to pf_61_5
h_3f:
	p <- 1
	load constant 4
	load constant 5
	go to pf_61_5
h_40:
	p <- 1
	load constant 5
	load constant 9
	go to pf_61_5
	go to h_30
	go to h_31
	go to h_32
	go to h_33
	go to h_34
	go to h_35
	go to h_36
	go to h_37
	go to h_38
	go to h_39
	go to h_3a
	go to h_3b
	go to h_3c
	go to h_3d
	go to h_3e
	go to h_3f
	go to h_40
	go to h_41
	go to h_42
	go to h_43
	go to h_44
	go to h_45
	go to h_46
	go to h_47
	go to h_48
	go to h_49
	go to h_4a
	go to h_4b
	go to h_4c
	go to h_4d
	go to h_4e
	go to h_4f
h_41:
	p <- 1
	load constant 1
	load constant 4
	go to pf_61_5
h_42:
	p <- 1
	load constant 1
	load constant 1
	go to pf_61_5
h_44:
	p <- 1
	load constant 1
	load constant 3
	go to pf_61_5
h_45:
	p <- 1
	load constant 5
	load constant 1
	go to pf_61_5
h_46:
	p <- 1
	load constant 6
	load constant 6
	go to pf_61_5
h_47:
	p <- 1
	load constant 1
	load constant 3
	return
h_49:
	p <- 1
	load constant 2
	load constant 1
	go to pf_62_5
h_4a:
	p <- 1
	load constant 2
	load constant 2
	go to pf_62_5
h_4b:
	p <- 1
	load constant 2
	load constant 3
	go to pf_62_5
h_4c:
	p <- 1
	load constant 6
	load constant 6
	go to pf_62_5
h_4d:
	p <- 1
	load constant 1
	load constant 2
	go to pf_62_5
h_4e:
	p <- 1
	load constant 1
	load constant 2
	go to pf_61_5
h_4f:
	p <- 1
	load constant 4
	load constant 9
	go to pf_61_5
pf_61_5:
	p <- 4
	load constant 6
	load constant 1
	return
pf_62_5:
	p <- 4
	load constant 6
	load constant 2
	return
pf_63_5:
	p <- 4
	load constant 6
	load constant 3
	return
h_33:
	p <- 0
	load constant 13
	go to pf_63_5
h_34:
	p <- 0
	load constant 10
	return
h_36:
	p <- 0
	load constant 11
	return
h_3a:
	p <- 0
	load constant 12
	return
h_3b:
	p <- 0
	load constant 13
	return
h_43:
	p <- 0
	load constant 0
	go to pf_61_5
h_48:
	p <- 0
	load constant 0
	go to pf_62_5
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	.org @3000	; block @06: bytes 50-5f, 60-6f, 70-7f, 80-8f
pf_35_24_6:
	p <- 7
	load constant 3
	load constant 5
	p <- 4
	load constant 2
	load constant 4
	return
pf_45_66_6:
	p <- 7
	load constant 4
	load constant 5
	p <- 4
	load constant 6
	load constant 6
	return
pf_61_21_6:
	p <- 7
	load constant 6
	load constant 1
	p <- 4
	load constant 2
	load constant 1
	return
pf_61_22_6:
	p <- 7
	load constant 6
	load constant 1
	p <- 4
	load constant 2
	load constant 2
	return
pf_61_23_6:
	p <- 7
	load constant 6
	load constant 1
	p <- 4
	load constant 2
	load constant 3
	return
h_50:
	p <- 1
	load constant 4
	load constant 2
	go to pf_61_6
h_51:
	p <- 1
	load constant 4
	load constant 1
	go to pf_61_6
h_52:
	p <- 1
	load constant 4
	load constant 4
	go to pf_61_6
h_53:
	p <- 1
	load constant 4
	load constant 2
	go to pf_62_6
h_54:
	p <- 1
	load constant 4
	load constant 1
	go to pf_62_6
h_55:
	p <- 1
	load constant 4
	load constant 4
	go to pf_62_6
h_56:
	p <- 1
	load constant 4
	load constant 3
	go to pf_62_6
h_57:
	p <- 1
	load constant 4
	load constant 3
	go to pf_61_6
h_5c:
	p <- 1
	load constant 5
	load constant 2
	go to pf_61_6
h_5d:
	p <- 1
	load constant 1
	load constant 1
	go to pf_62_6
h_5e:
	p <- 1
	load constant 5
	load constant 2
	go to pf_62_6
	nop
	go to h_50
	go to h_51
	go to h_52
	go to h_53
	go to h_54
	go to h_55
	go to h_56
	go to h_57
	go to h_58
	go to h_59
	go to h_5a
	go to h_5b
	go to h_5c
	go to h_5d
	go to h_5e
	go to h_5f
	go to hr_60
	go to hr_60
	go to hr_60
	go to hr_60
	go to hr_60
	go to hr_60
	go to hr_60
	go to hr_60
	go to hr_60
	go to hr_60
	go to h_6a
	go to h_6b
	go to h_6c
	go to h_6d
	go to h_6e
	go to h_6f
	go to hr_70
	go to hr_70
	go to hr_70
	go to hr_70
	go to hr_70
	go to hr_70
	go to hr_70
	go to hr_70
	go to hr_70
	go to hr_70
	go to h_7a
	go to h_7b
	go to h_7c
	go to h_7d
	go to h_7e
	go to h_7f
	go to hr_80
	go to hr_80
	go to hr_80
	go to hr_80
	go to hr_80
	go to hr_80
	go to hr_80
	go to hr_80
	go to hr_80
	go to hr_80
	go to h_8a
	go to h_8b
	go to h_8c
	go to h_8d
	go to h_8e
	go to h_8f
h_5f:
	p <- 1
	load constant 1
	load constant 3
	go to pf_62_6
hr_60:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_61_21_6
hr_70:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_45_6
h_7f:
	p <- 1
	load constant 5
	load constant 2
	return
hr_80:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_35_24_6
pf_45_6:
	p <- 4
	load constant 4
	load constant 5
	return
pf_61_6:
	p <- 4
	load constant 6
	load constant 1
	return
pf_62_6:
	p <- 4
	load constant 6
	load constant 2
	return
h_58:
	p <- 0
	load constant 6
	go to pf_61_22_6
h_59:
	p <- 0
	load constant 7
	go to pf_61_22_6
h_5a:
	p <- 0
	load constant 8
	go to pf_61_22_6
h_5b:
	p <- 0
	load constant 9
	go to pf_61_22_6
h_6a:
	p <- 0
	load constant 0
	go to pf_61_22_6
h_6b:
	p <- 0
	load constant 1
	go to pf_61_22_6
h_6c:
	p <- 0
	load constant 2
	go to pf_61_22_6
h_6d:
	p <- 0
	load constant 3
	go to pf_61_22_6
h_6e:
	p <- 0
	load constant 4
	go to pf_61_22_6
h_6f:
	p <- 0
	load constant 5
	go to pf_61_22_6
h_7a:
	p <- 0
	load constant 0
	go to pf_45_66_6
h_7b:
	p <- 0
	load constant 1
	go to pf_45_66_6
h_7c:
	p <- 0
	load constant 2
	go to pf_45_66_6
h_7d:
	p <- 0
	load constant 3
	go to pf_45_66_6
h_7e:
	p <- 0
	load constant 4
	go to pf_45_66_6
h_8a:
	p <- 0
	load constant 0
	go to pf_61_23_6
h_8b:
	p <- 0
	load constant 1
	go to pf_61_23_6
h_8c:
	p <- 0
	load constant 2
	go to pf_61_23_6
h_8d:
	p <- 0
	load constant 3
	go to pf_61_23_6
h_8e:
	p <- 0
	load constant 4
	go to pf_61_23_6
h_8f:
	p <- 0
	load constant 5
	go to pf_61_23_6
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	.org @3400	; block @07: bytes 90-9f, a0-af, b0-bf, c0-cf
jx_7:
jx3_7:
	p <- 13
	a + 1 -> a[p]
jx2_7:
	p <- 13
	a + 1 -> a[p]
jx1_7:
	p <- 13
	a + 1 -> a[p]
	p <- 13
	load constant 4
	p <- 13
	if a >= c[p]
	  then go to jxw_7
jxd_7:
	p <- 13
	load constant 10
	p <- 13
	a + c -> a[p]
	rotate left a
	rotate left a
	p <- 1
	a exchange c[p]
	go to pf_62_63_7
jxw_7:
	p <- 13
	load constant 4
	p <- 13
	a - c -> a[p]
	p <- 13
	go to jxd_7
pf_35_49_7:
	p <- 7
	load constant 3
	load constant 5
	p <- 4
	load constant 4
	load constant 9
	return
pf_35_59_7:
	p <- 7
	load constant 3
	load constant 5
	p <- 4
	load constant 5
	load constant 9
	return
pf_35_66_7:
	p <- 7
	load constant 3
	load constant 5
	p <- 4
	load constant 6
	load constant 6
	return
pf_62_63_7:
	p <- 7
	load constant 6
	load constant 2
	p <- 4
	load constant 6
	load constant 3
	return
hr_90:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_35_7
h_9f:
	p <- 1
	load constant 5
	load constant 2
	go to pf_35_7
hr_a0:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_35_49_7
hr_b0:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_53_7
hr_c0:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_35_59_7
pf_35_7:
	p <- 4
	load constant 3
	load constant 5
	return
pf_53_7:
	p <- 4
	load constant 5
	load constant 3
	return
h_9a:
	p <- 0
	load constant 0
	go to pf_35_66_7
h_9b:
	p <- 0
	load constant 1
	go to pf_35_66_7
h_9c:
	p <- 0
	load constant 2
	go to pf_35_66_7
h_9d:
	p <- 0
	load constant 3
	go to pf_35_66_7
h_9e:
	p <- 0
	load constant 4
	go to pf_35_66_7
h_aa:
	p <- 0
	load constant 0
	go to jx1_7
h_ab:
	p <- 0
	load constant 1
	go to jx1_7
h_ac:
	p <- 0
	load constant 2
	go to jx1_7
h_ad:
	p <- 0
	load constant 3
	go to jx1_7
h_ae:
	p <- 0
	load constant 4
	go to jx1_7
h_af:
	p <- 0
	load constant 5
	go to jx1_7
h_ba:
	p <- 0
	load constant 6
	go to jx1_7
h_bb:
	p <- 0
	load constant 7
	go to jx1_7
h_bc:
	p <- 0
	load constant 8
	go to jx1_7
h_bd:
	p <- 0
	load constant 9
	go to jx1_7
h_be:
	p <- 0
	load constant 0
	go to jx2_7
h_bf:
	p <- 0
	load constant 1
	go to jx2_7
h_ca:
	p <- 0
	load constant 2
	go to jx2_7
h_cb:
	p <- 0
	load constant 3
	go to jx2_7
h_cc:
	p <- 0
	load constant 4
	go to jx2_7
	nop
	nop
	go to hr_90
	go to hr_90
	go to hr_90
	go to hr_90
	go to hr_90
	go to hr_90
	go to hr_90
	go to hr_90
	go to hr_90
	go to hr_90
	go to h_9a
	go to h_9b
	go to h_9c
	go to h_9d
	go to h_9e
	go to h_9f
	go to hr_a0
	go to hr_a0
	go to hr_a0
	go to hr_a0
	go to hr_a0
	go to hr_a0
	go to hr_a0
	go to hr_a0
	go to hr_a0
	go to hr_a0
	go to h_aa
	go to h_ab
	go to h_ac
	go to h_ad
	go to h_ae
	go to h_af
	go to hr_b0
	go to hr_b0
	go to hr_b0
	go to hr_b0
	go to hr_b0
	go to hr_b0
	go to hr_b0
	go to hr_b0
	go to hr_b0
	go to hr_b0
	go to h_ba
	go to h_bb
	go to h_bc
	go to h_bd
	go to h_be
	go to h_bf
	go to hr_c0
	go to hr_c0
	go to hr_c0
	go to hr_c0
	go to hr_c0
	go to hr_c0
	go to hr_c0
	go to hr_c0
	go to hr_c0
	go to hr_c0
	go to h_ca
	go to h_cb
	go to h_cc
	go to h_cd
	go to h_ce
	go to h_cf
h_cd:
	p <- 0
	load constant 5
	go to jx2_7
h_ce:
	p <- 0
	load constant 6
	go to jx2_7
h_cf:
	p <- 0
	load constant 7
	go to jx2_7
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	.org @3770
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	.org @6000	; block @14: bytes d0-df, e0-ef, f0-ff
pf_35_39_12:
	p <- 7
	load constant 3
	load constant 5
	p <- 4
	load constant 3
	load constant 9
	return
pf_35_66_12:
	p <- 7
	load constant 3
	load constant 5
	p <- 4
	load constant 6
	load constant 6
	return
pf_61_23_12:
	p <- 7
	load constant 6
	load constant 1
	p <- 4
	load constant 2
	load constant 3
	return
h_da:
	p <- 0
	load constant 8
	go to jx2_14
	.org @6036
jx_14:
jx3_14:
	p <- 13
	a + 1 -> a[p]
jx2_14:
	p <- 13
	a + 1 -> a[p]
jx1_14:
	p <- 13
	a + 1 -> a[p]
	p <- 13
	load constant 4
	p <- 13
	if a >= c[p]
	  then go to jxw_14
jxd_14:
	p <- 13
	load constant 10
	p <- 13
	a + c -> a[p]
	rotate left a
	rotate left a
	p <- 1
	a exchange c[p]
	go to pf_62_63_12
jxw_14:
	p <- 13
	load constant 4
	p <- 13
	a - c -> a[p]
	p <- 13
	go to jxd_14
pf_61_63_12:
	p <- 7
	load constant 6
	load constant 1
	p <- 4
	load constant 6
	load constant 3
	return
pf_62_63_12:
	p <- 7
	load constant 6
	load constant 2
	p <- 4
	load constant 6
	load constant 3
	return
hr_d0:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_63_12
hr_e0:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_35_39_12
hr_f0:
	shift right a[x]
	p <- 0
	a exchange c[p]
	go to pf_61_63_12
pf_63_12:
	p <- 4
	load constant 6
	load constant 3
	return
h_db:
	p <- 0
	load constant 9
	go to jx2_14
h_dc:
	p <- 0
	load constant 0
	go to jx3_14
h_dd:
	p <- 0
	load constant 1
	go to jx3_14
h_de:
	p <- 0
	load constant 2
	go to jx3_14
h_df:
	p <- 0
	load constant 3
	go to jx3_14
h_ea:
	p <- 0
	load constant 4
	go to jx3_14
h_eb:
	p <- 0
	load constant 5
	go to jx3_14
h_ec:
	p <- 0
	load constant 6
	go to jx3_14
h_ed:
	p <- 0
	load constant 7
	go to jx3_14
h_ee:
	p <- 0
	load constant 8
	go to jx3_14
h_ef:
	p <- 0
	load constant 9
	go to jx3_14
h_fa:
	p <- 0
	load constant 6
	go to pf_61_23_12
h_fb:
	p <- 0
	load constant 7
	go to pf_61_23_12
h_fc:
	p <- 0
	load constant 8
	go to pf_61_23_12
h_fd:
	p <- 0
	load constant 9
	go to pf_61_23_12
h_fe:
	p <- 0
	load constant 5
	go to pf_35_66_12
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	go to hr_d0
	go to hr_d0
	go to hr_d0
	go to hr_d0
	go to hr_d0
	go to hr_d0
	go to hr_d0
	go to hr_d0
	go to hr_d0
	go to hr_d0
	go to h_da
	go to h_db
	go to h_dc
	go to h_dd
	go to h_de
	go to h_df
	go to hr_e0
	go to hr_e0
	go to hr_e0
	go to hr_e0
	go to hr_e0
	go to hr_e0
	go to hr_e0
	go to hr_e0
	go to hr_e0
	go to hr_e0
	go to h_ea
	go to h_eb
	go to h_ec
	go to h_ed
	go to h_ee
	go to h_ef
	go to hr_f0
	go to hr_f0
	go to hr_f0
	go to hr_f0
	go to hr_f0
	go to hr_f0
	go to hr_f0
	go to hr_f0
	go to hr_f0
	go to hr_f0
	go to h_fa
	go to h_fb
	go to h_fc
	go to h_fd
	go to h_fe
	go to h_ff
	.org @6400	; block @15: bytes (none)
pf_45_66_13:
	p <- 7
	load constant 4
	load constant 5
	p <- 4
	load constant 6
	load constant 6
	return
h_ff:
	p <- 0
	load constant 5
	go to pf_45_66_13
	.org @7000	; block @16: the table of the high digits (the builder is 95c-dsp.asm)
	go to st_4
	go to st_4
	go to st_4
	go to st_5
	go to st_5
	go to st_6
	go to st_6
	go to st_6
	go to st_6
	go to st_7
	go to st_7
	go to st_7
	go to st_7
	go to st_14
	go to st_14
	go to st_14
st_4:	shift left a[x]	; A[2:1] = the byte again
	delayed rom @4
	a -> rom address
st_5:	shift left a[x]	; A[2:1] = the byte again
	delayed rom @5
	a -> rom address
st_6:	shift left a[x]	; A[2:1] = the byte again
	delayed rom @6
	a -> rom address
st_7:	shift left a[x]	; A[2:1] = the byte again
	delayed rom @7
	a -> rom address
st_14:	shift left a[x]	; A[2:1] = the byte again
	delayed rom @14
	a -> rom address
