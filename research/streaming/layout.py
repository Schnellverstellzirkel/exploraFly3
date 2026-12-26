"""Compile isolated water-shadow orderings from the live land pass."""
from pathlib import Path
import shutil
import subprocess
import sys


def modify(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Expected exactly one occurrence of {old}")
    return text.replace(old, new)


def compile_variant(build, code):
    if code not in ("7-base", "7-w", "7-c"):
        raise ValueError(f"Unknown land ordering {code}")
    output = build / f"land-{code}"
    source = output / "src"
    source.mkdir(parents=True, exist_ok=True)
    for shader in [*Path("shaders").glob("*.glsl"), Path("shaders/land.comp")]:
        shutil.copyfile(shader, source / shader.name)
    (output / "shaders").mkdir(exist_ok=True)

    # Retain exactly one sample per receiver, changing only how many
    # intermediates are live when the terrain envelope is decoded.
    p = source / "water.glsl"
    text = p.read_text()
    early = ("    // Evaluate terrain occlusion before wave intermediates are live.\n"
             "    float sunlight=airLight(occlusion,cell,level);\n")
    if code == "7-base":
        text = modify(text, early, "")
        text = modify(text, "cloudLight(p.xy,level)*sunlight*planeShade",
                      "cloudLight(p.xy,level)*airLight(occlusion,cell,level)*planeShade")
    elif code == "7-c":
        text = modify(text, "cloudLight(p.xy,level)*sunlight*planeShade", "sunlight*planeShade")
        text = modify(text, "float sunlight=airLight", "float sunlight=cloudLight(p.xy,level)*airLight")
    p.write_text(text)

    glsl = Path(".deps/usr/bin/glslangValidator")
    binary = output / "shaders/land.comp.spv"
    subprocess.run([glsl if glsl.exists() else "glslangValidator", "-V", "--target-env", "vulkan1.2",
                    "-I" + str(source), source / "land.comp", "-o", binary],
                   check=True)
    subprocess.run(["spirv-val", "--target-env", "vulkan1.2", binary], check=True)


if len(sys.argv) < 3:
    raise SystemExit("usage: layout.py <build directory> 7-base 7-w 7-c")
for variant in sys.argv[2:]:
    compile_variant(Path(sys.argv[1]), variant)
