/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The vendored stb_truetype's internal checks (STBTT_assert), kept live where they can be seen.
 *
 * assert() vanishes under NDEBUG, and every build but Debug defines it, so a test run in a
 * release-configured tree never saw stb's checks. They go through np_strict_assert_failed
 * instead, which aborts in a build without NDEBUG, as assert() does, and in any build when
 * the environment sets NP_STRICT_ASSERTS (ctest sets it for every test, CMakeLists.txt).
 * Otherwise, as in shipped release builds, a failed check is ignored, as before. Include
 * this before stb_truetype.h. */
#ifndef NP_STRICT_ASSERT_H
#define NP_STRICT_ASSERT_H

void np_strict_assert_failed(const char *check, const char *file, int line);

#define STBTT_assert(x) ((x) ? (void)0 : np_strict_assert_failed(#x, __FILE__, __LINE__))

#endif
