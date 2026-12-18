"""Analyze local AUHAL stereo captures. All time statistics are in milliseconds."""
import csv
import sys
from pathlib import Path

import numpy as np


def edges(signal, expected, fraction):
    high = signal >= signal.max() * fraction
    rises = np.flatnonzero(~high[:-1] & high[1:]) + 1
    falls = np.flatnonzero(high[:-1] & ~high[1:]) + 1
    if high[0] or high[-1] or len(rises) != expected or len(falls) != expected:
        raise ValueError(f"{fraction:.0%} threshold: expected {expected}, found {len(rises)} rises and {len(falls)} falls")
    return rises, falls


def summary(name, ms):
    middle = np.median(ms)
    absolute = np.abs(ms - middle)
    print(f"{name:24s} {ms.min():10.4f} {middle:10.4f} {ms.max():10.4f}"
          f" {np.percentile(absolute, 95):10.4f} {absolute.max():10.4f}")


def error_stats(name, ms):
    absolute = np.abs(ms)
    print(f"{name:24s} {np.median(absolute):10.4f} {np.percentile(absolute,95):10.4f}"
          f" {absolute.max():10.4f} {np.sum(absolute>1):10d}")


def analyze(directory):
    with (directory / "send.csv").open() as stream:
        rows = list(csv.DictReader(stream))
    bpm = int(rows[0]["bpm"])
    n = len(rows)
    if n not in (8, 128) or any(
        (int(row["beat"]), int(row["position"]), int(row["bpm"])) != (i+1, 1+i%4, bpm)
        for i, row in enumerate(rows)
    ):
        raise ValueError("unexpected send sequence")
    samples = np.fromfile(directory / "tr.f32", dtype="<f4").reshape(-1, 2)
    if (len(samples) != 44100 * (round(60*n/bpm) + 2)
            or not np.isfinite(samples).all() or np.abs(samples).max() >= 0.99):
        raise ValueError("incomplete or clipped capture")
    print(f"{bpm} BPM, {n} beats, {len(samples)} frames, 44100 Hz")
    print("ms                              min     median        max   p95|dev|   max|dev|")
    channels = []
    for c, signal in enumerate(samples.T):
        count = n if c == 0 else n // 4
        up, down = edges(signal, count, .45)
        channels.append((up, down))
        shifts = [np.max(np.abs(edges(signal, count, fraction)[0] - up)) for fraction in (.35, .55)]
        print(f"TR{c+1} x{count}, peak {20*np.log10(signal.max()):.2f} dBFS, threshold sweep max rise shift {max(shifts)} samples")
        summary("rise interval", np.diff(up) / 44.1)
        summary("high width", (down-up) / 44.1)
    (beat, off), (bar, bar_off) = channels
    summary("TR2 minus TR1", (bar-beat[::4]) / 44.1)
    target, before, after = [np.array([int(row[key]) for row in rows], dtype=np.int64)
                             for key in ("target_ns", "before_ns", "after_ns")]
    summary("Mac dispatch lateness", (before-target)/1e6)
    summary("sendto duration", (after-before)/1e6)
    interval = np.diff(beat) / 44.1
    summary("TR1 interval - target", interval - 60000/bpm)
    summary("TR1 interval - dispatch", interval - np.diff(before)/1e6)
    elapsed = (beat-beat[0]) / 44.1
    summary("TR1 relative to grid", elapsed - np.arange(n)*60000/bpm)
    print("Absolute error (ms)          median        p95        max    >1ms (#)")
    error_stats("TR1 vs nominal", interval - 60000/bpm)
    error_stats("TR1 vs Mac dispatch", interval - np.diff(before)/1e6)
    error_stats("TR2 vs nominal", np.diff(bar)/44.1 - 240000/bpm)
    with (directory / "edges.csv").open("w") as stream:
        output = csv.writer(stream)
        output.writerow(["beat", "TR1_rise_sample", "TR1_fall_sample", "TR2_rise_sample", "TR2_fall_sample"])
        for i in range(n):
            pair = ("", "") if i % 4 else (bar[i//4], bar_off[i//4])
            output.writerow([i+1, beat[i], off[i], *pair])


if __name__ == "__main__":
    for folder in sys.argv[1:]:
        analyze(Path(folder))
