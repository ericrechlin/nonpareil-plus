/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the face renderer (face.c, face_raster.c) takes from C99 and its library. The renderer is written in
 * C89, so that Visual C++ 6 builds it too. Every other compiler gets the standard headers here; Visual C++ 6
 * gets stand-ins with C99's results. NP_FACE_C89_SHIMS uses the stand-ins with another compiler, to test them. */
#ifndef NP_FACE_COMPAT_H
#define NP_FACE_COMPAT_H

#include <stddef.h>

/* for a function the C library calls and for one with "...": the Visual C++ 6 project compiles with /Gr,
 * fastcall by default */
#if defined _WIN32
#define NP_FACE_CDECL __cdecl
#else
#define NP_FACE_CDECL
#endif

#if defined NP_FACE_C89_SHIMS || (defined _MSC_VER && _MSC_VER <= 1200)

#if defined _MSC_VER && !defined __cplusplus
#define inline __inline
#endif

#if defined __cplusplus
/* C++ has a bool of its own, of one byte: face.h and face_raster.h say int for it, as the C files do */
#define NP_FACE_INT_BOOL
#else
typedef int bool;
#define true 1
#define false 0
#define __bool_true_false_are_defined 1
#endif

#if !defined _MSC_VER
#include <stdint.h>
#else
typedef signed char int8_t;
typedef unsigned char uint8_t;
typedef short int16_t;
typedef unsigned short uint16_t;
typedef int int32_t;
typedef unsigned int uint32_t;
typedef __int64 int64_t;
typedef unsigned __int64 uint64_t;
#define UINT32_MAX 0xffffffffU
#endif

#if !defined __cplusplus /* the rest is for the C files of the renderer */
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include <float.h>

/* no threads here: a paint is not stopped from another one */
typedef int atomic_bool;
#define atomic_load_explicit(p, order) (*(p))
#define memory_order_relaxed 0

/* C99 library functions Visual C++ 6 lacks, with C99's results */
#undef lround
#undef round
#undef fmin
#undef fmax
#undef isfinite
#undef snprintf
#undef vsnprintf
#define lround np_face_c89_lround
#define round np_face_c89_round
#define fmin np_face_c89_fmin
#define fmax np_face_c89_fmax
#define isfinite(x) np_face_c89_isfinite(x)

static __inline double np_face_c89_round(double x) {
  double a = x < 0 ? -x : x, f = floor(a);
  if (a - f >= 0.5) f += 1;
  return x < 0 ? -f : f;
}
static __inline long np_face_c89_lround(double x) { return (long)np_face_c89_round(x); }
static __inline double np_face_c89_fmin(double x, double y) { return x != x ? y : y != y ? x : x < y ? x : y; }
static __inline double np_face_c89_fmax(double x, double y) { return x != x ? y : y != y ? x : x > y ? x : y; }
static __inline int np_face_c89_isfinite(double x) { return x == x && x - x == 0; }
#if defined _WIN32
#define NP_FACE_VSNPRINTF _vsnprintf
#else
#define NP_FACE_VSNPRINTF vsnprintf
#endif
static __inline int np_face_c89_vsnprintf(char *buf, size_t size, const char *format, va_list ap) {
  int n;
  if (!size) return 0;
  n = NP_FACE_VSNPRINTF(buf, size, format, ap);
  if (n < 0 || (size_t)n >= size) {
    buf[size - 1] = 0;
    return (int)size;   /* the text was cut: at least this long, as C99's result says */
  }
  return n;
}
static __inline int NP_FACE_CDECL np_face_c89_snprintf(char *buf, size_t size, const char *format, ...) {
  int n;
  va_list ap;
  va_start(ap, format);
  n = np_face_c89_vsnprintf(buf, size, format, ap);
  va_end(ap);
  return n;
}
/* only now: outside Windows NP_FACE_VSNPRINTF is vsnprintf itself, which the name would turn into a call of itself */
#define snprintf np_face_c89_snprintf
#define vsnprintf np_face_c89_vsnprintf
#endif

#else
#include <stdbool.h>
#include <stdint.h>
#if !defined __cplusplus /* C++17 has no <stdatomic.h> */
#include <stdatomic.h>
#endif
#endif

#endif
