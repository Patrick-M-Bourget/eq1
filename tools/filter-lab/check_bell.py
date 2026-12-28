"""Validate saved VST3 sweeps against the lab model and print comparison metrics."""

import argparse
import csv
import itertools
import math
from pathlib import Path

from filterlab import bell


def read(path, pro=False):
    data = {}
    expected = set(
        itertools.product(
            (44100, 48000, 96000),
            (1000, 8000, 12000, 16000, 20000),
            (0.5, 1, 2, 4, 10),
            (-12, -6, 6, 12),
            (1, 1.4142136) if pro else (1,),
        )
    )
    with path.open(newline="") as file:
        for raw in csv.DictReader(file):
            row = {k: float(v) for k, v in raw.items() if v}
            key = tuple(row[k] for k in ("rate", "centre", "q", "gain", "scale"))
            _sr, _fc, q, g, scale = key
            if key not in expected or not all(map(math.isfinite, row.values())):
                raise ValueError(f"Duplicate or invalid measurement {key}")
            expected.remove(key)
            if (
                abs(row["control_q"] - q * scale)
                > (0.005 if q * scale >= 10 else 0.001)
                or abs(row["centre_db"] - g) > 0.001
            ):
                raise ValueError(f"Control or gain mismatch {key}")
            data[key] = row
    if expected:
        raise ValueError(f"Missing {len(expected)} rows")
    return data


def check(before, after, pro):
    ratios = []
    mapped = []
    for key, row in after.items():
        sr, fc, q, g, _ = key
        if row["audio_error_db"] > 1 or row["max_error_db"] > abs(g) * 0.10:
            raise ValueError(f"Skirt outside grid tolerance {key}")
        if 0.35 <= 2 * fc / sr <= 0.91 and abs(row["extreme_hz"] - fc) > 1:
            raise ValueError(f"Displaced extremum {key}")
        model = bell(sr, fc, g, q)[0][0]
        for f in (500, 1000, 2000, 8000, 12000, 16000, 18000, 20000):
            db = row[f"db_{f}"]
            if (
                abs(20 * math.log10(abs(model.response(2 * math.pi * f / sr))) - db)
                > 0.001
            ):
                raise ValueError(f"Model mismatch {key} at {f}")
        if fc == 1000:
            ratios.append(pro[key]["width_q"] / row["width_q"])
            mapped.append(pro[(*key[:4], 1.4142136)]["width_q"] / row["width_q"])
            if abs(mapped[-1] - 1) > 0.005 or abs(row["width_q"] / q - 1) > 0.005:
                raise ValueError(f"Bandwidth mismatch {key}")
    print(
        "1 kHz Pro-Q / eq1 measured Q range, equal then mapped",
        min(ratios),
        max(ratios),
        min(mapped),
        max(mapped),
    )
    for rate in (44100, 48000, 96000):

        def errors(data, scale=1, rate=rate):
            return [
                v["audio_error_db"]
                for k, v in data.items()
                if k[0] == rate and k[-1] == scale
            ]

        print(
            rate,
            "worst audio-band error, before / after / mapped reference",
            max(errors(before)),
            max(errors(after)),
            max(errors(pro, 1.4142136)),
        )
    changes = [
        after[k]["audio_error_db"] - v["audio_error_db"] for k, v in before.items()
    ]
    print(
        "Improved / unchanged / worse (0.001 dB deadband)",
        sum(d < -0.001 for d in changes),
        sum(abs(d) <= 0.001 for d in changes),
        sum(d > 0.001 for d in changes),
    )
    print("Largest increase", max(changes))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    folder = Path(__file__).parent / "evidence"
    for name in ("before", "eq1", "pro-q"):
        parser.add_argument("--" + name, type=Path, default=folder / (name + ".csv"))
    args = parser.parse_args()
    check(read(args.before), read(args.eq1), read(args.pro_q, True))
