#!/usr/bin/env python3
"""Query Synchronet's JS object-model reference (docs/jsobjs.json).

Reads docs/jsobjs.json (the registry dump written by `jsdocdump`, committed
with the docs) and prints a flat, greppable index of objects, methods, and
properties -- so you can find a native API instead of hand-rolling one.

Usage:
  jsobjs.py                 # list every object + member counts
  jsobjs.py <pattern>       # regex (case-insensitive) over every member line
  jsobjs.py --obj <name>    # every member of objects matching <name>
  jsobjs.py --file PATH     # read a specific jsobjs.json

Examples:
  jsobjs.py strftime              # is there a native strftime? where?
  jsobjs.py 'date|time|iso'       # all time/date helpers
  jsobjs.py --obj system          # the system object's whole surface
  jsobjs.py 'strip_|truncstr'     # native string helpers
"""
import argparse
import html
import json
import re
import sys
from collections import OrderedDict
from pathlib import Path

BR_RE  = re.compile(r'<br\s*/?>', re.I)
TAG_RE = re.compile(r'<[^>]+>')
WS_RE  = re.compile(r'\s+')


def find_jsobjs():
    """Locate docs/jsobjs.json by walking up from this script, then the CWD.
    No hardcoded install path -- works wherever the checkout lives."""
    seeds = [Path(__file__).resolve(), Path.cwd().resolve()]
    for seed in seeds:
        for d in [seed] + list(seed.parents):
            cand = d / 'docs' / 'jsobjs.json'
            if cand.is_file():
                return cand
    return None


def clean(s):
    """Descriptions are legacy HTML; reduce to plain text."""
    return WS_RE.sub(' ', html.unescape(TAG_RE.sub('', BR_RE.sub(' ', s or '')))).strip()


def parse(doc):
    """Yield (obj, kind, name, col2, usage, desc) records in document order.
    kind is 'm' (method) or 'p' (property); col2 is the return type for a
    method or the value type for a property (empty when not recorded)."""
    for o in doc['objects']:
        obj = o['name']
        for m in o.get('methods') or []:
            args = clean(m.get('args'))
            call = m['name'] if obj == 'global' else obj + '.' + m['name']
            yield (obj, 'm', m['name'], m.get('returns') or '',
                   call + '(' + args + ')', clean(m.get('desc')))
        for p in o.get('properties') or []:
            yield (obj, 'p', p['name'], p.get('type') or '', '', clean(p.get('desc')))


def fmt(rec):
    obj, kind, name, col2, usage, desc = rec
    if kind == 'm':
        head = '[m] ' + usage + (' -> ' + col2 if col2 else '')
    else:
        head = '[p] ' + obj + '.' + name + (' : ' + col2 if col2 else '')
    return head + ('  --  ' + desc if desc else '')


def main():
    ap = argparse.ArgumentParser(
        description='Query Synchronet JS object-model docs (docs/jsobjs.json).')
    ap.add_argument('pattern', nargs='?', help='case-insensitive regex over member lines')
    ap.add_argument('--obj', help='limit to objects whose name matches (substring, case-insensitive)')
    ap.add_argument('--file', help='path to jsobjs.json (default: auto-discover)')
    args = ap.parse_args()

    path = Path(args.file) if args.file else find_jsobjs()
    if not path or not path.is_file():
        sys.exit('jsobjs.json not found. Pass --file, or regenerate it with a '
                 'BUILD_JSDOCS=1 build: `jsdocdump -i 1 -o docs/jsobjs.json`.')
    doc = json.loads(path.read_text(encoding='utf-8', errors='replace'))
    records = list(parse(doc))

    sys.stderr.write('# source: %s  (Synchronet %s)\n' % (path, doc.get('sbbs_version', '?')))

    if args.obj:
        ol = args.obj.lower()
        records = [r for r in records if ol in r[0].lower()]

    if not args.pattern and not args.obj:
        # Summary: object -> member counts.
        counts = OrderedDict()
        for obj, kind, *_ in records:
            m, p = counts.get(obj, (0, 0))
            counts[obj] = (m + (kind == 'm'), p + (kind == 'p'))
        print('%d objects:' % len(counts))
        for obj, (m, p) in counts.items():
            print('  %-28s %dm %dp' % (obj, m, p))
        print('\n(use a <pattern> or --obj <name> to list members)')
        return

    pat = re.compile(args.pattern, re.I) if args.pattern else None
    n = 0
    for rec in records:
        line = fmt(rec)
        if pat is None or pat.search(line):
            print(line)
            n += 1
    sys.stderr.write('# %d match%s\n' % (n, '' if n == 1 else 'es'))


if __name__ == '__main__':
    main()
