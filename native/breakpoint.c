/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Bank-aware debugger breakpoint text handling.  All breakpoint state
 * lives in the simulator (proc.c); see native/breakpoint.h. */
#include "breakpoint.h"
#include "v41_format.h"
#include "module_info.h"
#include "arch.h"
#include "platform.h"
#include "lite_features.h"
#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* HP-41 mainframe global labels, adapted from V41 (HP41Trace.cpp,
 * Copyright (c) 2001 Zharkoi Oleg, GPL-2.0-or-later, via V41 by Warren
 * Furlow); the same addresses appear in HP's VASM listing entries and
 * the MCODE Quick Reference "Mainframe Labels" table. */
#define GLOBAL_NAME_COUNT 792
static const struct { const char *name; uint16_t address; }
global_names[GLOBAL_NAME_COUNT] = {
  { "ADATE", 0x5b6e }, { "ALMCAT", 0x5806 }, { "ALMNOW", 0x5f38 }, { "ATIME", 0x5b67 },
  { "ATIME24", 0x5b5f }, { "CLK12", 0x52d7 }, { "CLK24", 0x52e2 }, { "CLKT", 0x52ea },
  { "CLKTD", 0x52f3 }, { "CLOCK", 0x5634 }, { "CORRECT", 0x5407 }, { "DATE", 0x5100 },
  { "DATE+", 0x52c1 }, { "DDAYS", 0x52c8 }, { "DMY", 0x5179 }, { "DOW", 0x5089 },
  { "MDY", 0x516e }, { "RCLAF", 0x5122 }, { "RCLSW", 0x5117 }, { "RUNSW", 0x5135 },
  { "SETAF", 0x5b01 }, { "SETDATE", 0x5423 }, { "SETIME", 0x540f }, { "SETSW", 0x5b44 },
  { "STOPSW", 0x5ce5 }, { "SW", 0x5560 }, { "T+X", 0x59fb }, { "TIME", 0x50ee },
  { "XYZALM", 0x5941 }, { "CLALMA", 0x5069 }, { "CLALMX", 0x52d0 }, { "CLRALMS", 0x507a },
  { "RCLALM", 0x5071 }, { "SWPT", 0x5061 }, { "SEL_T_A", 0x50e2 }, { "TSTMAP", 0x14a1 },
  { "XCAT", 0x0b80 }, { "ASCLCD", 0x2c5d }, { "ASCLCA", 0x2c5e }, { "ADRFCH", 0x0004 },
  { "GOTINT", 0x02f8 }, { "INTINT", 0x02fb }, { "R_P", 0x11c0 }, { "XCLSIG", 0x14b0 },
  { "XDEG", 0x171c }, { "OFF", 0x11c8 }, { "XGRAD", 0x1726 }, { "DEROVF", 0x08eb },
  { "XMSGPR", 0x056d }, { "XPACK", 0x2000 }, { "FSTIN", 0x14c2 }, { "LNC10_", 0x1aad },
  { "LNC10", 0x1aae }, { "GTAINC", 0x0304 }, { "NAMEA", 0x0ed9 }, { "PR3RT", 0x0edd },
  { "RG9LCD", 0x08ef }, { "BRT160", 0x1da8 }, { "RTJLBL", 0x14c9 }, { "ONE_BY_X", 0x11d6 },
  { "XRDN", 0x14bd }, { "BRT290", 0x1dac }, { "NFRST_PLUS", 0x0bee }, { "XROMNF", 0x2f6c },
  { "NAME20", 0x0ee6 }, { "GENLNK", 0x239a }, { "SEPXY", 0x14d2 }, { "LNC20", 0x1abd },
  { "CHK_NO_S1", 0x14d4 }, { "NAME21", 0x0ee9 }, { "P_R", 0x11dc }, { "XSIZE", 0x1795 },
  { "CHK_NO_S", 0x14d8 }, { "CHK_NO_S2", 0x14d9 }, { "NAME33", 0x0eef }, { "OUTLCD", 0x2c80 },
  { "PACK", 0x11e7 }, { "PAKEND", 0x20ac }, { "XNNROW", 0x0026 }, { "CLRSB2", 0x0c00 },
  { "MASK", 0x2c88 }, { "CLRSB3", 0x0c02 }, { "ERRAD", 0x14e2 }, { "PCTCH", 0x11ec },
  { "PARSE", 0x0c05 }, { "XROLLUP", 0x14e5 }, { "TBITMA", 0x2f7f }, { "TBITMP", 0x2f81 },
  { "XSTYON", 0x1411 }, { "INSSUB", 0x23b2 }, { "RDNSUB", 0x14e9 }, { "XX_EQ_Y", 0x1614 },
  { "XX_LE_0", 0x160d }, { "R_SUB", 0x14ed }, { "XX_NE_0", 0x1611 }, { "X_EQ_0", 0x130e },
  { "X_EQ_Y", 0x1314 }, { "AFORMT", 0x0628 }, { "PSE", 0x11fc }, { "NAME37", 0x0f09 },
  { "X_GT_Y", 0x1320 }, { "X_LT_0", 0x12e8 }, { "X_TO_2", 0x106b }, { "GTO_5", 0x29aa },
  { "X_XCHNG", 0x124c }, { "X_XCHNG_Y", 0x12fc }, { "LOAD3", 0x14fa }, { "Y_MINUS_X", 0x1421 },
  { "Y_TO_X", 0x102a }, { "GTBYT", 0x29b0 }, { "PROMPT", 0x1209 }, { "GTAI40", 0x0341 },
  { "GSUBS1", 0x23c9 }, { "GTBYTO", 0x29b2 }, { "BIGBRC", 0x004f }, { "R_D", 0x120e },
  { "NXBYT3", 0x29b7 }, { "SETSST", 0x17f9 }, { "NXBYTA", 0x29b9 }, { "ASRCH", 0x26c5 },
  { "GTBYTA", 0x29bb }, { "GOSUB0", 0x23d2 }, { "STOP", 0x1215 }, { "ADDONE", 0x1800 },
  { "GOL0", 0x23d0 }, { "BRT140", 0x1dec }, { "RUN_STOP", 0x1218 }, { "SRBMAP", 0x2fa5 },
  { "CALDSP", 0x29c3 }, { "GOL1", 0x23d9 }, { "AD2_10", 0x1807 }, { "PARS05", 0x0c34 },
  { "AD1_10", 0x1809 }, { "LN1_PLUS_X", 0x1220 }, { "DECAD", 0x29c7 }, { "AD2_13", 0x180c },
  { "DECADA", 0x29ca }, { "GOL2", 0x23e2 }, { "GOSUB1", 0x23db }, { "GOSUB2", 0x23e4 },
  { "INCAD", 0x29cf }, { "LASTX", 0x1228 }, { "INCADP", 0x29d1 }, { "GTFEN1", 0x20eb },
  { "INCAD2", 0x29d3 }, { "GTFEND", 0x20e8 }, { "GOL3", 0x23eb }, { "INCADA", 0x29d6 },
  { "GOSUB3", 0x23ed }, { "NAM40", 0x0f34 }, { "ENCP00", 0x0952 }, { "XROW1", 0x0074 },
  { "PAKSPC", 0x20f2 }, { "TXTLB1", 0x2fc6 }, { "PGMAON", 0x0956 }, { "RCL", 0x122e },
  { "RFDS55", 0x0949 }, { "XVIEW", 0x036f }, { "SUBONE", 0x1802 }, { "CHS", 0x123a },
  { "BRT200", 0x1e0f }, { "GSB000", 0x23fa }, { "INBYTP", 0x29e5 }, { "INBYT", 0x29e6 },
  { "SCROLL", 0x2cdc }, { "ROMH05", 0x066c }, { "SCROL0", 0x2cde }, { "INBYT1", 0x29ea },
  { "GSB256", 0x23fa }, { "GSB512", 0x23fa }, { "MSGDLY", 0x037c }, { "GSB768", 0x23fa },
  { "STMSGF", 0x037e }, { "INBYT0", 0x29e3 }, { "INBYTC", 0x29e4 }, { "NOREG9", 0x095e },
  { "PKIOAS", 0x2114 }, { "INSLIN", 0x29f4 }, { "RSTSEQ", 0x0384 }, { "INLIN2", 0x29f6 },
  { "CPGMHD", 0x067b }, { "XRTN", 0x2703 }, { "PI", 0x1242 }, { "RDN", 0x1252 },
  { "CLLCDE", 0x2cf0 }, { "CPGM10", 0x067f }, { "PR10RT", 0x0372 }, { "RSTKB", 0x0098 },
  { "RND", 0x1257 }, { "ROMH35", 0x0678 }, { "CLRLCD", 0x2cf6 }, { "DATOFF", 0x0390 },
  { "RSTMSC", 0x0392 }, { "OUTROM", 0x2fee }, { "ROMHED", 0x066a }, { "KEYOP", 0x068a },
  { "RST05", 0x009b }, { "ERROF", 0x00a2 }, { "ROLLUP", 0x1260 }, { "RSTMS0", 0x038e },
  { "MP2_10", 0x184d }, { "TRC30", 0x1e38 }, { "MP1_10", 0x184f }, { "LN10", 0x1b45 },
  { "KYOPCK", 0x0693 }, { "MP2_13", 0x1852 }, { "NBYTAB", 0x2d06 }, { "NXTBYT", 0x2d07 },
  { "NBYTA0", 0x2d04 }, { "NFRNC", 0x00a5 }, { "SIGMA_PLUS", 0x126d }, { "NXBYTO", 0x2d0b },
  { "INSHRT", 0x2a17 }, { "STOPS", 0x03a7 }, { "APPEND", 0x2d0e }, { "NAM44_", 0x0f7d },
  { "NM44_5", 0x0f7e }, { "RAK06", 0x0c7f }, { "PSESTP", 0x03ac }, { "SEARC1", 0x2434 },
  { "ALPDEF", 0x03ae }, { "APNDNW", 0x2d14 }, { "ERRIGN", 0x00bb }, { "PARSDE", 0x0c90 },
  { "MPY150", 0x1865 }, { "COS", 0x127c }, { "PARS56", 0x0c93 }, { "RSTMS1", 0x0390 },
  { "END2", 0x03b6 }, { "NFRSIG", 0x00c2 }, { "SNR10", 0x243f }, { "NFRENT", 0x00c4 },
  { "SHF10", 0x186d }, { "BAKDE", 0x09a5 }, { "NFRKB", 0x00c7 }, { "NRM10", 0x1870 },
  { "END3", 0x03be }, { "NRM12", 0x1872 }, { "NFRKB1", 0x00c6 }, { "NFRX", 0x00cc },
  { "NRM11", 0x1871 }, { "CLRREG", 0x2155 }, { "RSTSQ", 0x0385 }, { "RTN30", 0x272f },
  { "DATENT", 0x2d2c }, { "ROW12", 0x2743 }, { "RTN", 0x125c }, { "CLCTMG", 0x03c9 },
  { "MOVREG", 0x215c }, { "XLN1_PLUS_X", 0x1b73 }, { "PUTREG", 0x215e }, { "SCI", 0x1265 },
  { "SEARCH", 0x2433 }, { "NFRXY", 0x00da }, { "NAME4A", 0x0fa4 }, { "NRM13", 0x1884 },
  { "SF", 0x1269 }, { "XCOPY", 0x2165 }, { "ALCL00", 0x06c9 }, { "QUTCAT", 0x03d5 },
  { "SHF40", 0x186c }, { "SIGMA_MINUS", 0x1271 }, { "NAME4D", 0x0fac }, { "DROPST", 0x00e4 },
  { "STAYON", 0x12a3 }, { "ONE_BY_X13", 0x188e }, { "INEX", 0x2a4a }, { "ONE_BY_X10", 0x188b },
  { "SIGREG", 0x1277 }, { "FILLXL", 0x00ea }, { "ERRRAM", 0x2172 }, { "XDSE", 0x159f },
  { "PACH4", 0x03e2 }, { "NFRPR", 0x00ee }, { "SIN", 0x1288 }, { "DV2_10", 0x1898 },
  { "DAT106", 0x2d4c }, { "DV1_10", 0x189a }, { "NFRC", 0x00f1 }, { "NFRPU", 0x00f0 },
  { "DV2_13", 0x189d }, { "ROW0", 0x2766 }, { "NFRFST", 0x00f7 }, { "PACH10", 0x03ec },
  { "PARS75", 0x0ccd }, { "SIZE", 0x1292 }, { "STO_MINUS", 0x12b9 }, { "SNR12", 0x2441 },
  { "DIV110", 0x18a5 }, { "DSPLN_", 0x0fc7 }, { "IN3B", 0x2a65 }, { "PACH11", 0x03f5 },
  { "DIV15", 0x18a9 }, { "ERRPR", 0x2184 }, { "STO_DIVIDE", 0x12c1 }, { "BAKAPH", 0x09e3 },
  { "SNROM", 0x2400 }, { "NFRNIO", 0x0106 }, { "DIV120", 0x18af }, { "RUNING", 0x0108 },
  { "PACH12", 0x03fc }, { "SQRT", 0x1298 }, { "SST", 0x129e }, { "POWER_OF_10", 0x12ca },
  { "INSTR", 0x2a73 }, { "STBT30", 0x2fe0 }, { "STBT31", 0x2fe5 }, { "GOLNGH", 0x0fd9 },
  { "GOLONG", 0x0fda }, { "TONE", 0x12d0 }, { "RAK60", 0x06fa }, { "GOSUBH", 0x0fdd },
  { "GOSUB", 0x0fde }, { "SQR10", 0x18be }, { "INTXC", 0x2a7d }, { "VIEW", 0x12d6 },
  { "PAR111", 0x0ced }, { "SQR13", 0x18c1 }, { "ERR0", 0x18c3 }, { "DAT231", 0x2d77 },
  { "RUNNK", 0x011d }, { "X_NE_0", 0x12dc }, { "STOPSB", 0x03a9 }, { "RAK70", 0x070a },
  { "PAR112", 0x0cf5 }, { "GT3DBT", 0x0feb }, { "STO_MULT", 0x12a8 }, { "X_NE_Y", 0x12e2 },
  { "LINNUM", 0x2a8b }, { "STO_PLUS", 0x12b0 }, { "TAN", 0x1282 }, { "TEXT", 0x2caf },
  { "TONSTF", 0x0054 }, { "LINNM1", 0x2a90 }, { "BKROM2", 0x2a91 }, { "TOREC", 0x1e75 },
  { "LINN1A", 0x2a93 }, { "TRCS10", 0x1e57 }, { "TRG100", 0x1e78 }, { "TXTLBL", 0x2fc7 },
  { "X_LE_0", 0x12ef }, { "XASN", 0x276a }, { "XAVIEW", 0x0364 }, { "XCUTB1", 0x0091 },
  { "XCUTEB", 0x0090 }, { "LN560", 0x1bd3 }, { "XEND", 0x2728 }, { "X_LE_Y", 0x12f6 },
  { "DAT260", 0x2d94 }, { "XGA00", 0x248d }, { "STOST0", 0x013b }, { "XX_LT_Y", 0x15ef },
  { "DAT280", 0x2d98 }, { "ABTSEQ", 0x0d12 }, { "TRG240", 0x1ed1 }, { "DAT300", 0x2d9b },
  { "XISG", 0x15a0 }, { "ABTS10", 0x0d16 }, { "XPRMPT", 0x03a0 }, { "XFT100", 0x18ec },
  { "XGI57", 0x24c1 }, { "XROM", 0x2faf }, { "DAT320", 0x2da2 }, { "XSIGN", 0x0ff4 },
  { "XX_GT_0", 0x15f1 }, { "X_LT_Y", 0x1308 }, { "XGI", 0x24c7 }, { "PMUL", 0x1be9 },
  { "TRGSET", 0x21d4 }, { "PARA06", 0x0d22 }, { "XX_GT_Y", 0x15f8 }, { "XRND", 0x0a2f },
  { "ASN15", 0x27c2 }, { "XX_LE_Y", 0x1601 }, { "XX_EQ_0", 0x1606 }, { "XX_LT_0", 0x15fa },
  { "PATCH1", 0x21dc }, { "ROUND", 0x0a35 }, { "XX_LE_0A", 0x1609 }, { "XY_TO_X", 0x1b11 },
  { "X_BY_Y13", 0x1893 }, { "PATCH2", 0x21e1 }, { "ASN20", 0x27cc }, { "X_GT_0", 0x131a },
  { "NOPRT", 0x015b }, { "XGI07", 0x24da }, { "OFSHFT", 0x0749 }, { "DROWSY", 0x0160 },
  { "DRSY05", 0x0161 }, { "SAVRTN", 0x27d3 }, { "GTSRCH", 0x24df }, { "SAVR10", 0x27d5 },
  { "XGOIND", 0x1323 }, { "NOSKP", 0x1619 }, { "DOSRC1", 0x24e3 }, { "DOSRCH", 0x24e4 },
  { "HMS_PLUS", 0x1032 }, { "XEQ", 0x1328 }, { "OFFSHF", 0x0750 }, { "PATCH5", 0x21f3 },
  { "DEC", 0x132b }, { "SAVRC", 0x27df }, { "RSTANN", 0x0759 }, { "PARA60", 0x0d35 },
  { "ANN_14", 0x075b }, { "ANNOUT", 0x075c }, { "DRSY25", 0x0173 }, { "IORUN", 0x27e4 },
  { "PARA75", 0x0d49 }, { "XX_NE_Y", 0x1629 }, { "OCT", 0x1330 }, { "STSCR_", 0x1920 },
  { "SIGN", 0x1337 }, { "STSCR", 0x1922 }, { "MSGAD", 0x1c18 }, { "HMS_MINUS", 0x1045 },
  { "PARA61", 0x0d37 }, { "AON", 0x133c }, { "DOSKP", 0x1631 }, { "LSWKUP", 0x0180 },
  { "PLUS", 0x104a }, { "EXSCR", 0x192a }, { "RMCK15", 0x27f4 }, { "WKUP10", 0x0184 },
  { "MSGDE", 0x1c22 }, { "MOD", 0x104f }, { "AOFF", 0x1345 }, { "PATCH3", 0x21ee },
  { "XGTO", 0x2505 }, { "RCSCR_", 0x1932 }, { "MINUS", 0x1054 }, { "BSTE2", 0x2af2 },
  { "DF150", 0x0482 }, { "PATCH6", 0x1c06 }, { "MODE", 0x134d }, { "DF160", 0x0485 },
  { "MODE1", 0x134f }, { "ROW940", 0x0487 }, { "INTFRC", 0x193b }, { "DRSY51", 0x0194 },
  { "DRSY50", 0x0190 }, { "XGNN10", 0x2512 }, { "NXLDEL", 0x2afd }, { "PCT", 0x1061 },
  { "PARSEB", 0x0d6d }, { "XCF", 0x164d }, { "MSGNE", 0x1c38 }, { "FORMAT", 0x0a7b },
  { "MSGML", 0x1c2d }, { "FLGANN", 0x1651 }, { "MSGNL", 0x1c3c }, { "MULTIPLY", 0x105c },
  { "NXLSST", 0x2af7 }, { "SINFRA", 0x194a }, { "PATCH9", 0x1c03 }, { "PUTPCL", 0x2af3 },
  { "RCSCR", 0x1934 }, { "DIVIDE", 0x106f }, { "PR14RT", 0x1365 }, { "MSGPR", 0x1c43 },
  { "RMCK05", 0x27ec }, { "DAT400", 0x2e05 }, { "RMCK10", 0x27f3 }, { "ROMCHK", 0x27e6 },
  { "ABS", 0x1076 }, { "NXLIN", 0x2b14 }, { "INBCHS", 0x2e0a }, { "DSWKUP", 0x01ad },
  { "INBYTJ", 0x2e0c }, { "MSGOF", 0x1c4f }, { "XR_S", 0x079d }, { "ACOS", 0x107d },
  { "DAT500", 0x2e10 }, { "SUMCK2", 0x1669 }, { "LDSST0", 0x0797 }, { "DEROW", 0x04ad },
  { "MSGWR", 0x1c56 }, { "WKUP25", 0x01ba }, { "CHKADR", 0x166e }, { "AGTO", 0x1085 },
  { "DERW00", 0x04b2 }, { "ERRDE", 0x282d }, { "MOD10", 0x195c }, { "GTLNKA", 0x2247 },
  { "NXL1B", 0x2b23 }, { "MSGTA", 0x1c5f }, { "ARCL", 0x108c }, { "NXLINA", 0x2b1f },
  { "CAT3", 0x1383 }, { "MSGYES", 0x1c62 }, { "GTLINK", 0x224e }, { "MSGNO", 0x1c64 },
  { "ASHF", 0x1092 }, { "MSGRAM", 0x1c67 }, { "P6RTN", 0x1670 }, { "PARB40", 0x0d99 },
  { "MSGROM", 0x1c6a }, { "MSG", 0x1c6b }, { "ASIN", 0x1098 }, { "MSGA", 0x1c6c },
  { "ROW933", 0x0467 }, { "SERR", 0x24e8 }, { "CHKAD4", 0x1686 }, { "MSGE", 0x1c71 },
  { "ASN", 0x109e }, { "SHIFT", 0x1348 }, { "SINFR", 0x1947 }, { "MSGX", 0x1c75 },
  { "DTOR", 0x1981 }, { "RUN", 0x07c2 }, { "ASTO", 0x10a4 }, { "SKPLIN", 0x2af9 },
  { "SKP", 0x162e }, { "IND", 0x0db2 }, { "SUMCHK", 0x1667 }, { "TEN_TO_X", 0x1bf8 },
  { "ATAN", 0x10aa }, { "TRG430", 0x1f5b }, { "MSG105", 0x1c80 }, { "FIX57", 0x0ac3 },
  { "NXLCHN", 0x2b49 }, { "RTOD", 0x198c }, { "ROLBAK", 0x2e42 }, { "TOOCT", 0x1f79 },
  { "AVIEW", 0x10b2 }, { "NWGOOS", 0x07d4 }, { "SIGMA", 0x1c88 }, { "AXEQ", 0x10b5 },
  { "LD90", 0x1995 }, { "MSG110", 0x1c86 }, { "UPLINK", 0x2235 }, { "IND21", 0x0dc4 },
  { "OPROMT", 0x2e4c }, { "BEEP", 0x10bb }, { "DF200", 0x04e7 }, { "RW0110", 0x04e9 },
  { "WKUP70", 0x01f5 }, { "PI_BY_2", 0x199a }, { "INTARG", 0x07e1 }, { "STFLGS", 0x16a7 },
  { "BST", 0x10c2 }, { "NXLIN3", 0x2b5f }, { "TRC10", 0x19a1 }, { "AJ3", 0x0dd0 },
  { "NXL3B2", 0x2b63 }, { "NOTFIX", 0x0add }, { "CAT", 0x10c8 }, { "AJ2", 0x0dd4 },
  { "TXRW10", 0x04f6 }, { "RW0141", 0x04f1 }, { "CF", 0x10cc }, { "STOLCC", 0x2e5b },
  { "CLRPGM", 0x228c }, { "INLIN", 0x2876 }, { "APHST_", 0x2e62 }, { "CLA", 0x10d1 },
  { "MEMCHK", 0x0205 }, { "XTOHRS", 0x19b2 }, { "MESSL", 0x07ef }, { "ENLCD", 0x07f6 },
  { "XSCI", 0x16c0 }, { "MIDDIG", 0x0de0 }, { "STORFC", 0x07e8 }, { "TXTROM", 0x04f5 },
  { "NXLTX", 0x2b77 }, { "STO", 0x10da }, { "TXTROW", 0x04f2 }, { "TXTSTR", 0x04f6 },
  { "WKUP21", 0x01a7 }, { "GTRMAD", 0x0800 }, { "CLDSP", 0x10e0 }, { "WKUP80", 0x01ff },
  { "XARCL", 0x1696 }, { "GCPKC", 0x2b80 }, { "XBST", 0x2250 }, { "XCUTE", 0x015b },
  { "XEQC01", 0x24ea }, { "CLP", 0x10e7 }, { "STK", 0x0df3 }, { "XBEEP", 0x16d1 },
  { "DELNNN", 0x22a8 }, { "CHKRPC", 0x0222 }, { "GCPKC0", 0x2b89 }, { "CLREG", 0x10ed },
  { "ROW120", 0x0519 }, { "STK00", 0x0dfa }, { "TODEC", 0x1fb3 }, { "TONE7X", 0x16db },
  { "XDELET", 0x22af }, { "CLSIG", 0x10f3 }, { "STATCK", 0x1cc8 }, { "STK04", 0x0e00 },
  { "TONEB", 0x16dd }, { "XFS", 0x1645 }, { "XGNN12", 0x2514 }, { "CLST", 0x10f9 },
  { "ROW11", 0x25ad }, { "COLDST", 0x0232 }, { "XGNN40", 0x255d }, { "XRS45", 0x07be },
  { "XSF", 0x164a }, { "SETQ_P", 0x0b15 }, { "XSGREG", 0x1659 }, { "CLX", 0x1101 },
  { "XCLX1", 0x1102 }, { "XSST", 0x2260 }, { "XTONE", 0x16de }, { "XXEQ", 0x252f },
  { "CHSA", 0x1cda }, { "LDD_P_", 0x0b1d }, { "CHSA1", 0x1cdc }, { "COPY", 0x1109 },
  { "HMSDV", 0x19e5 }, { "FCNTBL", 0x1400 }, { "ADD1", 0x1ce0 }, { "HMSMP", 0x19e7 },
  { "D_R", 0x110e }, { "ADD2", 0x1ce3 }, { "DSPCRG", 0x0b26 }, { "STBT10", 0x2ea3 },
  { "GTACOD", 0x1fdb }, { "LDDP10", 0x0b1e }, { "DEG", 0x1114 }, { "DGENS8", 0x0836 },
  { "DIGENT", 0x0837 }, { "GETXY", 0x1ceb }, { "GCP112", 0x2bb5 }, { "GETY", 0x1ced },
  { "GETXSQ", 0x1cee }, { "GETX", 0x1cef }, { "AVAIL", 0x28c4 }, { "GETN", 0x1cea },
  { "TGSHF1", 0x1fe7 }, { "AVAILA", 0x28c7 }, { "DSPCA", 0x0b35 }, { "GCPK05", 0x2bbe },
  { "GCPK04", 0x2bbc }, { "GETYSQ", 0x1cec }, { "DEL", 0x1124 }, { "FDIGIT", 0x0e2f },
  { "GETLIN", 0x1419 }, { "DELETE", 0x1127 }, { "GRAD", 0x111a }, { "LNSUB", 0x19f9 },
  { "APND_", 0x1ff3 }, { "EXP10", 0x1a0a }, { "APND10", 0x1ff5 }, { "DFKBCK", 0x0559 },
  { "EXP13", 0x1a0d }, { "DSE", 0x112d }, { "DECMPL", 0x2ec2 }, { "APNDDG", 0x1ffa },
  { "END", 0x1132 }, { "XBAR_", 0x1d07 }, { "OVFL10", 0x1429 }, { "DFRST9", 0x0561 },
  { "BSTEP", 0x28de }, { "DFILLF", 0x0563 }, { "XRAD", 0x1722 }, { "PACKE", 0x2002 },
  { "NEXT1", 0x0e45 }, { "DCPL00", 0x2ec3 }, { "SD", 0x1d10 }, { "CAT2", 0x0b53 },
  { "ENTER", 0x113e }, { "DFRST8", 0x0562 }, { "DEGDO", 0x172a }, { "ERR120", 0x22ff },
  { "EXP400", 0x1a21 }, { "BSTEPA", 0x28eb }, { "ENG", 0x1135 }, { "NEXT", 0x0e50 },
  { "FNDEND", 0x1730 }, { "E_TO_X", 0x1147 }, { "DELLIN", 0x2306 }, { "CLR", 0x1733 },
  { "ERR110", 0x22fb }, { "ERROR", 0x22f5 }, { "ERRSUB", 0x22e8 }, { "ADVNCE", 0x114d },
  { "FDIG20", 0x0e3d }, { "INCGT2", 0x0286 }, { "LNSUB_MINUS", 0x19f8 }, { "NEXT2", 0x0e48 },
  { "NEXT3", 0x0e4b }, { "NROOM3", 0x28c2 }, { "FACT", 0x1154 }, { "PACKN", 0x2000 },
  { "PCKDUR", 0x16fc }, { "PR15RT", 0x22df }, { "RAD", 0x111f }, { "SGTO19", 0x25c9 },
  { "FC", 0x115a }, { "DF060", 0x0587 }, { "PTLINK", 0x231a }, { "PTLNKA", 0x231b },
  { "XASHF", 0x1748 }, { "LEFTJ", 0x2bf7 }, { "NULT_", 0x0e65 }, { "SAROM", 0x260d },
  { "SSTBST", 0x22dd }, { "BSTE", 0x290b }, { "E_TO_X_MIN1", 0x1163 }, { "PTBYTA", 0x2323 },
  { "PTLNKB", 0x2321 }, { "TOGSHF", 0x1fe5 }, { "TONE7", 0x1716 }, { "XBAR", 0x1cfe },
  { "PTBYTP", 0x2328 }, { "DEEXP", 0x088c }, { "FC_C", 0x116b }, { "EXP710", 0x1a4c },
  { "PUTPCD", 0x232c }, { "ROW10", 0x02a6 }, { "FIXEND", 0x2918 }, { "EXP720", 0x1a50 },
  { "XASTO", 0x175c }, { "ARGOUT", 0x2c10 }, { "FIX", 0x1171 }, { "MEMLFT", 0x05a1 },
  { "NULT_3", 0x0e7c }, { "GTCNTR", 0x0b8d }, { "BLINK1", 0x0899 }, { "DCPLRT", 0x2f0b },
  { "BLINK", 0x0899 }, { "DCRT10", 0x2f0d }, { "FRAC", 0x117c }, { "FLINKP", 0x2925 },
  { "INT", 0x1177 }, { "FLINKA", 0x2927 }, { "FLINK", 0x2928 }, { "FLINKM", 0x2929 },
  { "EXP500", 0x1a61 }, { "FS", 0x1182 }, { "NULT_5", 0x0e8f }, { "ERRTA", 0x2f17 },
  { "NLT000", 0x0e91 }, { "CNTLOP", 0x0b9d }, { "FS_C", 0x1188 }, { "INPTDG", 0x08a0 },
  { "P10RTN", 0x02ac }, { "BLANK", 0x05b7 }, { "DERUN", 0x08ad }, { "CHRLCD", 0x05b9 },
  { "AOUT15", 0x2c2b }, { "CHKFUL", 0x05ba }, { "FIND_NO_1", 0x1775 }, { "DIGST_", 0x08b2 },
  { "GTOL", 0x118c }, { "HMS_H", 0x1193 }, { "GTO", 0x1191 }, { "NLT020", 0x0ea0 },
  { "ALLOK", 0x02cd }, { "BRTS10", 0x1d6b }, { "PAK200", 0x2055 }, { "H_HMS", 0x1199 },
  { "PTBYTM", 0x2921 }, { "PROMFC", 0x05c7 }, { "PUTPCA", 0x2339 }, { "PUTPCF", 0x2331 },
  { "ISG", 0x119e }, { "NLT040", 0x0eaa }, { "PROMF1", 0x05cb }, { "R_SCAT", 0x0bb7 },
  { "PUTPCX", 0x232f }, { "PUTPC", 0x2337 }, { "BSTCAT", 0x0bba }, { "LBL", 0x11a4 },
  { "LN", 0x11a6 }, { "PROMF2", 0x05d3 }, { "GETPC", 0x2950 }, { "ERRNE", 0x02e0 },
  { "GETPCA", 0x2952 }, { "LNAP", 0x1a8a }, { "BCDBIN", 0x02e3 }, { "CAT1", 0x0bc3 },
  { "BRT100", 0x1d80 }, { "LOG", 0x11ac }, { "REGLFT", 0x059a }, { "GTONN", 0x2959 },
  { "STDEV", 0x11b2 }, { "RSTST", 0x08a7 }, { "SARO21", 0x2640 }, { "SARO22", 0x2641 },
  { "SIZSUB", 0x1797 }, { "SKPDEL", 0x2349 }, { "XECROM", 0x2f4a }, { "MEAN", 0x11b9 },
  { "SSTCAT", 0x0bb4 }, { "NULTST", 0x0ec6 }, { "GENNUM", 0x05e8 }, { "TOPOL", 0x1d49 },
};

