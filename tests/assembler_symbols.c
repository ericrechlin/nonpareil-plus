/* SPDX-License-Identifier: GPL-2.0-or-later */
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include "symtab.h"

void usage(FILE *f)
{
  fputs("assembler symbol ownership test\n", f);
}

int main(void)
{
  free_symbol_table(NULL);
  free_symbol_table(alloc_symbol_table());
  symtab_t *table = alloc_symbol_table();
  int value;
  assert(create_symbol(table, "label", 42, 1));
  /* Duplicate insertion must release both its name and node. */
  assert(!create_symbol(table, "LABEL", 99, 2));
  for (int line = 1; line < 1000; line++) {
    assert(lookup_symbol(table, "label", &value, line));
    assert(value == 42);
    /* Multiple parser passes reference the same source line. */
    assert(lookup_symbol(table, "LABEL", &value, line));
  }
  assert(!lookup_symbol(table, "missing", &value, 1));
  assert(create_symbol(table, "before", 1, 1));
  assert(create_symbol(table, "after", 2, 1));
  free_symbol_table(table);
  return 0;
}
