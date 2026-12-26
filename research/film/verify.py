"""Check readback and game-audio fidelity without opening a display or audio device."""
import json
from fractions import Fraction
from pathlib import Path
import subprocess
import sys

import numpy as np


def probe(path):
    command = ["ffprobe", "-v", "error", "-threads", "1", "-count_frames",
               "-show_packets", "-show_streams", "-show_format", "-show_entries",
               "packet=stream_index,pts,duration,size:stream:format:format_tags", "-of", "json", str(path)]
    data = json.loads(subprocess.check_output(command))
    assert len(data["streams"]) == 2, "Unexpected number of streams"
    assert "Kartverket" in str(data["format"].get("tags", {})), "Missing terrain credit"
    v, a = data["streams"]
    video = sorted(int(p["pts"]) for p in data["packets"] if p["stream_index"] == 0)
    audio = [p for p in data["packets"] if p["stream_index"] == 1]
    tick, period = Fraction(v["time_base"]), 1 / Fraction(v["avg_frame_rate"])
    assert len(video) == int(v["nb_read_frames"])
    for i, t in enumerate(video):
        assert abs(t * tick - i * period) <= tick / 2, f"Bad timestamp on frame {i}"
    if path.suffix == ".mkv":
        tick = Fraction(a["time_base"])
        samples = 0
        for p in audio:
            assert abs(int(p["pts"]) * tick - Fraction(samples, 48000)) <= tick / 2
            samples += int(p["size"]) // 8
    else:
        for left, right in zip(audio, audio[1:]):
            assert int(left["pts"]) + int(left["duration"]) == int(right["pts"])
        assert int(audio[-1]["pts"]) + int(audio[-1]["duration"]) == int(a["duration_ts"])
    return v, a


def decode_command(path, stream, *args):
    return ["ffmpeg", "-v", "error", "-xerror", "-nostdin", "-threads", "1",
            "-filter_threads", "1", "-i", str(path), "-map", f"0:{stream}",
            "-threads", "1", *args, "-"]


def video_error(path, count, frame_bytes, lossless):
    command = decode_command(path, "v", "-fps_mode", "passthrough", "-pix_fmt", "rgba",
                             "-f", "rawvideo")
    total = 0.
    # Keep one frame from each stream, independent of clip length.
    with open(str(path) + ".rgba", "rb") as src, subprocess.Popen(command, stdout=subprocess.PIPE) as dec:
        for i in range(count):
            expected, actual = src.read(frame_bytes), dec.stdout.read(frame_bytes)
            assert len(actual) == len(expected) == frame_bytes, f"Incomplete frame {i}"
            if lossless:
                assert expected == actual, f"RGBA mismatch in frame {i}"
            else:
                a = np.frombuffer(expected, dtype=np.uint8).reshape(-1, 4)
                b = np.frombuffer(actual, dtype=np.uint8).reshape(-1, 4)
                delta = np.subtract(a[:, :3], b[:, :3], dtype=np.float32)
                total += np.square(delta, out=delta).sum(dtype=np.float64)
        assert not src.read(1) and not dec.stdout.read(1), "Incorrect frame count"
        assert dec.wait() == 0, "Failed video decode"
    return total / (count * frame_bytes // 4 * 3)


def verify(path):
    v, a = probe(path)
    lossless = path.suffix == ".mkv"
    assert v["codec_name"] == ("ffv1" if lossless else "h264")
    assert a["codec_name"] == ("pcm_f32le" if lossless else "aac")
    assert int(a["sample_rate"]) == 48000 and int(a["channels"]) == 2
    assert float(v["start_time"]) == float(a["start_time"]) == 0.
    assert v["color_transfer"] == "iec61966-2-1" and v["color_primaries"] == "bt709"
    if not lossless:
        assert v["color_space"] == "bt709" and v["color_range"] == "tv"
        assert v["pix_fmt"] == "yuv420p" and v["chroma_location"] == "left"
        with open(path, "rb") as f:
            start = f.read(65536)
            assert 0 < start.index(b"moov") < start.index(b"mdat"), "MP4 is not faststart"

    source = np.fromfile(str(path) + ".f32", dtype="<f4").reshape(-1, 2)
    width, height = v["width"], v["height"]
    frame_bytes = 4 * width * height
    count = int(v["nb_read_frames"])
    rate = Fraction(v["avg_frame_rate"])
    assert abs(Fraction(48000 * count, 1) / rate - len(source)) <= Fraction(1, 2)
    if not lossless:
        assert int(a["duration_ts"]) == len(source), "AAC edit duration"
        assert Fraction(v["time_base"]) * int(v["duration_ts"]) == count / rate
    command = decode_command(path, "a", "-f", "f32le")
    audio = np.frombuffer(subprocess.check_output(command), dtype="<f4").reshape(-1, 2)
    mse = video_error(path, count, frame_bytes, lossless)
    assert np.isfinite(audio).all()
    assert np.any(source) and np.any(source[:, 0] != source[:, 1])
    if lossless:
        assert audio.tobytes() == source.tobytes(), "PCM mismatch"
        result = "RGBA and stereo float PCM identical"
    else:
        extra = len(audio) - len(source)
        assert 0 <= extra < 1024, "Unexpected AAC tail length"
        audio = audio[:len(source)]
        # Account for AAC encoder priming via the container edit list. The
        # whole waveform and each channel must correlate at zero delay.
        assert np.any(audio) and np.max(np.abs(audio)) < 1.
        corr = [np.corrcoef(x, y)[0, 1] for x, y in zip(source.T, audio.T)]
        assert min(corr) > .95, f"Low audio correlation {corr}"
        psnr = 10. * np.log10(255 ** 2 / mse) if mse else float("inf")
        assert psnr > 26., f"Low decoded RGB fidelity {psnr:.2f}"
        result = (f"RGB {psnr:.2f} dB PSNR, L/R r={corr[0]:.5f}/{corr[1]:.5f}, "
                  f"AAC decoder tail {extra} samples")
    print(f"{path.name} · {width}x{height} · {count} frames, {rate} Hz · "
          f"{len(source)} stereo samples · {path.stat().st_size} bytes · {result}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit("Pass one or more .mp4 or .mkv fixture paths")
    for item in sys.argv[1:]:
        verify(Path(item))
