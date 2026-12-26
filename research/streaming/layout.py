"""Compile isolated water-shadow orderings from the live land pass."""
from pathlib import Path
import shutil
import subprocess
import sys


def modify(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Expected exactly one occurrence of {old}")
    return text.replace(old, new)


def order_water(text, code):
    # First recover the original position, immediately after reflection UVs.
    early = ("    // Evaluate terrain occlusion before wave intermediates are live.\n"
             "    float sunlight=airLight(occlusion,cell,level);\n")
    if early in text:
        text = modify(text, early, "")
        text = modify(text, "cloudLight(p.xy,level)*sunlight*planeShade",
                      "cloudLight(p.xy,level)*airLight(occlusion,cell,level)*planeShade")
    sample = "airLight(occlusion,cell,level)"
    beam = ("    float terrainShadow=cloudLight(p.xy,level)*" + sample
            + "*planeShade(aircraftMap,p,n);\n    vec3 beam=direct.rgb*terrainShadow;\n")
    text = modify(text, beam, "")
    sites = {
        "7-base": (None, None),
        "7-w": ("float mpp=", None),
        "7-c": ("float mpp=", None),
        "7-site": ("WaterSite site=", None),
        "7-wave": ("Ripples ripple=", None),
        "7-normal": ("vec3 n=normalize", None),
        "7-dot": ("float nv=clamp", None),
        "7-flat": ("vec3 flatReflection=", None),
        "7-n": (None, "float sigma2="),
        "7-late": (None, "vec3 incoming="),
        "7-split": ("float mpp=", "vec3 incoming="),
        "7-short": ("float mpp=", "float sigma2="),
        "7-full": (None, "vec3 flatReflection="),
    }
    if code not in sites:
        raise ValueError(f"Unknown land ordering {code}")
    sun_at, beam_at = sites[code]
    if sun_at:
        if code == "7-c":
            sample = "cloudLight(p.xy,level)*" + sample
        beam = modify(beam, sample, "sunlight")
        key = "    " + sun_at
        text = modify(text, key, "    float sunlight=" + sample + ";\n" + key)
    if beam_at:
        key = "    " + beam_at
        return modify(text, key, beam + key)
    key = "    vec2 uv=reflectUv(reflected);\n"
    return modify(text, key, key + beam)


def compile_variant(build, code):
    water = order_water(Path("shaders/water.glsl").read_text(), code)
    output = build / f"land-{code}"
    source = output / "src"
    source.mkdir(parents=True, exist_ok=True)
    for shader in [*Path("shaders").glob("*.glsl"), Path("shaders/land.comp")]:
        shutil.copyfile(shader, source / shader.name)
    (output / "shaders").mkdir(exist_ok=True)

    (source / "water.glsl").write_text(water)

    glsl = Path(".deps/usr/bin/glslangValidator")
    binary = output / "shaders/land.comp.spv"
    subprocess.run([glsl if glsl.exists() else "glslangValidator", "-V", "--target-env", "vulkan1.2",
                    "-I" + str(source), source / "land.comp", "-o", binary],
                   check=True)
    subprocess.run(["spirv-val", "--target-env", "vulkan1.2", binary], check=True)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit("usage: layout.py <build directory> 7-base 7-w 7-n 7-c")
    for variant in sys.argv[2:]:
        compile_variant(Path(sys.argv[1]), variant)
