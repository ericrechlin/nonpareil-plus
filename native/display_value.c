/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "display_value.h"
#include "memory_edit.h"
#include "keymap.h"
#include "mode_switch.h"
#include "proc_capricorn.h"
#include "user_registers.h"
#include "display.h"
#include "platform.h"
#include "lite_features.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool bounded(const char *s,size_t limit,size_t *n) {
  if(!s)return false;
  for(*n=0;*n<=limit;++*n)if(!s[*n])return true;
  return false;
}
static bool space(char c){return c==' '||c=='\t';}
static bool digit(char c){return c>='0'&&c<='9';}
static bool copyout(char *out,size_t size,const char *s){
  if(!out||!size)return false;
  if(strlen(s)>=size){out[0]=0;return false;}
  memcpy(out,s,strlen(s)+1);return true;
}
bool np_value_number(const char *text,char radix,bool display,char *out,size_t size){
  if(out&&size)out[0]=0;
  size_t len;if(!out||!size||(radix!='.'&&radix!=',')||!bounded(text,NP_VALUE_CAPACITY-1,&len))return false;
  char s[NP_VALUE_CAPACITY];memcpy(s,text,len+1);
  while(len&&space(s[len-1]))s[--len]=0;
  char *p=s;while(space(*p))++p;
  if(display&&len&&s[len-1]=='_'){s[--len]=0;while(len&&space(s[len-1]))s[--len]=0;}
  bool neg=false;if(*p=='-'||*p=='+')neg=*p++=='-';
  char digits[NP_VALUE_CAPACITY];unsigned n=0,whole=0,group=0;bool point=false,grouped=false;
  char sep=radix=='.'?',':'.';
  while(*p){
    if(digit(*p)){digits[n++]=*p++;if(!point){++whole;++group;}continue;}
    if(*p==radix&&!point){if(grouped&&group!=3)return false;point=true;++p;continue;}
    if(*p==sep&&!point){if(!group||(!grouped&&group>3)||(grouped&&group!=3))return false;grouped=true;group=0;++p;continue;}
    break;
  }
  if(!n||(!point&&grouped&&group!=3))return false;
  bool hasexp=false;int exponent=0;bool eneg=false;
  if(*p=='e'||*p=='E'){hasexp=true;++p;}
  else if(display&&space(*p)){
    unsigned spaces=0;while(space(*p)){++spaces;++p;}
    if(*p&&spaces)hasexp=true;
  }
  if(hasexp){
    if(*p=='-'||*p=='+')eneg=*p++=='-';
    unsigned ec=0;while(digit(*p)){if(++ec>3)return false;exponent=exponent*10+(*p++-'0');}
    if(!ec)return false;
    if(eneg)exponent=-exponent;
  }
  while(space(*p))++p;
  if(*p)return false;
  char result[NP_VALUE_CAPACITY*2];size_t pos=0;if(neg)result[pos++]='-';
  if(hasexp){
    unsigned first=0;while(first+1<n&&digits[first]=='0')++first;
    exponent+=(int)whole-(int)first-1;
    unsigned last=n;while(last>first+1&&digits[last-1]=='0')--last;
    result[pos++]=digits[first];
    if(last>first+1){result[pos++]='.';while(++first<last)result[pos++]=digits[first];}
    int wrote=snprintf(result+pos,sizeof result-pos,"E%d",exponent);
    if(wrote<0||(size_t)wrote>=sizeof result-pos)return false;
  }else{
    unsigned first=0;while(first+1<whole&&digits[first]=='0')++first;
    if(!whole)result[pos++]='0';
    for(unsigned i=first;i<n;++i){if(i==whole)result[pos++]='.';result[pos++]=digits[i];}
    if(pos>=sizeof result)return false;
    result[pos]=0;
  }
  return copyout(out,size,result);
}
static bool coconut(np_app *a){return NP_HAS_HP41&&a&&a->sim&&calcdef_get_platform(sim_get_calcdef(a->sim))==PLATFORM_COCONUT;}
static bool context(np_app *a,char *radix,bool *alpha){
  *radix='.';*alpha=false;
  if(!a||!a->sim||!a->kml||!a->kml->model)return false;
  if(NP_ONLY_HP01)return true;
  if(coconut(a)){
    bool dot;if(np_mem_flag_read(a,28,&dot)!=NP_MEM_OK)return false;
    *radix=dot?'.':',';
    /* Annunciator register is exposed by the actual LCD chip, so ALPHA mode
       remains observable even when the visible display is disabled. */
    chip_t *chip=sim_find_chip(a->sim,"Coconut LCD",0);
    if(!chip){for(chip=sim_get_next_chip(a->sim,NULL);chip;chip=sim_get_next_chip(a->sim,chip)){
      const chip_info_t *info=sim_get_chip_info(a->sim,chip);
      if(info&&info->type==CHIP_COCONUT_LCD)break;
    }}
    uint64_t ann;int reg=chip?sim_find_register(a->sim,chip,"ann"):-1;
    if(reg<0||!sim_read_register(a->sim,chip,reg,0,&ann))return false;
    *alpha=(ann&1)!=0;
  }else{
    /* Validate the entire visible number in both locales. In a grouped
       display the rightmost separator is the radix, not the first comma.
       A lone separator followed by three digits is genuinely ambiguous:
       preserve text/refuse punctuated paste instead of inventing a mode.
       Error messages cannot establish a locale just by containing a dot. */
    const char *t=np_display_text(a);
    char dot[NP_VALUE_CAPACITY], comma[NP_VALUE_CAPACITY];
    bool dot_ok=np_value_number(t,'.',true,dot,sizeof dot);
    bool comma_ok=np_value_number(t,',',true,comma,sizeof comma);
    *radix=dot_ok!=comma_ok?(dot_ok?'.':','):0;
  }
  return true;
}
np_value_kind np_display_value(np_app *a,char *out,size_t size){
  if(out&&size)out[0]=0;
  char radix;bool alpha;if(!out||!size||!context(a,&radix,&alpha))return NP_VALUE_ERROR;
  if(!strcmp(a->kml->model,"19c")&&a->kml->display_digits<14&&
     (a->display[13]&~SEGMENT_ANN))return NP_VALUE_ERROR;
  const char *text=np_display_text(a);if(!text)return NP_VALUE_ERROR;
  char trimmed[NP_VALUE_CAPACITY];size_t n=strlen(text);while(n&&space(text[n-1]))--n;
  while(n&&space(*text)){++text;--n;}memcpy(trimmed,text,n);trimmed[n]=0;
  if(alpha&&n&&trimmed[n-1]=='_'){
    char stored[NP_MEM_ALPHA_CAPACITY+1];
    if(np_mem_alpha_read(a,stored)==NP_MEM_OK){
      size_t m=strlen(stored);
      /* Remove only a cursor following the actual ALPHA suffix; a stored
         underscore remains in that suffix and is not discarded. */
      /* An empty prefix establishes a cursor only when ALPHA is empty.
         Otherwise a lone underscore may itself be stored literal text. */
      if((n>1||m==0)&&m>=n-1&&!memcmp(stored+m-(n-1),trimmed,n-1))trimmed[--n]=0;
    }
  }
  if(!n)return NP_VALUE_EMPTY;
  char number[NP_VALUE_CAPACITY];
  if(!alpha&&(radix||(!strchr(trimmed,'.')&&!strchr(trimmed,',')))&&
     np_value_number(trimmed,radix?radix:'.',true,number,sizeof number)){
    return copyout(out,size,number)?NP_VALUE_NUMBER:NP_VALUE_ERROR;
  }
  return copyout(out,size,trimmed)?NP_VALUE_TEXT:NP_VALUE_ERROR;
}
/* Resolve only a simple, unambiguous MAP. Custom scripted KML may have stateful
   meaning; never execute it while constructing a side-effect-free plan. */