bool np_breakpoint_lookup_name(const char *name, addr_t *address) {
  if (!name || !*name)
    return false;
  for (unsigned i = 0; NP_HAS_NUT && i < GLOBAL_NAME_COUNT; i++)
    if (global_names[i].name[0] &&
        strcasecmp(global_names[i].name, name) == 0) {
      if (address)
        *address = global_names[i].address;
      return true;
    }
  return false;
}

static bool label_for_address(addr_t address, const char **name) {
  for (unsigned i = 0; NP_HAS_NUT && i < GLOBAL_NAME_COUNT; i++)
    if (global_names[i].address == address) {
      *name = global_names[i].name;
      return true;
    }
  return false;
}

static bool parse_digits(const char *s, unsigned radix, addr_t *out) {
  if (!*s)
    return false;
  unsigned long v = 0;
  for (; *s; s++) {
    unsigned d = isdigit((unsigned char)*s) ? *s - '0'
                 : radix == 16 && tolower((unsigned char)*s) >= 'a' &&
                       tolower((unsigned char)*s) <= 'f'
                     ? tolower((unsigned char)*s) - 'a' + 10
                     : 99;
    if (d >= radix)
      return false;
    v = v * radix + d;
    if (v > 0xffff)
      return false;
  }
  *out = (addr_t)v;
  return true;
}

