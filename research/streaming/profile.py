"""Extract binding types for the compute modules in this study."""
from pathlib import Path
import re
import subprocess
import sys


def reflect(module):
    subprocess.run(["spirv-val", "--target-env", "vulkan1.2", module], check=True)
    text = subprocess.check_output(["spirv-dis", "--raw-id", module], text=True)
    if "OpEntryPoint GLCompute" not in text:
        raise ValueError(f"{module} requires a compute module")
    if re.search(r"OpDecorate %\d+ DescriptorSet [1-9]", text):
        raise ValueError(f"{module} requires more than one descriptor set")
    defs = dict(re.findall(r"(%\d+) = (Op\w+ [^\n]+)", text))
    slots = {int(i): key for key, i in re.findall(r"OpDecorate (%\d+) Binding (\d+)", text)}
    bindings = ["."] * (max(slots) + 1)
    for i, key in slots.items():
        var = defs[key].split()
        pointer = defs[var[1]].split()
        typ = defs[pointer[2]].split()
        if pointer[1] == "UniformConstant":
            bindings[i] = {"OpTypeImage": "i", "OpTypeSampledImage": "t"}[typ[0]]
        else:
            bindings[i] = {"StorageBuffer": "b", "Uniform": "u"}[pointer[1]]
    offsets = {(ty, i): int(n) for ty, i, n in re.findall(
        r"OpMemberDecorate (%\d+) (\d+) Offset (\d+)", text
    )}

    def span(ty):
        kind, *args = defs[ty].split()
        if kind in ("OpTypeFloat", "OpTypeInt"):
            return int(args[0]) // 8
        if kind == "OpTypeVector":
            return span(args[0]) * int(args[1])
        if kind == "OpTypeStruct":
            return max(offsets[ty, str(i)] + span(child) for i, child in enumerate(args))
        raise ValueError(f"{module} has an unsupported push constant type {kind}")

    size = 0
    for pointer in re.findall(r"OpVariable (%\d+) PushConstant", text):
        size = max(size, span(defs[pointer].split()[2]))
    return module, "".join(bindings), str(size)


if len(sys.argv) < 3:
    raise SystemExit("usage: profile.py <stats executable> <module.comp.spv> ...")
args = [sys.argv[1]]
for path in sys.argv[2:]:
    args.extend(reflect(Path(path)))
subprocess.run(args, check=True)