static int mapped(np_app *a,int host){
  int key=NP_NO_KEY;
  for(kml_scancode_t *s=a->kml->first_scancode;s;s=s->next){
    if(s->scancode!=host&&!(host==13&&(s->scancode==65293||s->scancode==65421)))continue;
    kml_command_list_t *c=s->commands;
    if(!c||c->next||c->cmd!=KML_CMD_MAP||(c->arg1&&c->arg1!=s->scancode))return NP_NO_KEY;
    if(key!=NP_NO_KEY&&key!=c->arg2)return NP_NO_KEY;
    key=c->arg2;
  }
  return key;
}
static bool tap(np_paste_keys *p,int key){if(key==NP_NO_KEY||p->count==NP_PASTE_MAX_KEYS)return false;p->keys[p->count++]=key;return true;}
static bool alpha_key(np_paste_keys *p,unsigned char c){
  static const int letters[]={11,12,13,14,15,21,22,23,24,25,32,33,34,41,42,43,51,52,53,54,61,62,63,64,71,72};
  static const int nums[]={82,72,73,74,62,63,64,52,53,54};
  if(c>='a'&&c<='z')c-=32;
  if(c>='A'&&c<='Z')return tap(p,letters[c-'A']);
  if(digit(c))return tap(p,31)&&tap(p,nums[c-'0']);
  switch(c){case ' ':return tap(p,82);case ':':return tap(p,81);case ',':return tap(p,83);case '=':return tap(p,73);case '?':return tap(p,74);
    case '.':return tap(p,31)&&tap(p,83);case '+':return tap(p,31)&&tap(p,61);case '-':return tap(p,31)&&tap(p,51);case '*':return tap(p,31)&&tap(p,71);case '/':return tap(p,31)&&tap(p,81);default:return false;}
}
static bool fail(np_paste_keys *out,char *error,size_t size,const char *why){if(out)memset(out,0,sizeof *out);if(error&&size)snprintf(error,size,"%s",why);return false;}
static bool hp75_line(np_app *a, hp75_display_t *display) {
  if (!np_is_hp75(a) || !capricorn_display(a->sim, display) ||
      display->cursor < 0 || hp75_key_pending(capricorn_machine(a->sim)))
    return false;
  /* Wait for the LCD to come back after a mode change. TIME has a short
     command field after its date and clock, even when it shows a cursor. */
  const char *lcd = display->lcd;
  bool visible = false;
  for (size_t i = 0; i < HP75_LCD_CHARS && lcd[i]; i++)
    if (lcd[i] != ' ') visible = true;
  return visible && !(lcd[6] == '/' && lcd[9] == '/') &&
         strncmp(lcd, "Set Mo/Dy/Year", sizeof "Set Mo/Dy/Year" - 1) != 0;
}