bool np_breakpoint_label(addr_t address, const char **name) {
  return label_for_address(address, name);
}

/* global labels exist only on Coconut (HP-41) models */
static bool name_labels_available(np_app *a) {
  return a && a->sim &&
         calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT;
}

bool np_breakpoint_parse(np_app *a, const char *text, int *bank,
                         addr_t *address) {
  if (!a || !a->sim || !text || !bank || !address)
    return false;
  const char *s = text;
  while (*s == ' ')
    s++;
  int bank_value = SIM_BP_ANY_BANK;
  const char *hash = strchr(s, '#');
  if (hash) {
    long b;
    char *end = NULL;
    b = strtol(s, &end, 10);
    if (end != hash || b < 1 || b > 4)
      return false; /* malformed or out-of-range bank: rejected */
    bank_value = (int)(b - 1);
    s = hash + 1;
  }
  size_t len = strlen(s);
  if (!len)
    return false;
  if (*s == '@') {
    if (!np_module_resolve(a, s + 1, &bank_value, address)) return false;
    *bank = bank_value;
    return true;
  }
  if (len && s[len - 1] == 'o' && strspn(s,"01234567") == len-1) { /* strict octal with trailing o */
    char oct[16];
    if (len - 1 >= sizeof oct)
      return false;
    memcpy(oct, s, len - 1);
    oct[len - 1] = '\0';
    if (!parse_digits(oct, 8, address))
      return false;
  } else if (parse_digits(s, 16, address)) {
    /* hexadecimal */
  } else if (name_labels_available(a) &&
             np_breakpoint_lookup_name(s, address)) {
    /* a name keeps an explicit bank qualifier; plain names are
     * wildcard (mainframe pages are single-bank in practice) */
    if (bank_value == SIM_BP_ANY_BANK && !hash)
      bank_value = SIM_BP_ANY_BANK;
  } else if (!np_module_resolve(a,s,&bank_value,address))
    return false;
  if (*address >= (addr_t)(unsigned)sim_get_max_rom_addr(a->sim))
    return false;
  *bank = bank_value;
  return true;
}

