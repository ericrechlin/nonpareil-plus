/* SPDX-License-Identifier: GPL-2.0-or-later
 * Android UI-thread adapter. No simulator/chip pointers cross the row interface. */
#ifndef NP_ANDROID_REGISTERS_H
#define NP_ANDROID_REGISTERS_H
#include "register_rows.h"
#include <stdint.h>

typedef struct np_ar_session {
 np_app *app;
 uint64_t generation, topology;
 np_register_rows rows;
 struct np_ar_session *next;
} np_ar_session;
static np_ar_session *np_ar_sessions;
static uint64_t np_ar_next_generation=1;
static uint64_t np_ar_generation(void) {
 return np_ar_next_generation ? np_ar_next_generation++ : 0;
}
static np_ar_session *np_ar_find(np_app *a) {
 for(np_ar_session *s=np_ar_sessions;s;s=s->next)if(s->app==a)return s;
 return NULL;
}
static void np_ar_invalidate(np_app *a) {
 np_ar_session *s=np_ar_find(a);if(!s)return;
 free(s->rows.rows);s->rows.rows=NULL;s->rows.count=0;s->topology=0;
 s->generation=np_ar_generation();
}
static void np_ar_close(np_app *a) {
 np_ar_session **p=&np_ar_sessions;
 while(*p){np_ar_session *s=*p;if(s->app==a){*p=s->next;free(s->rows.rows);free(s);return;}p=&s->next;}
}
static np_ar_session *np_ar_sync(np_app *a) {
 if(!a||!np_ar_next_generation)return NULL;
 np_ar_session *s=np_ar_find(a);
 if(!s){s=calloc(1,sizeof *s);if(!s)return NULL;s->app=a;s->next=np_ar_sessions;np_ar_sessions=s;}
 uint64_t topology=np_rr_topology(a);
 if(!s->generation||s->topology!=topology){
  np_ar_invalidate(a);
  if(!s->generation||!np_ar_next_generation||!np_rr_build(a,&s->rows))return NULL;
  s->topology=topology;
 }
 return s;
}
static void np_ar_token(const np_ar_session *s,char out[17]) {
 snprintf(out,17,"%016llX",(unsigned long long)s->generation);
}
static bool np_ar_address(np_app *a,const np_register_row *r) {
 if(r->bits<1||r->bits>64||r->index<0)return false;
 if(r->kind==NP_RR_RAM){uint64_t value;return np_rr_read(a,r,&value);}
 if(r->kind!=NP_RR_REGISTER||r->chip<0||r->reg<0)return false;
 chip_t *chip=np_rr_chip(a,r->chip);
 if(!chip||r->reg>=sim_get_reg_count(a->sim,chip))return false;
 const reg_info_t *info=sim_get_register_info(a->sim,chip,r->reg);
 return info&&info->element_bits==r->bits&&r->index<info->array_element_count;
}
static bool np_ar_separate(np_app *a,const np_register_row *r) {
 chip_t *chip=r->kind==NP_RR_REGISTER?np_rr_chip(a,r->chip):NULL;
 return chip&&sim_get_chip_info(a->sim,chip)->type==CHIP_HEPAX;
}
static bool np_ar_validate(np_app *a,const np_register_row *r,const char *hex) {
 if(!np_ar_address(a,r)||!hex||!*hex)return false;
 const char *digits=hex;if(digits[0]=='0'&&(digits[1]=='x'||digits[1]=='X'))digits+=2;
 if(!*digits)return false;
 for(const char *p=digits;*p;p++)if(!isxdigit((unsigned char)*p))return false;
 errno=0;char *end;uint64_t value=strtoull(hex,&end,16);
 if(errno==ERANGE||*end||(r->bits<64&&(value>>r->bits)))return false;
 if(r->kind==NP_RR_RAM)return true;
 chip_t *chip=np_rr_chip(a,r->chip);
 const reg_info_t *info=sim_get_register_info(a->sim,chip,r->reg);
 return np_register_value_valid(a->sim,chip,info->name,value);
}
/* The entire preflight and write sequence runs in one UI-thread call, with no
 * simulation ticks between them. HEPAX is deliberately a separate transaction. */
static const char *np_ar_apply(np_app *a,const char *token,const int *ids,
                              const char *const *values,size_t count) {
 np_ar_session *s=np_ar_sync(a);char expected[17];
 if(!s||!token)return "Register configuration unavailable.";
 np_ar_token(s,expected);
 if(strcmp(token,expected))return "Stale register identity; pending text was retained.";
 if(!count||count>s->rows.count||!ids||!values)return "Invalid register batch.";
 uint64_t *old=calloc(count,sizeof *old);if(!old)return "Cannot allocate register transaction.";
 const char *error=NULL;
 for(size_t i=0;i<count;i++){
  if(ids[i]<0||(size_t)ids[i]>=s->rows.count){error="Invalid register row.";goto done;}
  const np_register_row *r=&s->rows.rows[ids[i]];
  if(count>1&&np_ar_separate(a,r)){error="Apply HEPAX relocation separately; no values were written.";goto done;}
  for(size_t j=0;j<i;j++){
   const np_register_row *other=&s->rows.rows[ids[j]];
   if(r->kind==other->kind&&r->index==other->index&&
      (r->kind==NP_RR_RAM||(r->chip==other->chip&&r->reg==other->reg))){error="The batch addresses the same register twice.";goto done;}
  }
  if(!np_ar_validate(a,r,values[i])||!np_rr_read(a,r,&old[i])){error="Invalid hexadecimal, read-only row, or register-specific range; no values were written.";goto done;}
 }
 for(size_t i=0;i<count;i++)if(!np_rr_write(a,&s->rows.rows[ids[i]],values[i])){
  bool restored=true;
  for(size_t j=0;j<i;j++){char raw[17];snprintf(raw,sizeof raw,"%016llX",(unsigned long long)old[j]);if(!np_rr_write(a,&s->rows.rows[ids[j]],raw))restored=false;}
  error=restored?"Write failed; preceding values restored. Pending text retained.":"Write failed; some values may have changed. Pending text retained.";
  goto done;
 }
 if(count==1&&np_ar_separate(a,&s->rows.rows[ids[0]]))np_ar_invalidate(a);
 done:free(old);return error;
}