bool np_paste_text_ready(np_app *a) {
  hp75_display_t display;
  return hp75_line(a, &display);
}

/* Constant in a Lite engine for another family, which drops that model's code. */
static bool is_hp01(const char *model) { return NP_ONLY_HP01 || (NP_HAS_HP01 && !strcmp(model, "01")); }
static bool is_16c(const char *model) { return NP_HAS_VOYAGER && !strcmp(model, "16c"); }

static bool plan_hp75(np_app *a, const char *text, size_t len, np_paste_keys *plan,
                      char *error, size_t size) {
  if (len && text[len - 1] == '\n') len--;
  if (len && text[len - 1] == '\r') len--;
  if (!len || memchr(text, '\r', len) || memchr(text, '\n', len))
    return fail(plan, error, size, "Paste one line of text on the HP-75C.");
  hp75_display_t display;
  if (!hp75_line(a, &display))
    return fail(plan, error, size, "Wait for the HP-75C to finish, then press EDIT (F4) before pasting.");
  size_t used = (size_t)(display.window + display.cursor);
  if (display.cursor_type) {
    size_t end = HP75_LINE_CHARS;
    while (end > used && (display.line[end - 1] == ' ' || !display.line[end - 1]))
      end--;
    used = end;
  }
  if (used >= HP75_LINE_CHARS || len > HP75_LINE_CHARS - used)
    return fail(plan, error, size, "This text won't fit on the current HP-75C line.");
  for (size_t i = 0; i < len; i++) {
    unsigned char c = text[i];
    if (c < ' ' || c > '~' || !np_hp75_face_key(c))
      return fail(plan, error, size, "Use characters you can type on the HP-75C keyboard.");
    plan->keys[i] = c;
  }
  plan->count = len;
  plan->values = 1;
  plan->text = true;
  return true;
}

