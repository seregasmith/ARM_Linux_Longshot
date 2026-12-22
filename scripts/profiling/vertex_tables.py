"""Summarize RX_VK_LOG_VERTEX_TABLES for one process and a steady-clock interval."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re

ROW = re.compile(r"vk: vertex table ns=(\d+)\.\.(\d+) program=(\d+) binding=(\d+) "
                 r"write=([01]) mask=([0-9a-f]{4}) builds=(\d+)")


def collect(lines, start, end):
    tables = defaultdict(Counter)
    periods = set()
    for line in lines:
        match = ROW.search(line)
        if not match:
            continue
        lo, hi, program, binding, stores, mask, count = match.groups()
        if start <= int(lo) < int(hi) <= end:
            periods.add((int(lo), int(hi)))
            tables[int(program), int(binding), int(stores)][int(mask, 16)] += int(count)
    return tables, periods


def summarize(tables):
    masks = Counter()
    union_empty = stable = writable = 0
    for (_, _, stores), counts in tables.items():
        masks.update(counts)
        union = 0
        for bits in counts:
            union |= bits
        total = sum(counts.values())
        union_empty += (16 - union.bit_count()) * total
        if len(counts) == 1:
            stable += total
        if stores:
            writable += total
    slots = [sum(n for bits, n in masks.items() if bits & (1 << k)) for k in range(16)]
    groups = [sum(n for bits, n in masks.items() if not bits & (15 << k)) for k in range(0, 16, 4)]
    tail = sum((16 - bits.bit_length()) * n for bits, n in masks.items())
    return masks, slots, groups, tail, union_empty, stable, writable


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("start_ns", type=int)
    parser.add_argument("seconds", type=int)
    args = parser.parse_args()
    with args.log.open(errors="replace") as lines:
        tables, periods = collect(lines, args.start_ns, args.start_ns + args.seconds * 10**9)
    if not tables:
        parser.error("No complete vertex table intervals in this sample")
    masks, slots, groups, tail, union_empty, stable, writable = summarize(tables)
    builds = sum(masks.values())
    print("seconds", sum(hi-lo for lo, hi in periods)/1e9, "periods", len(periods))
    print("tables", len(tables), "builds", builds, "writable", writable, "stable", stable)
    print("live by slot", *slots)
    print("empty by group of four", *groups)
    print("empty slots", 16*builds-sum(slots), "trailing", tail, "empty throughout per table", union_empty)
    print("distinct masks", len(masks), "top masks and builds", [(f"{m:04x}", n) for m, n in masks.most_common(12)])


if __name__ == "__main__":
    main()
