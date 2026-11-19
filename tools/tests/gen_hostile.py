#!/usr/bin/env python3
"""Hostile variants of the API's answers, for fuzz_api to take apart under
the sanitizers (run.sh): each fixture with every leaf pushed to an extreme at
once, so a parser that narrows, sums or indexes by what it read without a
check fails at once rather than when a mutation happens to land there.

  python3 gen_hostile.py <fixtures/api> <out dir>

For each fixture: every integer past INT_MAX, below INT_MIN, at INT_MAX
(sums overflow); every float past FLT_MAX; every string far longer than any
buffer; every leaf null; every leaf the other type. Keys are kept.
"""

import json
import os
import sys

LONG = 'A' * 5000

def leaves(v, f):
    """v with each leaf (not an object's keys, not a container) replaced by f(leaf)."""
    if isinstance(v, dict):
        return {k: leaves(x, f) for k, x in v.items()}
    if isinstance(v, list):
        return [leaves(x, f) for x in v]
    return f(v)

def num(i, fl):
    """A number to i when it's an integer, to fl when it's a float; anything else as it is."""
    return lambda x: x if isinstance(x, bool) else i if isinstance(x, int) else fl if isinstance(x, float) else x

VARIANTS = {
    'past_max': num(2 ** 31, 1e300),
    'past_min': num(-2 ** 31 - 1, -1e300),
    'at_max': num(2 ** 31 - 1, 3.5e38),
    'long': lambda x: LONG if isinstance(x, str) else x,
    'null': lambda x: None,
    'swapped': lambda x: 1 if isinstance(x, str) else '1' if isinstance(x, (int, float)) and not isinstance(x, bool) else x,
}

def main():
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    n = 0
    for name in sorted(os.listdir(src)):
        if not name.endswith('.json'):
            continue
        with open(os.path.join(src, name), encoding='utf-8') as fp:
            doc = json.load(fp)
        for tag, f in VARIANTS.items():
            with open(os.path.join(out, '%s.%s.json' % (name[:-5], tag)), 'w', encoding='utf-8') as fp:
                json.dump(leaves(doc, f), fp)
            n += 1
    print('gen_hostile: %d answers' % n)

if __name__ == '__main__':
    main()