static bool plan_integer(np_app *a, np_y_state state, const char *line, np_paste_keys *plan,
                         char *error, size_t size) {
  np_y_register word;
  if (!np_register_parse_integer(&state, line, &word, error, size))
    return false;
  state.leading_zeros = false;
  char number[160];
  np_y_integer_text(&state, word, -1, number);
  const char *p = number;
  bool negative = *p == '-';
  if (negative) p++;
  while (*p && *p != ' ') {
    if (!tap(plan, mapped(a, tolower((unsigned char)*p++))))
      return fail(plan, error, size, "This calculator's keyboard cannot enter that number.");
  }
  if (negative && !tap(plan, 49)) /* CHS */
    return fail(plan, error, size, "This calculator's keyboard cannot enter that number.");
  return true;
}

/* The keys for CHS and EEX. The HP-16C's EEX is f CHS. */
static void sign_keys(np_app *a, int *chs, int *eex) {
  const char *model = a->kml->model;
  if (coconut(a)) { *chs = 42; *eex = 43; }
  else if (is_16c(model)) { *chs = 49; *eex = 49; } /* CHS and f CHS */
  else if (is_hp01(model)) { *chs = 30; *eex = NP_NO_KEY; } /* shift - */
  else if (calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_VOYAGER) {
    *chs = 16; *eex = !strcmp(model, "10c") ? NP_NO_KEY : 26;
  } else if (!strcmp(model, "91") || !strcmp(model, "97")) { *chs = -22; *eex = -23; }
  else if (!strcmp(model, "92")) { *chs = -22; *eex = NP_NO_KEY; }
  else if (!strcmp(model, "95c")) { *chs = 22; *eex = 23; }
  else { *chs = mapped(a, 'c'); *eex = mapped(a, 'e'); }
  if (!strcmp(model, "70") || !strcmp(model, "80")) *eex = NP_NO_KEY;
  if (!strcmp(model, "80")) *chs = 43;
}
static int legend_key(np_app *a, const char *legend) {
  const np_keymap_layout *layout = np_keymap_find(a->kml->model);
  for (unsigned i = 0; layout && i < layout->count; i++)
    if (!strcmp(layout->keys[i].legend, legend)) return layout->keys[i].code;
  return NP_NO_KEY;
}
/* The digits of a number without its leading zeros. */
static const char *significant(const char *s) {
  while (*s == '0') s++;
  return s;
}
/* Whether the next digit would be added to a number still being keyed in. The HP-41 has a flag for it. On the others
   the last keys pressed tell, and the display must show the number they make: the 2 of FIX 2 is no entry. A lone 0
   does not count, the next digit replaces it. */
