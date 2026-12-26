/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_FILE_CLAIM_H
#define NP_FILE_CLAIM_H
/* A claim that one process has on a file it writes (the HP-75's HP-IL disc
   image, its DOSLINK output) or on a name (the window that keeps a calculator's
   autosave and paper). Another process asking for the same claim is refused,
   so it can leave the file alone and say so. The system frees a claim when its
   process exits or crashes (on Windows a named mutex; elsewhere flock on an
   empty file in the runtime folder). Within one process the
   claims on one key are shared and counted (a calculator switch briefly holds
   two). Where claims cannot be enforced (Android runs one instance; each web
   tab has its own files) they always succeed. */
#include <stdbool.h>
typedef struct np_claim np_claim;
/* A claim on path, keyed by its canonical form (the folder resolved, the name
   lowercased on Windows), so aliases of one file share a claim. The file need
   not exist. NULL when another process holds it. */
np_claim *np_claim_file(const char *path);
/* Compare the names before creation, and file identities for existing files. */
bool np_same_file(const char *a, const char *b);
/* The same for a name that is not a file. */
np_claim *np_claim_name(const char *name);
void np_claim_release(np_claim *claim);
#endif
