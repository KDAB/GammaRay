#!/usr/bin/env python3

#
# This file is part of GammaRay, the Qt application inspection and manipulation tool.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Contact KDAB at <info@kdab.com> for commercial licensing options.
#

"""Compares the line coverage of two coverage.lcov files written by tests/coverage.sh.

Prints a Markdown summary, for the GitHub step summary, and optionally writes the complete
comparison as an HTML page.
"""

import argparse
import html
import os
import sys
from typing import NamedTuple


class Row(NamedTuple):
    """A file whose coverage changed."""
    source: str
    before: str
    after: str
    delta: int
    status: str
    codeChanged: bool


def readLcov(path):
    """Returns {source file: (lines, covered lines)}."""
    files = {}
    source = None
    found = hit = 0
    with open(path, encoding='utf-8') as f:
        for line in f:
            key, _, value = line.strip().partition(':')
            if key == 'SF':
                source = value
            elif key == 'LF':
                found = int(value)
            elif key == 'LH':
                hit = int(value)
            elif key == 'end_of_record':
                files[source] = (found, hit)
    if not files:
        sys.exit(f'{path}: no coverage records')
    return files


def relativeTo(files, root):
    """Returns files keyed by their path relative to root."""
    return {os.path.relpath(source, root): counts for source, counts in files.items()}


def relativeSources(base, head):
    """Returns base and head keyed by their paths relative to the directory common to both.

    Reports from different checkouts, like a local one and one from CI, are made relative to
    their own common directory instead.
    """
    baseRoot = os.path.commonpath(list(base))
    headRoot = os.path.commonpath(list(head))
    root = os.path.commonpath([baseRoot, headRoot])
    if root not in (baseRoot, headRoot):
        return relativeTo(base, baseRoot), relativeTo(head, headRoot)
    return relativeTo(base, root), relativeTo(head, root)


def percent(lines, covered):
    """Returns the covered lines as a percentage of lines."""
    return f'{100 * covered / lines:.2f}%' if lines else '-'


def signed(value, suffix=''):
    """Returns value with its sign, if not zero."""
    return f'{value:+}{suffix}' if value else f'0{suffix}'


def compare(base, head):
    """Returns the rows of the files whose coverage changed, biggest change first."""
    rows = []
    for source in base.keys() | head.keys():
        baseLines, baseCovered = base.get(source, (0, 0))
        headLines, headCovered = head.get(source, (0, 0))
        if not baseLines and not headLines:
            continue
        if source in base and source in head and base[source] == head[source]:
            continue
        if source not in head:
            status = 'removed'
        elif source not in base:
            status = 'new'
        else:
            status = ''
        rows.append(Row(source, percent(baseLines, baseCovered), percent(headLines, headCovered),
                        headCovered - baseCovered, status, baseLines != headLines))
    rows.sort(key=lambda row: (-abs(row.delta), row.source))
    return rows


def totals(files):
    """Returns the lines and covered lines of all files."""
    return sum(lines for lines, _ in files.values()), sum(covered for _, covered in files.values())


def percentChange(base, head):
    """Returns the change of the line coverage, in percentage points."""
    baseLines, baseCovered = totals(base)
    headLines, headCovered = totals(head)
    return (100 * headCovered / headLines if headLines else 0) - (100 * baseCovered / baseLines if baseLines else 0)


def oneLine(base, head):
    """Returns the change of the totals as one line of text."""
    baseLines, baseCovered = totals(base)
    headLines, headCovered = totals(head)
    return (f'Line coverage {percent(baseLines, baseCovered)} on master, {percent(headLines, headCovered)} here: '
            f'{percentChange(base, head):+.2f}%, {signed(headCovered - baseCovered)} covered lines')


def markdown(base, head, rows, threshold, maxRows):
    """Returns the totals and the files whose code changed or that changed by at least threshold covered lines."""
    baseLines, baseCovered = totals(base)
    headLines, headCovered = totals(head)
    change = percentChange(base, head)
    out = [
        '| | master | this PR | change |',
        '|---|---|---|---|',
        f'| Line coverage | {percent(baseLines, baseCovered)} | {percent(headLines, headCovered)} '
        f'| {change:+.2f}% |',
        f'| Covered lines | {baseCovered} / {baseLines} | {headCovered} / {headLines} '
        f'| {signed(headCovered - baseCovered)} |',
        '',
    ]
    shown = [row for row in rows if row.status or row.codeChanged or abs(row.delta) >= threshold]
    if shown:
        out += ['| File | master | this PR | covered lines |', '|---|---|---|---|']
        for row in shown[:maxRows]:
            out.append(f'| `{row.source}` | {row.before} | {row.after} '
                       f'| {" ".join(filter(None, [signed(row.delta), row.status]))} |')
        out.append('')
    if len(shown) > maxRows:
        out.append(f'{len(shown) - maxRows} more files changed, see the full comparison.')
    elif len(rows) > len(shown):
        out.append(f'{len(rows) - len(shown)} files changed by less than {threshold} covered lines, '
                   'see the full comparison.')
    elif not rows:
        out.append('No file changed its coverage.')
    return '\n'.join(out).rstrip() + '\n'


def htmlPage(base, head, rows):
    """Returns the totals and every changed file as an HTML page."""
    baseLines, baseCovered = totals(base)
    headLines, headCovered = totals(head)
    cells = ''.join(
        f'<tr><td>{html.escape(row.source)}</td><td>{row.before}</td><td>{row.after}</td>'
        f'<td>{" ".join(filter(None, [signed(row.delta), row.status]))}</td></tr>\n'
        for row in rows)
    return f'''<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Coverage compared to master</title>
<style>body {{ font-family: sans-serif; }} td, th {{ padding: 2px 12px; text-align: right; }}
td:first-child, th:first-child {{ text-align: left; font-family: monospace; }}</style></head>
<body><h2>Coverage compared to master</h2>
<p>Line coverage: {percent(baseLines, baseCovered)} on master, {percent(headLines, headCovered)} here
({signed(headCovered - baseCovered)} covered lines). <a href="index.html">Full report</a></p>
<table><tr><th>File</th><th>master</th><th>this PR</th><th>covered lines</th></tr>
{cells}</table></body></html>
'''


def main():
    """Compares the files given on the command line."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', help='coverage.lcov of master')
    parser.add_argument('head', help='coverage.lcov to compare with it')
    parser.add_argument('--html', help='also write the comparison of every changed file to this file')
    parser.add_argument('--threshold', type=int, default=1,
                        help='leave out of the Markdown the files whose code is unchanged and whose covered lines '
                        'changed by less than this')
    parser.add_argument('--max-rows', type=int, default=30, help='at most this many files in the Markdown')
    parser.add_argument('--oneline', action='store_true', help='print only the change of the totals, as plain text')
    args = parser.parse_args()

    base, head = relativeSources(readLcov(args.base), readLcov(args.head))
    if args.oneline:
        print(oneLine(base, head))
        return
    rows = compare(base, head)
    print(markdown(base, head, rows, args.threshold, args.max_rows), end='')
    if args.html:
        with open(args.html, 'w', encoding='utf-8') as f:
            f.write(htmlPage(base, head, rows))


if __name__ == '__main__':
    main()