static bool entry_open(np_app *a, bool integer) {
  if (coconut(a)) {
    bool open;
    return np_mem_flag_read(a, 45, &open) == NP_MEM_OK && open;
  }
  static const char digits[] = "0123456789abcdef";
  int code[16], chs, eex, back = legend_key(a, "←");
  if (back == NP_NO_KEY) back = legend_key(a, "BSP");
  sign_keys(a, &chs, &eex);
  const bool shifted_eex = is_16c(a->kml->model);
  const int radix = mapped(a, '.');
  for (int i = 0; i < 16; i++) code[i] = i < 10 || integer ? mapped(a, digits[i]) : NP_NO_KEY;
  const int *key;
  const int count = sim_keys_pressed(a->sim, &key);
  char typed[40] = "";
  unsigned n = 0, exponent_digits = 0;
  bool exponent = false, sign = false, last_sign = false;
  for (int i = 0; i < count; i++) {
    int k = key[i], d = 0;
    last_sign = false;
    while (d < 16 && (code[d] == NP_NO_KEY || code[d] != k)) d++;
    const bool float_eex = shifted_eex && !integer && k == 42 && i + 1 < count && key[i + 1] == eex;
    if (d < 16) {
      if (exponent) exponent_digits++;
      else typed[n++] = digits[d];
    } else if (float_eex || (!shifted_eex && eex != NP_NO_KEY && k == eex)) {
      exponent = true;
      i += float_eex;
    } else if (k == radix && radix != NP_NO_KEY && !integer) {
      if (!exponent) typed[n++] = '.';
    } else if (k == chs && chs != NP_NO_KEY) {
      sign = last_sign = true;
    } else if (k == back && back != NP_NO_KEY) {
      if (exponent_digits) exponent_digits--;
      else if (exponent) exponent = false;
      else if (n) n--;
      if (!n && !exponent) sign = false;
    } else {   /* any other key ends the entry */
      n = exponent_digits = 0;
      exponent = sign = false;
    }
  }
  typed[n] = 0;
  if (!n && !exponent) return false;
  if (!strcmp(typed, "0") && !exponent && !sign) return false;
  /* CHS also turns a finished number, and in the 16C's integer modes it changes every digit. */
  if (last_sign) return true;

  char entered[40], shown[NP_VALUE_CAPACITY];
  size_t en = 0, sn = 0;
  for (unsigned i = 0; i < n; i++) if (typed[i] != '.') entered[en++] = typed[i];
  entered[en] = 0;
  const char *t = np_display_text(a);
  while (t && space(*t)) t++;
  for (; t && *t && !space(*t) && sn + 1 < sizeof shown; t++) {
    const char c = (char)tolower((unsigned char)*t);
    if (digit(c) || (integer && c >= 'a' && c <= 'f')) shown[sn++] = c;
    else if (isalpha((unsigned char)c)) return false;   /* a message */
  }
  shown[sn] = 0;
  const char *e = significant(entered), *s = significant(shown);
  en = strlen(e);
  sn = strlen(s);
  if (exponent) return !en || !sn || *e == *s;
  if (integer) return (en == sn || en > 8) && en >= sn && !strcmp(e + en - sn, s);   /* a window of eight digits */
  return !strcmp(e, s) || (sn >= 7 && en > sn && !strncmp(e, s, sn));   /* digits that no longer fit are not taken */
}
/* End the entry as a function key does: its number stays in the stack below the pasted one. Exchanging X and Y twice
   leaves the stack as it is. On the HP-41 any key can be assigned another function, only ALPHA cannot. */
static bool end_entry(np_app *a, np_paste_keys *plan) {
  const char *model = a->kml->model;
  int key[2] = {NP_NO_KEY, NP_NO_KEY};
  if (coconut(a)) key[0] = legend_key(a, "ALPHA");
  else if (!strcmp(model, "65") || !strcmp(model, "67")) {   /* g 7 and h 7 */
    key[0] = 35;
    key[1] = mapped(a, '7');
    if (key[1] == NP_NO_KEY) return false;
  } else key[0] = legend_key(a, "x≷y");
  for (int twice = 0; twice < 2; twice++)
    if (!tap(plan, key[0]) || (key[1] != NP_NO_KEY && !tap(plan, key[1]))) return false;
  plan->lead = plan->count;
  return true;
}