/* Current PC composed the way the simulator's breakpoint matcher sees
 * it; used for the empty-text form. */
bool np_debug_pc(np_app *a, addr_t *address) {
  if (!a || !a->sim || !address) return false;
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  if (!cpu)
    return false;
  int pc = sim_find_register(a->sim, cpu, "pc");
  if (pc < 0)
    return sim_current_pc(a->sim, address);
  uint64_t v = 0, group = 0, rom = 0;
  if (!sim_read_register(a->sim, cpu, pc, 0, &v))
    return false;
  if (calcdef_get_arch(sim_get_calcdef(a->sim)) == ARCH_CLASSIC) {
    int r;
    r = sim_find_register(a->sim, cpu, "group");
    if (r >= 0)
      sim_read_register(a->sim, cpu, r, 0, &group);
    r = sim_find_register(a->sim, cpu, "rom");
    if (r >= 0)
      sim_read_register(a->sim, cpu, r, 0, &rom);
    *address = (addr_t)((group << 11) | (rom << 8) | (v & 0xff));
  } else
    *address = (addr_t)v;
  /* compare wide: max_rom_addr is 65536 on the HP-41, which truncates
   * to 0 when cast to a 16-bit addr_t */
  return (unsigned long long)*address <
         (unsigned long long)sim_get_max_rom_addr(a->sim);
}

