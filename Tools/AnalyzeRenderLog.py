"""Summarize recorded renderer CSVs without launching/building the game.
Usage: python Tools/AnalyzeRenderLog.py PATH_frames.csv --skip-seconds 5
"""
import argparse
import csv
import math
from pathlib import Path
import re
import statistics

CONFIG = ("hdr", "post_enabled", "compact", "exposure", "bloom", "edge", "vignette", "viewport_width", "viewport_height")
METRICS = ("frame_interval_ms", "cpu_render_ms", "swap_ms", "update_ms", "scene_update_ms", "scene_render_ms", "post_cpu_ms", "draw_total", "world", "hud", "bloom_extract", "bloom_blur", "bloom_wide", "edge_blur", "composite", "dynamic_upload_bytes", "static_upload_bytes", "mesh_objects", "triangle_instances", "cache_hits", "cache_loads", "cache_builds", "cache_vertices", "cache_ms")


def percentile(values, fraction):
    data = sorted(values)
    if not data:
        return None
    index = (len(data) - 1) * fraction
    low = math.floor(index)
    high = math.ceil(index)
    return data[low] + (data[high] - data[low]) * (index - low)


def load_frames(path):
    records, malformed = [], 0
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream)
        required = ("frame", "elapsed_ms", *CONFIG, *METRICS)
        missing = set(required) - set(reader.fieldnames or [])
        if missing:
            raise ValueError("Unsupported CSV schema; missing: " + ", ".join(sorted(missing)))
        for row in reader:
            try:
                record = {key: float(row[key]) for key in required}
                if not all(math.isfinite(value) for value in record.values()):
                    raise ValueError("Non-finite value")
                records.append(record)
            except (ValueError, TypeError, KeyError):
                malformed += 1
    return records, malformed


def load_gpu(path):
    result = {}
    if path.exists():
        with path.open(encoding="utf-8-sig", newline="") as stream:
            for row in csv.DictReader(stream):
                try:
                    frame, ms = int(row["frame"]), float(row["gpu_render_ms"])
                    if ms >= 0 and math.isfinite(ms):
                        result[frame] = ms
                except (ValueError, TypeError, KeyError):
                    pass
    return result


def seeds_from_events(path):
    result = []
    if path.exists():
        for line in path.read_text(encoding="utf-8-sig", errors="replace").splitlines():
            match = re.search(r"frame=(\d+) \[level_seed\] (\d+)", line)
            if match:
                # Events emitted during Update precede the next BeginFrame.
                result.append((int(match[1]) + 1, match[2]))
    return sorted(result)


def segments(records, seed_events):
    groups, current = [], []
    previous_key = None
    seed = "unknown"
    event_index = 0
    for record in records:
        while event_index < len(seed_events) and seed_events[event_index][0] <= record["frame"]:
            seed = seed_events[event_index][1]
            event_index += 1
        key = (seed, *(record[name] for name in CONFIG))
        if current and (key != previous_key or record["frame_interval_ms"] <= 0):
            groups.append((previous_key, current))
            current = []
        current.append(record)
        previous_key = key
    if current:
        groups.append((previous_key, current))
    return groups


def analyze(path, skip_seconds=5):
    if skip_seconds < 0:
        raise ValueError("--skip-seconds must be nonnegative")
    records, malformed = load_frames(path)
    prefix = path.name.removesuffix("_frames.csv")
    gpu_path = path.with_name(prefix + "_gpu.csv")
    events_path = path.with_name(prefix + "_events.log")
    gpu = load_gpu(gpu_path)
    lines = ["# Renderer session analysis", "", f"Source: `{path}`", "",
             f"Parsed frames: {len(records)}; malformed/incomplete rows skipped: {malformed}.",
             f"Warmup excluded separately for each contiguous settings/seed segment: {skip_seconds:g} s.", "",
             "Values below are computed from the supplied log, not estimates. CPU scopes overlap; do not sum them.",
             "GPU timings are joined by frame ID, exclude swap, and may be missing when queries were unavailable.", ""]
    totals = {key: sum(row[key] for row in records) for key in ("cache_loads", "cache_builds", "static_upload_bytes")}
    lines += ["Frame-recorded cache totals (startup events before the first frame are in events.log):",
              f"loads={totals['cache_loads']:.0f}, builds={totals['cache_builds']:.0f}, static uploads={totals['static_upload_bytes']/1024:.1f} KiB", ""]
    for number, (key, rows) in enumerate(segments(records, seeds_from_events(events_path)), 1):
        settings = dict(zip(CONFIG, key[1:]))
        usable = [row for row in rows if row["elapsed_ms"] - rows[0]["elapsed_ms"] >= skip_seconds * 1000 and row["frame_interval_ms"] > 0]
        mode = "compact" if settings["compact"] else "reference"
        lines += [f"## Segment {number}: {mode}, seed {key[0]}", "",
                  f"Frames {int(rows[0]['frame'])}–{int(rows[-1]['frame'])}; viewport {settings['viewport_width']:.0f}×{settings['viewport_height']:.0f}.",
                  "Settings: " + ", ".join(f"{name}={value:g}" for name, value in settings.items()), ""]
        if not usable:
            lines += ["Insufficient samples after warmup exclusion. Record longer or lower --skip-seconds.", ""]
            continue
        fps = len(usable) * 1000 / sum(row["frame_interval_ms"] for row in usable)
        lines += [f"Measured FPS: **{fps:.2f}** over {len(usable)} retained frames.", "",
                  "| Metric | Mean | Median | P95 | Max |", "|---|---:|---:|---:|---:|"]
        for metric in METRICS:
            values = [row[metric] for row in usable]
            lines.append(f"| {metric} | {statistics.mean(values):.3f} | {statistics.median(values):.3f} | {percentile(values, .95):.3f} | {max(values):.3f} |")
        values = [gpu[int(row["frame"])] for row in usable if int(row["frame"]) in gpu]
        if values:
            lines.append(f"| gpu_render_ms | {statistics.mean(values):.3f} | {statistics.median(values):.3f} | {percentile(values, .95):.3f} | {max(values):.3f} |")
        lines += ["", f"GPU sample coverage: {len(values)}/{len(usable)}.", ""]
    lines += ["## Interpretation", "",
              "- Compare identical viewport, seed, camera route, build configuration, and effect settings.",
              "- Compare cold-start and warm-cache runs separately. Cache misses/upload spikes can cause first-appearance stalls.",
              "- F7 isolates post-processing mode changes; it does not restore the old CPU mesh-generation renderer.",
              "- Draw reduction alone is not proof of an FPS improvement. Compare CPU render, GPU render, swap, and frame P95.",
              "- GPU timer ranges can include idle gaps while the CPU prepares commands; GPU capture is needed for finer attribution.",
              "- Logging and the existing 16 ms GLUT timer affect wall-clock FPS; do not infer an uncapped maximum FPS."]
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("frames", type=Path)
    parser.add_argument("--skip-seconds", type=float, default=5)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    try:
        report = analyze(args.frames, args.skip_seconds)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    destination = args.output or args.frames.with_suffix(".analysis.md")
    destination.write_text(report, encoding="utf-8")
    print(destination)


if __name__ == "__main__":
    main()