/* The digits of a number without zeros at either end, and the power of ten of the first one. */
static bool split(const char *number, char *digits, int *power, bool *negative) {
  *negative = *number == '-';
  unsigned n = 0;
  int whole = 0;
  bool point = false;
  const char *p = number + *negative;
  for (; *p && *p != 'E'; p++) {
    if (*p == '.') { point = true; continue; }
    if (*p == '0' && !n) { whole -= point; continue; }
    digits[n++] = *p;
    whole += !point;
  }
  while (n && digits[n - 1] == '0') n--;
  digits[n] = 0;
  *power = whole + (*p ? atoi(p + 1) : 0);
  return n != 0;
}
bool np_paste_shown(np_app *a, const char *typed) {
  char want[NP_VALUE_CAPACITY], have[NP_VALUE_CAPACITY], number[NP_VALUE_CAPACITY];
  int want_power, have_power;
  bool want_negative, have_negative, any = false;
  const bool nonzero = split(typed, want, &want_power, &want_negative);
  const char *text = np_display_text(a);
  for (int comma = 0; text && comma < 2; comma++) {
    if (!np_value_number(text, comma ? ',' : '.', true, number, sizeof number)) continue;
    any = true;
    if (split(number, have, &have_power, &have_negative) != nonzero) continue;
    if (!nonzero) return true;
    if (have_power != want_power || have_negative != want_negative) continue;
    if (!strcmp(have, want)) return true;
    if (is_hp01(a->kml->model)) continue;   /* it shows every digit it took */
    /* A full display does not show all of a long number, above all beside an exponent, of two digits: what it shows
       must be right then. */
    size_t room = 0, zeros = 0;
    for (const char *p = text; *p; p++) room += digit(*p);
    for (const char *p = number; *p && !(*p >= '1' && *p <= '9'); p++) zeros += *p == '0';
    const size_t exponent = strchr(typed, 'E') ? 2 : 0;
    if (room < (exponent ? 9u : 10u) || room <= exponent + zeros) continue;
    if (room - exponent - zeros >= strlen(want)) continue;
    want[room - exponent - zeros] = 0;
    for (size_t n = strlen(want); n && want[n - 1] == '0'; n--) want[n - 1] = 0;
    if (!strcmp(have, want)) return true;
  }
  return !any;
}
static bool plan_real(np_app *a, char radix, const char *line, np_paste_keys *plan,
                      char *error, size_t size) {
  if (!radix && (strchr(line, '.') || strchr(line, ',')))
    return fail(plan, error, size, "Clear the display to show its decimal mark, then paste again.");
  char number[NP_VALUE_CAPACITY];
  if (!np_value_number(line, radix ? radix : '.', false, number, sizeof number))
    return fail(plan, error, size, "Copy a number using the calculator's decimal point or comma.");

  const char *model = a->kml->model;
  bool watch = is_hp01(model), programmer = is_16c(model);
  const char *ex = strchr(number, 'E');
  unsigned digits = 0;
  for (const char *p = number; *p && p != ex; p++)
    if (digit(*p)) digits++;
  if (watch && (digits > 8 || ex))
    return fail(plan, error, size, "The HP-01 accepts up to eight digits and a decimal point. Write out numbers that use E notation.");
  if (digits > 10 || (ex && (strtol(ex + 1, NULL, 10) < -99 || strtol(ex + 1, NULL, 10) > 99)))
    return fail(plan, error, size, "Use up to 10 digits and an exponent between -99 and 99.");

  int chs, eex;
  sign_keys(a, &chs, &eex);

  bool negative = number[0] == '-';
  const char *p = number + negative;
  while (*p && *p != 'E')
    if (!tap(plan, mapped(a, *p++)))
      return fail(plan, error, size, "This calculator's keyboard cannot enter that number.");
  if (negative && ((watch && !tap(plan, 36)) || !tap(plan, chs)))
    return fail(plan, error, size, "This calculator's keyboard cannot enter a negative number.");
  if (!ex) return true;
  if (eex == NP_NO_KEY)
    return fail(plan, error, size, "This calculator has no exponent key. Write out the number without E notation.");
  if ((programmer && !tap(plan, 42)) || !tap(plan, eex))
    return fail(plan, error, size, "Paste a shorter number.");
  p = ex + 1;
  if (*p == '-' && !tap(plan, chs))
    return fail(plan, error, size, "This calculator's keyboard cannot enter a negative exponent.");
  if (*p == '-') p++;
  while (*p)
    if (!tap(plan, mapped(a, *p++)))
      return fail(plan, error, size, "This calculator's keyboard cannot enter that exponent.");
  return true;
}