#ifndef NP_ANDROID_REGISTERS_HOST_TEST
/* First row is {opaque generation, model}; remaining rows carry only strings.
 * Values never pass through signed jlong, floating point, or parsed reports. */
JNIEXPORT jobjectArray JNICALL JNI(registerSnapshot)(JNIEnv *e,jclass c,jlong h) {
 np_app *a=(void*)(intptr_t)h;np_ar_session *s=np_ar_sync(a);if(!s)return NULL;
 jclass strings=(*e)->FindClass(e,"[Ljava/lang/String;");if(!strings)return NULL;
 jclass string=(*e)->FindClass(e,"java/lang/String");if(!string)return NULL;
 jobjectArray out=(*e)->NewObjectArray(e,s->rows.count+1,strings,NULL);if(!out)return NULL;
 char token[17];np_ar_token(s,token);
 for(size_t i=0;i<=s->rows.count;i++){
  char numbers[7][24],raw[256]="unreadable",decoded[64]="";const char *fields[12];int length=12;
  if(!i){fields[0]=token;fields[1]=np_active_model(a);length=2;}
  else {
   const np_register_row *r=&s->rows.rows[i-1];uint64_t value;
   bool read=np_ar_address(a,r)&&np_rr_read(a,r,&value);
   if(r->kind==NP_RR_DISPLAY)snprintf(raw,sizeof raw,"%s",np_display_text(a));
   else if(read){snprintf(raw,sizeof raw,"%0*llX",(r->bits+3)/4,(unsigned long long)value);if(r->decode)np_debug_value(value,r->alpha,decoded);}
   int n[]={i-1,r->bits,r->kind,r->chip,r->reg,r->index};
   for(int k=0;k<6;k++)snprintf(numbers[k],sizeof numbers[k],"%d",n[k]);
   fields[0]=numbers[0];fields[1]=r->label;fields[2]=raw;fields[3]=decoded;fields[4]=numbers[1];fields[5]=numbers[2];
   fields[6]=r->gap?"1":"0";fields[7]=read?"1":"0";fields[8]=np_ar_separate(a,r)?"1":"0";
   fields[9]=numbers[3];fields[10]=numbers[4];fields[11]=numbers[5];
  }
  jobjectArray row=(*e)->NewObjectArray(e,length,string,NULL);if(!row)return NULL;
  for(int k=0;k<length;k++){
   jstring value=(*e)->NewStringUTF(e,fields[k]);if(!value)return NULL;
   (*e)->SetObjectArrayElement(e,row,k,value);(*e)->DeleteLocalRef(e,value);
   if((*e)->ExceptionCheck(e))return NULL;
  }
  (*e)->SetObjectArrayElement(e,out,i,row);(*e)->DeleteLocalRef(e,row);
  if((*e)->ExceptionCheck(e))return NULL;
 }
 return out;
}
JNIEXPORT jstring JNICALL JNI(registerApply)(JNIEnv *e,jclass c,jlong h,jstring generation,jintArray rows,jobjectArray values) {
 if(!generation||!rows||!values)return (*e)->NewStringUTF(e,"Missing register transaction.");
 jsize count=(*e)->GetArrayLength(e,rows);
 if(count<1||count>65536||count!=(*e)->GetArrayLength(e,values))return (*e)->NewStringUTF(e,"Invalid register batch.");
 if((*e)->EnsureLocalCapacity(e,count+8)<0)return NULL;
 int *ids=calloc(count,sizeof *ids);const char **text=calloc(count,sizeof *text);jstring *refs=calloc(count,sizeof *refs);
 const char *token=NULL,*error="Cannot allocate register transaction.";
 if(!ids||!text||!refs)goto done;
 token=(*e)->GetStringUTFChars(e,generation,NULL);if(!token)goto done;
 (*e)->GetIntArrayRegion(e,rows,0,count,(jint*)ids);if((*e)->ExceptionCheck(e))goto done;
 for(int i=0;i<count;i++){
  refs[i]=(*e)->GetObjectArrayElement(e,values,i);if((*e)->ExceptionCheck(e))goto done;
  if(!refs[i]||(*e)->GetStringUTFLength(e,refs[i])>128){error="Invalid register value.";goto done;}
  text[i]=(*e)->GetStringUTFChars(e,refs[i],NULL);if(!text[i])goto done;
 }
 error=np_ar_apply((void*)(intptr_t)h,token,ids,text,count);
 done:
 for(int i=0;i<count;i++){if(text&&text[i])(*e)->ReleaseStringUTFChars(e,refs[i],text[i]);if(refs&&refs[i])(*e)->DeleteLocalRef(e,refs[i]);}
 if(token)(*e)->ReleaseStringUTFChars(e,generation,token);
 free(ids);free(text);free(refs);
 return (*e)->ExceptionCheck(e)||!error?NULL:(*e)->NewStringUTF(e,error);
}
#endif
#endif