bool np_breakpoint_set(np_app *a, const char *text) {
  if (!a || !a->sim)
    return false;
  while (text && *text == ' ')
    text++;
  if (!text || !*text) { /* empty: current PC in its effective bank */
    addr_t address;
    if (!np_debug_pc(a, &address))
      return false;
    sim_set_breakpoint_bank(a->sim, address,
                            (int)sim_effective_rom_bank(a->sim, address));
    return true;
  }
  int bank;
  addr_t address;
  if (!np_breakpoint_parse(a, text, &bank, &address))
    return false;
  int before = sim_breakpoint_count(a->sim);
  sim_set_breakpoint_bank(a->sim, address, bank);
  /* reject silent no-ops (list full, address out of range): verify the
   * entry is really present now */
  for (int i = sim_breakpoint_count(a->sim) - 1; i >= 0; i--) {
    addr_t ea;
    int eb;
    bool ee;
    if (sim_breakpoint_get(a->sim, i, &ea, &eb, &ee) && ea == address &&
        eb == bank)
      return true;
  }
  (void)before;
  return false;
}

bool np_breakpoint_format(np_app *a, int index, char *buf, size_t len) {
  if (!a || !a->sim || !buf || !len)
    return false;
  addr_t address;
  int bank;
  bool enabled;
  if (!sim_breakpoint_get(a->sim, index, &address, &bank, &enabled))
    return false;
  size_t used = 0;
  int n;
  if (name_labels_available(a)) {
    /* HP-41: V41 breakpoint list line (Dialogs.cpp LoadListBox), e.g.
       "5100: 2D9168 [DATE]  GSUBNC 5AB6" or "2#5100: 0CA   C=B WPT". V41 has
       no all-bank breakpoint; that one shows bank 1 and says so. */
    bool any = bank == SIM_BP_ANY_BANK;
    if (!np_v41_breakpoint_line(a, any ? 0 : bank, address, false, buf, len))
      return false;
    used = strlen(buf);
    if (any) {
      n = snprintf(buf + used, len - used, "%s", " (all banks)");
      if (n < 0 || (size_t)n >= len - used)
        return false;
      used += (size_t)n;
    }
  } else {
    if (bank == SIM_BP_ANY_BANK)
      n = snprintf(buf, len, "%04x", address);
    else
      n = snprintf(buf, len, "%d#%04x", bank + 1, address);
    if (n < 0 || (size_t)n >= len)
      return false;
    used = (size_t)n;
  }
  if (!enabled) {
    n = snprintf(buf + used, len - used, "%s", " (disabled)");
    if (n < 0 || (size_t)n >= len - used)
      return false;
  }
  return true;
}