bool np_paste_plan(np_app *a, const char *text, np_paste_keys *out, char *error, size_t size) {
  if (error && size) error[0] = 0;
  if (out) memset(out, 0, sizeof *out);
  size_t len;
  if (!out || !a || !a->sim)
    return fail(out, error, size, "Open a calculator before pasting.");
  if (!bounded(text, NP_PASTE_MAX_TEXT, &len) || !len)
    return fail(out, error, size, "Copy some text first. The clipboard text must be at most 4096 bytes.");
  if (!sim_running(a->sim) || sim_get_io_pause_flag(a->sim))
    return fail(out, error, size, "Resume the calculator before pasting.");
  np_paste_keys plan = {.sim = a->sim};
  if (np_is_hp75(a)) {
    if (!plan_hp75(a, text, len, &plan, error, size)) return false;
    *out = plan;
    return true;
  }

  char radix;
  if (!context(a, &radix, &plan.alpha))
    return fail(out, error, size, "Wait for the calculator display to settle before pasting.");
  const char *model = a->kml->model;
  bool watch = is_hp01(model), programmer = is_16c(model);
  np_y_state state = {0};
  if (programmer) {
    np_y_register y;
    int address;
    if (!np_stack_y_read(a->sim, &state, &y, &address) || state.model != NP_Y_16C)
      return fail(out, error, size, "Select a number mode on the HP-16C before pasting.");
    radix = state.comma ? ',' : '.';
  }
  if (watch) radix = '.';
  bool visible = false;
  for (unsigned i = 0; i < 15; i++)
    if (a->display[i]) visible = true;
  if (!visible && !watch)
    return fail(out, error, size, "Turn on the calculator display before pasting.");
  int platform = calcdef_get_platform(sim_get_calcdef(a->sim));
  if ((platform == PLATFORM_COCONUT && ((a->display[4] | a->display[10]) & SEGMENT_ANN)) ||
      (platform == PLATFORM_VOYAGER && ((a->display[3] | a->display[4] | a->display[10]) & SEGMENT_ANN)))
    return fail(out, error, size, "Return to normal calculation mode and clear any shift key before pasting.");

  if (!np_mode_switch_run(a))
    return fail(out, error, size, "Set the calculator switch to RUN before pasting.");

  if (NP_HAS_HP41 && plan.alpha) {
    for (size_t i = 0; i < len; i++)
      if (!alpha_key(&plan, (unsigned char)text[i]))
        return fail(out, error, size, "Use a short line of letters, digits, or punctuation the HP-41 can type in ALPHA mode.");
    plan.values = 1;
    *out = plan;
    return true;
  }
  if (!watch && !strcmp(model, "10"))
    return fail(out, error, size, "The HP-10 doesn't support paste. Use its number keys.");
  const bool open = entry_open(a, programmer && state.integer);
  const bool ended = !open || end_entry(a, &plan);
  const char *p = text;
  size_t typed = 0;
  while (*p) {
    const char *end = p;
    while (*end && *end != '\r' && *end != '\n') end++;
    size_t n = (size_t)(end - p);
    char line[160];
    if (!n || n >= sizeof line)
      return fail(out, error, size, "Each pasted line needs a number that fits on the calculator.");
    memcpy(line, p, n);
    line[n] = 0;
    if (plan.values && (watch || !tap(&plan, mapped(a, 13))))
      return fail(out, error, size, "Paste one number at a time on this calculator.");
    bool valid = programmer && state.integer ? plan_integer(a, state, line, &plan, error, size) :
                 plan_real(a, radix, line, &plan, error, size);
    if (!valid) return false;
    if (!(programmer && state.integer)) {   /* a whole number of the HP-16C may be wider than its window */
      char number[NP_VALUE_CAPACITY];
      if (np_value_number(line, radix ? radix : '.', false, number, sizeof number) && typed + strlen(number) < sizeof plan.typed) {
        strcpy(plan.typed + typed, number);
        typed += strlen(number) + 1;
        plan.ends[plan.count - 1] = true;
      }
    }
    plan.values++;
    p = end;
    if (*p == '\r') p++;
    if (*p == '\n') p++;
  }
  if (!ended)
    return fail(out, error, size, "Finish or clear the number being entered before pasting.");
  *out = plan;
  return true;
}
