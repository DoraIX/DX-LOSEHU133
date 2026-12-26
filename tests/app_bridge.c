/* SPDX-License-Identifier: Apache-2.0 */
/* Test the actual static entry points, without changing firmware visibility. */
#include "app/app.c"
void TEST_ProcessKey(KEY_Code_t key, bool pressed, bool held)
{ ProcessKey(key, pressed, held); }
void TEST_CheckKeys(void) { CheckKeys(); }
