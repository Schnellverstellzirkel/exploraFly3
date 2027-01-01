"""Cross-check the adaptive cliff mesh against a fixed-resolution scan.

Run from the repository root with an already built outcrop-scan. The oracle
lives beside private copies of the SPIR-V files, isolated from the game.
"""

import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path


def fixed(source, substitutions):
    for before, after in substitutions.items():
        if source.count(before) != 1:
            raise ValueError(f"Update oracle for changes around {before}")
        source = source.replace(before, after)
    return source


def scan(exe, path, level, compiler):
    substitutions = {
        "strips.comp": {"int(clamp(ceil(log2(factor)),0.,5.))": str(level)},
        "strips.vert": {"int(clamp(ceil(log2(f)),0.,5.))": str(level), "bit<5 &&": "false &&"},
        "strips_end.comp": {"triangleLimit=4000000u": "triangleLimit=134217728u"},
    }
    with tempfile.TemporaryDirectory() as temp:
        dest = Path(temp)
        shutil.copy2(exe, dest)
        (dest / "shaders").mkdir()
        for shader in (exe.parent / "shaders").glob("*.spv"):
            shutil.copyfile(shader, dest / "shaders" / shader.name)
        for key, changes in substitutions.items():
            src = Path("shaders") / key
            (dest / key).write_text(fixed(src.read_text(), changes))
            subprocess.run(
                [
                    compiler,
                    "-V",
                    "--target-env",
                    "vulkan1.2",
                    "-Ishaders",
                    dest / key,
                    "-o",
                    dest / "shaders" / (key + ".spv"),
                ],
                check=True,
            )
        run = subprocess.run([dest / exe.name, path], text=True, stdout=subprocess.PIPE, check=True)
        print(run.stdout, end="")
        samples = [row for row in run.stdout.splitlines() if row.startswith("strips ")]
        if len(samples) != 10 or any("fallback 0" not in row for row in samples):
            raise RuntimeError("Fixed reference must cover all cliffs without fallback")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--level", type=int, choices=[3, 4], default=4)
    local = Path(".deps/usr/bin/glslangValidator")
    parser.add_argument("--glsl", default=local if local.exists() else "glslangValidator")
    opts = parser.parse_args()
    scan(opts.executable, opts.output, opts.level, opts.glsl)
