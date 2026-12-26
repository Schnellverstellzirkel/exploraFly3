#!/usr/bin/env python3
"""Verify three local video-only references and read their native Y'CbCr samples."""

import json
import subprocess
from dataclasses import dataclass
from fractions import Fraction
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2] / ".cache" / "video"
W, H = 1920, 1080


@dataclass(frozen=True)
class Clip:
    id: int
    rate: Fraction
    count: int
    digest: str

    @property
    def path(self):
        return ROOT / f"{self.id}.mp4"

    def verify(self):
        data = json.loads(subprocess.check_output([
            "ffprobe", "-v", "error", "-show_entries",
            "stream=codec_type,codec_name,width,height,pix_fmt,r_frame_rate,"
            "color_range,color_space,time_base:packet=pts", "-of", "json", self.path,
        ]))
        if len(data["streams"]) != 1:
            raise ValueError(f"{self.path} should contain only one video track")
        stream = data["streams"][0]
        fields = ("codec_type", "codec_name", "width", "height", "pix_fmt", "r_frame_rate")
        expected = ("video", "h264", W, H, "yuv420p", str(self.rate))
        if tuple(stream[k] for k in fields) != expected:
            raise ValueError(f"{self.id} has unexpected format {stream}")
        time_base = Fraction(stream["time_base"])
        pts = sorted(int(p["pts"]) for p in data["packets"])
        if len(pts) != self.count:
            raise ValueError(f"{self.id} has {len(pts)} packets, expected {self.count}")
        error = max(abs(p * time_base - i / self.rate) for i, p in enumerate(pts))
        if error > time_base:
            raise ValueError(f"{self.id} has >1 tick of PTS drift: {error}")
        # Hash encoded video packets, independent of container metadata.
        result = subprocess.check_output([
            "ffmpeg", "-v", "error", "-nostdin", "-i", self.path,
            "-map", "0:v:0", "-c:v", "copy", "-f", "hash", "-hash", "sha256", "-",
        ], text=True).strip()
        if result != f"SHA256={self.digest}":
            raise ValueError(f"{self.id} differs from the measured source, got {result}")
        print(f"{self.id}: {self.path.stat().st_size} bytes, {self.count} frames "
              f"at {self.rate}, {self.count / float(self.rate):.4f} s, "
              f"PTS max error {float(error) * 1e6:.2f} µs, "
              f"{stream.get('color_space', 'untagged')}/{stream.get('color_range', 'untagged')}, "
              "only H.264 video, hash verified")

    def read(self, start, count, step=1):
        """Yield (frame number, Y, Cb, Cr) at native resolution. No colour conversion."""
        import numpy as np

        first = round(float(start * self.rate))
        if first < 0 or count <= 0 or step <= 0 or first + (count - 1) * step >= self.count:
            raise ValueError("outside the source")
        # A quarter frame early avoids ambiguity when rescaling time bases.
        seek = max(0, (first - 0.25) / float(self.rate))
        cmd = [
            "ffmpeg", "-v", "error", "-xerror", "-nostdin", "-threads", "2",
            "-ss", f"{seek:.8f}", "-i", self.path, "-map", "0:v:0",
            "-vf", rf"select=not(mod(n\,{step}))", "-fps_mode", "passthrough",
            "-frames:v", str(count), "-threads", "1", "-f", "rawvideo",
            "-pix_fmt", "yuv420p", "-",
        ]
        plane = W * H
        size = plane * 3 // 2
        with subprocess.Popen(cmd, stdout=subprocess.PIPE) as proc:
            try:
                for j in range(count):
                    frame = np.frombuffer(proc.stdout.read(size), dtype=np.uint8)
                    if len(frame) != size:
                        raise ValueError(f"{self.id} short read at sample {j}")
                    y = frame[:plane].reshape(H, W)
                    cb, cr = frame[plane:].reshape(2, H // 2, W // 2)
                    yield first + step * j, y, cb, cr
            except BaseException:
                # A partially consumed generator must not wait on a full pipe.
                proc.kill()
                raise
            if proc.wait():
                raise subprocess.CalledProcessError(proc.returncode, cmd)


ARIZONA = Clip(593020, Fraction(30000, 1001), 901,
               "117987238a8038528f7ebba215e3a3f25ae2c92ae065436cebf3e6df9bb10da7")
NEVADA = Clip(835450, Fraction(60000, 1001), 3000,
              "d85c442aa6a15540e025a37c714af8ada9e8d9459a17c4b90436faac052debf4")
WALES = Clip(840385, Fraction(60000, 1001), 8697,
             "348ba8924b134a040da157d78b447865e04e915cc367d6a014918b69d4cab9e8")

if __name__ == "__main__":
    for clip in (ARIZONA, NEVADA, WALES):
        clip.verify()
