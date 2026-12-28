"""Static Bell measurements. Run one VST3 per process to isolate plugin IDs."""

import argparse
import csv
import itertools
import math
from pathlib import Path

import numpy as np
from pedalboard import load_plugin

RATES = (44100, 48000, 96000)
CENTRES = (1000, 8000, 12000, 16000, 20000)
QS = (0.5, 1, 2, 4, 10)
GAINS = (-12, -6, 6, 12)


def target(f, fc, q, g):
    a = 10 ** (g / 40)
    s = 1j * f / fc
    return 20 * np.log10(abs((s * s + s * a / q + 1) / (s * s + s / (a * q) + 1)))


def measure(p, eq, sr, fc, q, g):
    values = {
        "in_use" if eq else "used": 1,
        "frequency_hz" if eq else "frequency": math.log(fc / 10, 3000),
        "gain_db" if eq else "gain": 0.5 + g / 60,
        "q": math.log(q / 0.025, 1600),
    }
    for key, v in values.items():
        control = p.parameters["band_1_" + key]
        control.raw_value = v
        if abs(control.raw_value - v) > 1e-6:
            raise ValueError(key)
    x = np.zeros((2, sr), dtype=np.float32)
    x[:, 8192] = 0.125
    y = p.process(x, sr, buffer_size=512)
    if (
        y.shape != x.shape
        or not np.isfinite(y).all()
        or not np.allclose(y[0], y[1], atol=1e-6)
        or abs(y[:, -256:]).max() > 1e-7
    ):
        raise ValueError("Invalid stereo impulse response")
    return 20 * np.log10(abs(np.fft.rfft(y[0].astype(float))) * 8)


def width(m, fc, g):
    z = m * np.sign(g) - abs(g) / 2
    crossings = np.flatnonzero(np.diff(z >= 0))
    if len(crossings) != 2:
        return ""
    lo, hi = crossings - z[crossings] / np.diff(z)[crossings]
    return fc / (hi - lo)


def run(role, path, out):
    eq = role == "eq1"
    p = load_plugin(str(path.resolve()))
    if (
        str(p.band_1_shape) != "Bell"
        or p.auto_gain
        or (not eq and str(p.processing_mode) != "Zero Latency")
    ):
        raise ValueError("Check startup state")
    with out.open("x", newline="") as stream:
        writer = None
        for sr in RATES:
            f = np.arange(sr // 2 + 1)
            for fc, q, g in itertools.product(CENTRES, QS, GAINS):
                ref = target(f, fc, q, g)
                for scale in (1,) if eq else (1, math.sqrt(2)):
                    m = measure(p, eq, sr, fc, q * scale, g)
                    k = int(np.argmax(m * np.sign(g)))
                    err = abs(m - ref)
                    row = {
                        "rate": sr,
                        "centre": fc,
                        "q": q,
                        "gain": g,
                        "scale": scale,
                        "control_q": p.parameters["band_1_q"].string_value,
                        "centre_db": m[fc],
                        "extreme_db": m[k],
                        "extreme_hz": k,
                        "width_q": width(m, fc, g),
                        "max_error_db": max(err),
                        "error_hz": int(np.argmax(err)),
                        "audio_error_db": max(err[20:20001]),
                        "nyquist_db": m[-1],
                    }
                    row.update(
                        {
                            f"db_{i}": m[i]
                            for i in [500, 1000, 2000, 8000, 12000, 16000, 18000, 20000]
                        }
                    )
                    if writer is None:
                        writer = csv.DictWriter(
                            stream, fieldnames=list(row), lineterminator="\n"
                        )
                        writer.writeheader()
                    writer.writerow(
                        {
                            k: round(float(v), 7)
                            if isinstance(v, (float, np.floating))
                            else v
                            for k, v in row.items()
                        }
                    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("role", choices=["eq1", "pro-q"])
    parser.add_argument("plugin", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    run(args.role, args.plugin, args.out)
