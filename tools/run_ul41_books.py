#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify the HP-41 Users' Library books using the emulator tools."""

import argparse
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from functools import cache, partial
from pathlib import Path

from hp41_raw_keyed import key_program
from ul_41 import BUILD, book_dirs, cmd_check


def check(book, *, tools, key):
    output = []
    try:
        code = cmd_check(book, tools=tools, key=key, emit=output.append)
    except OSError as error:
        code = 1
        output.append(f'FAIL {error}')
    lines = '\n'.join(output).splitlines()
    bad = [line for line in lines if re.match(r'^(FAIL|line \d+:|.*: hp41_raw_|.*\.txt:)', line)]
    return book.name, code, ' '.join(lines[-1:]), bad


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--jobs', type=int, default=3)
    parser.add_argument('--tools', type=Path, default=BUILD)
    parser.add_argument('books', nargs='*')
    args = parser.parse_intermixed_args()
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    books = [path for name in args.books for path in book_dirs(name)] if args.books else book_dirs('all')

    # Cache only successful emulator output for exact keyboard commands in
    # this run. Each source line still compares that output to its own
    # expected bytes, including when the same keys represent two mnemonics.
    key = cache(key_program)
    failed = 0
    run_book = partial(check, tools=args.tools.resolve(), key=key)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for book, code, summary, bad in pool.map(run_book, books):
            failed += bool(code)
            print(f'{"FAIL" if code else "ok  "} {book}: {summary}', flush=True)
            if code:
                for line in bad[:20]:
                    print('  ' + line)
    stats = key.cache_info()
    print(f'{stats.hits} repeated key sequences reused; {stats.misses} emulator invocations')
    print(f'{len(books)} book(s), {failed} failing')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