bool np_breakpoint_lod_import(np_app *a, unsigned enabled, unsigned val) {
  if (!a || !a->sim || val > 0x3ffff || enabled > 1)
    return false;
  unsigned bank = (val >> 16) & 0x3;
  addr_t address = (addr_t)(val & 0xffff);
  /* compare wide: max_rom_addr is 65536 on the HP-41 */
  if ((unsigned long long)address >=
      (unsigned long long)sim_get_max_rom_addr(a->sim))
    return false;
  if (sim_breakpoint_count(a->sim) >= SIM_BP_MAX)
    return false;
  sim_set_breakpoint_bank(a->sim, address, (int)bank);
  if (!enabled)
    for (int i = sim_breakpoint_count(a->sim) - 1; i >= 0; i--) {
      addr_t ea;
      int eb;
      bool ee;
      if (sim_breakpoint_get(a->sim, i, &ea, &eb, &ee) && ea == address &&
          eb == (int)bank) {
        sim_breakpoint_set_enabled(a->sim, i, false);
        break;
      }
    }
  /* verify the record is really present */
  for (int i = sim_breakpoint_count(a->sim) - 1; i >= 0; i--) {
    addr_t ea;
    int eb;
    bool ee;
    if (sim_breakpoint_get(a->sim, i, &ea, &eb, &ee) && ea == address &&
        eb == (int)bank && (ee == (enabled != 0)))
      return true;
  }
  return false;
}

