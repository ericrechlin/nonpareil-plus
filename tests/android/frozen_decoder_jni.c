/* SPDX-License-Identifier: GPL-2.0-or-later */ /* Test-only adapter: no core linked, no state writes, resolves shipped APK code. */
#define _GNU_SOURCE
#include <jni.h>
#include <dlfcn.h>
#include <stdint.h>
static const char *(*display_text)(void *);
static void *library;
JNIEXPORT jstring JNICALL Java_org_nonpareil_plus_FrozenDecoderTest_bind(JNIEnv *e,jclass c,jstring path){
 const char *p=(*e)->GetStringUTFChars(e,path,0);if(!p)return 0;
 library=dlopen(p,RTLD_NOW|RTLD_LOCAL);(*e)->ReleaseStringUTFChars(e,path,p);
 if(!library)return (*e)->NewStringUTF(e,dlerror());
 display_text=(const char *(*)(void *))dlsym(library,"np_display_text");
 Dl_info info={0};if(!display_text||!dladdr((void*)display_text,&info))return (*e)->NewStringUTF(e,"cannot resolve shipped np_display_text");
 return (*e)->NewStringUTF(e,info.dli_fname);
}
JNIEXPORT jstring JNICALL Java_org_nonpareil_plus_FrozenDecoderTest_readText(JNIEnv *e,jclass c,jlong handle){
 return display_text&&handle?(*e)->NewStringUTF(e,display_text((void*)(intptr_t)handle)):0;
}
