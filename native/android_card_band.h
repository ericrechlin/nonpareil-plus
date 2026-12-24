/* SPDX-License-Identifier: GPL-2.0-or-later */
/* JNI presentation adapter; simulation and card transactions are untouched. */
#include "card_presentation.h"
#include "card_library.h"
#include "card_text.h"
#include "card_vector.h"
#include <stdio.h>
static jbyteArray np_ac_bytes(JNIEnv *e,const char *s) {
  jsize n=(jsize)strlen(s);jbyteArray a=(*e)->NewByteArray(e,n);
  if(a)(*e)->SetByteArrayRegion(e,a,0,n,(const jbyte *)s);return a;
}
/* Skin rectangles of the physical A-E keys (user_keycode 11..15). */
static bool np_ac_keys(np_app *a,np_card_rect keys[5]) {
  for(int i=0;i<5;i++) {
    kml_button_t *b=NULL;
    for(int j=0;j<a->kml->button_count;j++)if(a->kml->button[j]&&a->kml->button[j]->user_keycode==11+i){b=a->kml->button[j];break;}
    if(!b)return false;keys[i]=(np_card_rect){b->offset.x,b->offset.y,b->size.width,b->size.height};
  }
  return true;
}
JNIEXPORT jintArray JNICALL JNI(cardBandGeometry)(JNIEnv *e,jclass c,jlong h) {
  (void)c;np_app *a=(np_app *)(intptr_t)h;if(!a)return NULL;
  np_card_rect keys[5];np_card_geometry g;
  if(!np_ac_keys(a,keys))return NULL;
  /* a->face is the face the last np_set_render_size laid out. The shape-based
   * np_face_pick would disagree with it while an orientation lock holds a face
   * in an opposite-shaped render area, and the band would be
   * placed for a face that is not shown. */
  if(!np_card_geometry_make_skin_cached(a, keys,&g))return NULL;   /* onDraw asks every frame */
  for(int j=0;j<a->kml->button_count;j++) {
    kml_button_t *b=a->kml->button[j];
    if(b&&np_card_rect_overlap(g.band,(np_card_rect){b->offset.x,b->offset.y,b->size.width,b->size.height}))return NULL;
  }
  for(int j=0;j<KML_MAX_SWITCH;j++) {
    kml_switch_t *b=a->kml->kswitch[j];
    if(b&&np_card_rect_overlap(g.band,(np_card_rect){b->offset.x,b->offset.y,b->size.width,b->size.height}))return NULL;
  }
  if(np_card_rect_overlap(g.band,(np_card_rect){a->kml->display_offset.x,a->kml->display_offset.y,a->kml->display_size.width,a->kml->display_size.height}))return NULL;
  np_card_rect boxes[7]={g.band,g.title,g.label[0],g.label[1],g.label[2],g.label[3],g.label[4]};
  jint data[28 + 2 * NP_CARD_CLIP_MAX_POINTS];
  for(int i=0;i<7;i++){data[i*4]=boxes[i].x;data[i*4+1]=boxes[i].y;data[i*4+2]=boxes[i].w;data[i*4+3]=boxes[i].h;}
  int len=28;
  if (g.clip.stock) {
    /* Contour coordinates in 1/256 of a skin pixel. */
    for (int i = 0; i < g.clip.count; i++) {
      data[len++]=lround(g.clip.point[i].x * 256);
      data[len++]=lround(g.clip.point[i].y * 256);
    }
  } else if (g.insets[0] || g.insets[1] || g.insets[2] || g.insets[3]) {
    for (int i=0; i<4; ++i) data[len++]=g.insets[i];
  }
  jintArray out=(*e)->NewIntArray(e,len);if(out)(*e)->SetIntArrayRegion(e,out,0,len,data);return out;
}
typedef struct {JNIEnv *e;jclass cls;jmethodID method;} np_ac_measure_context;
static bool np_ac_measure(void *context,const char *text,int px,np_card_text_metrics *out) {
  np_ac_measure_context *m=context;JNIEnv *e=m->e;
  jbyteArray bytes=np_ac_bytes(e,text);if(!bytes)return false;
  jdoubleArray result=(*e)->CallStaticObjectMethod(e,m->cls,m->method,bytes,px);(*e)->DeleteLocalRef(e,bytes);
  if((*e)->ExceptionCheck(e)||!result)return false;
  if((*e)->GetArrayLength(e,result)!=6){(*e)->DeleteLocalRef(e,result);return false;}
  jdouble v[6];(*e)->GetDoubleArrayRegion(e,result,0,6,v);(*e)->DeleteLocalRef(e,result);
  *out=(np_card_text_metrics){v[0],v[1],v[2],v[3],v[4],v[5]};return !(*e)->ExceptionCheck(e);
}
static bool np_ac_string(JNIEnv *e,jbyteArray a,char text[256]) {
  if(!a)return false;jsize n=(*e)->GetArrayLength(e,a);if(n>255)return false;
  (*e)->GetByteArrayRegion(e,a,0,n,(jbyte *)text);text[n]=0;return !memchr(text,0,n)&&!(*e)->ExceptionCheck(e);
}
JNIEXPORT jobjectArray JNICALL JNI(cardBandFit)(JNIEnv *e,jclass c,jbyteArray name,jbyteArray id,jdouble x,jdouble y,jdouble w,jdouble h,jint desired) {
  char text[256],identifier[256];if(!np_ac_string(e,name,text))return NULL;
  np_ac_measure_context m={e,c,(*e)->GetStaticMethodID(e,c,"cardBandMeasure","([BI)[D")};if(!m.method)return NULL;
  np_card_text_layout layouts[2];unsigned count=1;np_card_text_box box={x,y,w,h};
  if(id){np_card_text_heading_layout heading;if(!np_ac_string(e,id,identifier)||!np_card_text_heading(text,identifier,box,desired,6,np_ac_measure,&m,&heading))return NULL;layouts[0]=heading.name;layouts[1]=heading.id;count=2;}
  /* A card label: "UPPER; f: LOWER" lays out shifted-first in gold. */
  else if(!np_card_text_fit_shifted(text,box,desired,8,8,NP_CARD_TEXT_CENTER,np_ac_measure,&m,&layouts[0]))return NULL;
  unsigned n=0;for(unsigned i=0;i<count;i++)n+=layouts[i].count;
  jclass byteClass=(*e)->FindClass(e,"[B");if(!byteClass)return NULL;
  jobjectArray result=(*e)->NewObjectArray(e,n,byteClass,NULL);(*e)->DeleteLocalRef(e,byteClass);if(!result)return NULL;
  n=0;for(unsigned i=0;i<count;i++)for(unsigned j=0;j<layouts[i].count;j++) {
    np_card_text_run *r=&layouts[i].runs[j];char line[512];
    /* size, x, baseline, gold (1 for a shifted function), text (no tabs: normalized) */
    snprintf(line,sizeof(line),"%d\t%.9g\t%.9g\t%d\t%s",layouts[i].font_px,r->x,r->baseline,r->gold?1:0,r->text);
    jbyteArray bytes=np_ac_bytes(e,line);if(!bytes)return NULL;(*e)->SetObjectArrayElement(e,result,n++,bytes);(*e)->DeleteLocalRef(e,bytes);
  }
  return result;
}
JNIEXPORT jfloatArray JNICALL JNI(cardOutline)(JNIEnv *e,jclass c,jfloat w,jfloat h,
                                                jboolean hp65,jint clipped) {
  double outline[NP_CARD_OUTLINE_POINTS][2];
  jfloat points[2 * NP_CARD_OUTLINE_POINTS];
  int n=np_card_vector_outline(w,h,hp65,(unsigned)clipped,outline);
  for(int i=0;i<n;i++) {
    points[2*i]=(jfloat)outline[i][0];
    points[2*i+1]=(jfloat)outline[i][1];
  }
  jfloatArray result=(*e)->NewFloatArray(e,2*n);
  if(result)(*e)->SetFloatArrayRegion(e,result,0,2*n,points);
  return result;
}
JNIEXPORT jint JNICALL JNI(cardYellow)(JNIEnv *e,jclass c) {
  return (jint)NP_CARD_VECTOR_YELLOW;
}
JNIEXPORT jint JNICALL JNI(cardStock)(JNIEnv *e,jclass c) {
  return (jint)NP_CARD_STOCK;
}
/* The drawn card: <card>.vector beside the card data. One heap
 * np_card_vector per loaded card until cardDrawnFree; 0 when there is none. */
