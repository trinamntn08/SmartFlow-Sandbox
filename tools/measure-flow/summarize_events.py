"""Summarize the event backlog probe's sample CSV and optional cancellation log."""
from collections import defaultdict
from math import ceil
from pathlib import Path
from statistics import median
import csv
import re
import sys

samples = defaultdict(list)
with Path(sys.argv[1]).open(encoding="utf-8-sig", newline="") as source:
    for row in csv.DictReader(source):
        samples[(row["workload"], row["mode"], row["cache"])].append(row)


def distribution(values):
    values = sorted(values)
    return f"{median(values):.3f} [{values[0]:.3f}, {values[-1]:.3f}] p95 {values[ceil(.95 * len(values)) - 1]:.3f}"


print("Durations are median [min, max] and nearest-rank p95.")
print("| Workload | Mode | Cache | N | Total ms | Peak outstanding | Observer callbacks | Observer max ms | Sampled peak working set KiB |")
print("|---|---|---|---:|---|---|---|---|---|")
for (workload, mode, cache), rows in samples.items():
    intervals = [distribution([float(row[field]) for row in rows]) for field in
                 ("total_ms", "peak_outstanding", "observer_calls", "observer_max_ms", "observed_peak_working_set_kib")]
    print(f"| {workload} | {mode} | {cache} | {len(rows)} | " + " | ".join(intervals) + " |")

if len(sys.argv) > 2:
    cancel = defaultdict(list)
    for line in Path(sys.argv[2]).read_text(encoding="utf-8-sig").splitlines():
        match = re.fullmatch(r"(sequential|parallel) cancel-to-return: ([\d.]+) ms", line.strip())
        if match:
            cancel[match.group(1)].append(float(match.group(2)))
    for mode, samples in cancel.items():
        print(f"{mode} cancellation-to-return ms, {len(samples)} samples: {distribution(samples)}")