size_t np_breakpoint_lod_export(np_app *a, char *buf, size_t len) {
  if (!a || !a->sim || !buf || !len) return SIZE_MAX;
  buf[0] = 0;
  sim_breakpoint_t entries[SIM_BP_MAX];
  unsigned count = 0;
  bool master = sim_breakpoints_enabled(a->sim);
  for (int i = 0; i < sim_breakpoint_count(a->sim); i++) {
    addr_t address; int bank; bool enabled;
    if (!sim_breakpoint_get(a->sim,i,&address,&bank,&enabled)) return SIZE_MAX;
    int first=bank==SIM_BP_ANY_BANK?0:bank, last=bank==SIM_BP_ANY_BANK?3:bank;
    for(int b=first;b<=last;b++) {
      unsigned j=0;
      while(j<count&&(entries[j].address!=address||entries[j].bank!=b))j++;
      if(j==count) {
        if(count==SIM_BP_MAX)return SIZE_MAX;
        entries[count++]=(sim_breakpoint_t){address,b,false};
      }
      entries[j].enabled|=enabled&&master;
    }
  }
  size_t used=0;
  for(unsigned i=0;i<count;i++) {
    int n=snprintf(buf+used,len-used,":BREAKPT %u %05X\r\n",
                   entries[i].enabled?1u:0u,
                   ((unsigned)entries[i].bank<<16)|entries[i].address);
    if(n<0||(size_t)n>=len-used){buf[0]=0;return SIZE_MAX;}
    used+=(size_t)n;
  }
  return used;
}

/* Prefer a bank-specific entry. A lone wildcard is the visible row's
 * breakpoint and cycling it also updates that entry in the manager. */
int np_breakpoint_cycle(np_app *a, bank_t bank, addr_t address) {
  int match = -1, matched_bank = 0;
  bool enabled = false;
  for (int i = 0; i < sim_breakpoint_count(a->sim); i++) {
    addr_t pc;
    int b;
    bool on;
    sim_breakpoint_get(a->sim, i, &pc, &b, &on);
    if (pc != address || (b != bank && b != SIM_BP_ANY_BANK)) continue;
    match = i;
    matched_bank = b;
    enabled = on;
    if (b == bank) break;
  }
  if (match < 0) {
    int before = sim_breakpoint_count(a->sim);
    sim_set_breakpoint_bank(a->sim, address, bank);
    return sim_breakpoint_count(a->sim) > before ? 1 : -1;
  }
  if (enabled) {
    sim_breakpoint_set_enabled(a->sim, match, false);
    return 2;
  }
  sim_clear_breakpoint_bank(a->sim, address, matched_bank);
  return 0;
}
