/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Source fixtures independent of the V41-derived nut_cases table.
   Sources, page references, normalization and limitations:
   doc/native/nut-dialect-audit.md. op1/op2 are machine words, not ROM
   addresses; inject them on every HP-41 and Voyager model. */
static const struct {
  const char *source;
  np_dialect_t dialect;
  rom_word_t op1, op2;
  const char *text;
  unsigned words;
} nut_source_cases[] = {
  /* HP VASM REV 6/81A, CN0B listing p.2, octal word column. */
  { "VASM p2 line72", NP_DIALECT_HP, 01160, 0, "DADD=C", 1 },
  { "VASM p2 line73", NP_DIALECT_HP, 00370, 0, "C=REGN 3", 1 },
  { "VASM p2 line77", NP_DIALECT_HP, 01204, 0, "S7=0", 1 },
  { "VASM p2 line79", NP_DIALECT_HP, 00514, 0, "?S6=1", 1 },
  { "VASM p2 line81", NP_DIALECT_HP, 00214, 0, "?S5=1", 1 },
  { "VASM p2 line83", NP_DIALECT_HP, 00114, 0, "?S4=1", 1 },
  { "VASM p2 line85", NP_DIALECT_HP, 01434, 0, "PT= 1", 1 },
  { "VASM p2 line89", NP_DIALECT_HP, 00070, 0, "C=DATA", 1 },
  { "VASM p2 line98", NP_DIALECT_HP, 01214, 0, "?S7=1", 1 },
  { "VASM p7 line364", NP_DIALECT_HP, 00610, 0, "S11=1", 1 },
  /* Ken Emery, MCODE for Beginners, appendix F, printed p.187-188.
     These are Jacobs/De Arras column values, not V41 output. */
  { "Emery p187", NP_DIALECT_JACOBS, 0x258, 0, "T=ST", 1 },
  { "Emery p187", NP_DIALECT_JACOBS, 0x298, 0, "ST=T", 1 },
  { "Emery p187", NP_DIALECT_JACOBS, 0x2d8, 0, "ST<>T", 1 },
  { "Emery p187", NP_DIALECT_JACOBS, 0x020, 0, "XQ>GO", 1 },
  { "Emery p188", NP_DIALECT_JACOBS, 0x1a0, 0, "A=B=C=0", 1 },
  { "Emery p188", NP_DIALECT_JACOBS, 0x170, 0, "PUSHADR", 1 },
  { "Emery p188", NP_DIALECT_JACOBS, 0x1b0, 0, "POPADR", 1 },
  { "Emery p188", NP_DIALECT_JACOBS, 0x330, 0, "FETCHS&X", 1 },
  { "Emery p188", NP_DIALECT_JACOBS, 0x3f0, 0, "PRPHSLCT", 1 },
  /* Zengrange ZENROM manual appendix E pp.145-146; hexadecimal
     encoding from its class 0 byte table pp.84-85. */
  { "ZENROM p145", NP_DIALECT_ZENCODE, 0x020, 0, "CLRRTN", 1 },
  { "ZENROM p145", NP_DIALECT_ZENCODE, 0x0a0, 0, "PT=P", 1 },
  { "ZENROM p145", NP_DIALECT_ZENCODE, 0x0e0, 0, "PT=Q", 1 },
  { "ZENROM p145", NP_DIALECT_ZENCODE, 0x258, 0, "F=ST", 1 },
  { "ZENROM p145", NP_DIALECT_ZENCODE, 0x298, 0, "ST=F", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x1a0, 0, "ABC=0", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x2e0, 0, "DISOFF", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x320, 0, "DISTOG", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x330, 0, "RDROM", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x3f0, 0, "PERSLCT", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x2e4, 0, "PERTCT B", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x0ac, 0, "?EDAV", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x26c, 0, "?FRNS", 1 },
  { "ZENROM p146", NP_DIALECT_ZENCODE, 0x36c, 0, "?ALM", 1 },
  /* Manual p.91 worked NCGO 0952 example: words 149 and 026. */
  { "ZENROM p91", NP_DIALECT_ZENCODE, 0x149, 0x026, "NCGO L", 2 },
};