JNIEXPORT jboolean JNICALL JNI(cardWritable)(JNIEnv *e,jclass c,jlong h) {
  return np_card_writable((np_app *)(intptr_t)h);
}
JNIEXPORT jlong JNICALL JNI(cardRevision)(JNIEnv *e,jclass c,jlong h) {
  np_app *a=(np_app *)(intptr_t)h;
  return np_card_band(a) ? (jlong)a->card_revision + 1 : 0;   /* the band's card: shown or read (548c) */
}
JNIEXPORT jobjectArray JNICALL JNI(cardSlot)(JNIEnv *e,jclass c,jlong h) {
  np_app *a=(np_app *)(intptr_t)h;
  const np_card_slot *band=np_card_band(a);
  if (!band) return NULL;
  jclass type=(*e)->FindClass(e,"java/lang/String");
  jobjectArray values=(*e)->NewObjectArray(e,12,type,NULL);
  for (int i=0; values && i<12; i++) {
    char flags[]={(char)('0'+band->clipped),0};
    jstring value=utf8_string(e,i==10 ? flags : np_card_slot_field(a,i==11 ? 10 : i));
    if (!value) return NULL;
    (*e)->SetObjectArrayElement(e,values,i,value);
    (*e)->DeleteLocalRef(e,value);
  }
  return values;
}
JNIEXPORT jboolean JNICALL JNI(cardLetter)(JNIEnv *e,jclass c,jlong h,jobjectArray input) {
  if (!input || (*e)->GetArrayLength(e,input)!=6) return false;
  char fields[6][256];const char *labels[5];
  for (int i=0;i<6;i++) {
    jbyteArray bytes=(*e)->GetObjectArrayElement(e,input,i);
    if (!np_ac_string(e,bytes,fields[i])) return false;
    (*e)->DeleteLocalRef(e,bytes);
    if (i) labels[i-1]=fields[i];
  }
  return np_card_label((np_app *)(intptr_t)h,fields[0],labels);
}
JNIEXPORT jlong JNICALL JNI(cardDrawnLoad)(JNIEnv *e,jclass c,jlong h,jstring path) {
  (void)c;np_app *a=(np_app *)(intptr_t)h;
  const char *p=path?(*e)->GetStringUTFChars(e,path,NULL):NULL;
  np_card_vector *v=calloc(1,sizeof *v);
  const np_card_slot *band=np_card_band(a);
  bool ok=v && p && !(band && band->labelled) && np_card_vector_load_sidecar(p,v);
  if (v && band && (ok || band->labelled || !*band->id || band->source_hp65)) {
    np_card_vector_slot(a,v,ok);
    ok=true;
  }
  if (p) (*e)->ReleaseStringUTFChars(e,path,p);
  if(!ok){if(v){np_card_vector_free(v);free(v);}return 0;}
  return (jlong)(intptr_t)v;
}
JNIEXPORT void JNICALL JNI(cardDrawnFree)(JNIEnv *e,jclass c,jlong h) {
  (void)e;(void)c;np_card_vector *v=(np_card_vector *)(intptr_t)h;if(v){np_card_vector_free(v);free(v);}
}
JNIEXPORT jintArray JNICALL JNI(cardDrawnPicture)(JNIEnv *e,jclass c,jlong handle,jint w,jint h,jboolean handheld,jdouble key_a,jdouble key_e,
                                                   jfloat tl,jfloat tr,jfloat br,jfloat bl,jfloatArray contour) {
  (void)c;
  np_card_vector *v=(np_card_vector *)(intptr_t)handle;
  if(!v || w<1 || h<1 || w>4096 || h>4096)return NULL;
  np_card_clip clip = {.count=4,.point={{tl,0},{w-tr,0},{w-br,h},{bl,h}}};
  if(contour){
    jfloat points[2 * NP_CARD_CLIP_MAX_POINTS];
    jsize length=(*e)->GetArrayLength(e,contour);
    if(length<6 || length%2 || length>2*NP_CARD_CLIP_MAX_POINTS)return NULL;
    (*e)->GetFloatArrayRegion(e,contour,0,length,points);
    if((*e)->ExceptionCheck(e))return NULL;
    clip.count=length/2;
    clip.stock=true;
    for(int i=0;i<clip.count;i++){
      clip.point[i].x=points[2*i];
      clip.point[i].y=points[2*i+1];
    }
  }
  size_t n=(size_t)w*h;
  uint32_t *px=malloc(n*sizeof *px);
  if(!px || !np_card_vector_inserted_in_holder(v,px,w,h,handheld,key_a,key_e,
      contour || v->source_hp65 ? &clip : NULL)){free(px);return NULL;}
  jintArray out=(*e)->NewIntArray(e,(jsize)n);
  if(out)(*e)->SetIntArrayRegion(e,out,0,(jsize)n,(const jint *)px);
  free(px);return out;
}
/* The whole card filling w x h (the Card Library's picture of it); background outside its cut corners. */
JNIEXPORT jintArray JNICALL JNI(cardDrawnPaint)(JNIEnv *e,jclass c,jlong handle,jint w,jint h,jint background) {
  (void)c;
  np_card_vector *v=(np_card_vector *)(intptr_t)handle;
  if(!v || w<1 || h<1 || w>4096 || h>4096)return NULL;
  size_t n=(size_t)w*h;
  uint32_t *px=malloc(n*sizeof *px);
  if(!px || !np_card_vector_paint(v,px,w,h,(uint32_t)background)){free(px);return NULL;}
  jintArray out=(*e)->NewIntArray(e,(jsize)n);
  if(out)(*e)->SetIntArrayRegion(e,out,0,(jsize)n,(const jint *)px);
  free(px);return out;
}
/* Card data file path beside which the optional .vector sidecar lives. */
JNIEXPORT jstring JNICALL JNI(libraryDataPath)(JNIEnv *e,jclass c,jlong h,jint index) {
 (void)c; char path[4096];np_card_library *l=(void*)(intptr_t)h;
 if(!l||index<0||!np_card_data_path(l,(size_t)index,path,sizeof path))return NULL;
 return (*e)->NewStringUTF(e,path);
}
