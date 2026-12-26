"""Numerical inspection of original YUV planes, without image output."""
import subprocess
from pathlib import Path
import numpy as np


def frames(clip, start=0, stop=0, stride=15):
    """Select original frames. Luma remains in source code units."""
    width, height, fps = {
        'youtube/glasses-720': (1280,720,30),
        'youtube/glasses-first': (1920,1080,30)
    }.get(clip, (1024,576,60000 / 1001))
    begin = int(round(start * fps))
    args = [
        "ffmpeg", "-v", "error", "-threads", "1", "-filter_threads", "1",
        "-ss", f"{begin / fps:.8f}", "-i", str(Path(".cache/footage") / f"{clip}.mp4"),
        "-an", "-vf", f"select=not(mod(n\\,{stride}))", "-fps_mode", "passthrough"
    ]
    if stop > start:
        end = int(round(stop * fps))
        args += ["-frames:v", str((end-begin+stride-1)//stride)]
    args += ["-pix_fmt", "yuv420p", "-f", "rawvideo", "-"]
    with subprocess.Popen(args, stdout=subprocess.PIPE) as stream:
        index = 0
        area = width*height
        while raw := stream.stdout.read(area * 3 // 2):
            data = np.frombuffer(raw, dtype=np.uint8)
            y = data[:area].reshape(height,width)
            cb, cr = data[area:].reshape(2, height//2, width//2)
            yield (begin + index * stride) / fps, y, cb, cr
            index += 1
        if stream.wait() != 0:
            raise RuntimeError("ffmpeg failed")
