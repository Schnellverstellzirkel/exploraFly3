"""Verify unstripped production modules against the renderer's C++ layout."""

import re
import subprocess
import sys
from pathlib import Path


def output(*args):
    return subprocess.check_output(args, text=True)


def verify(module, expected):
    def check(ok, reason):
        if not ok:
            raise SystemExit(f"{module} {reason}")

    subprocess.run(["spirv-val", "--target-env", "vulkan1.2", module], check=True)
    text = output("spirv-dis", "--raw-id", module)
    names = dict(re.findall(r'OpName (%\d+) "(\w+)"', text))
    fields = {(id_, idx): field for id_, idx, field in
              re.findall(r'OpMemberName (%\d+) (\d+) "(\w+)"', text)}
    offsets = re.findall(r"OpMemberDecorate (%\d+) (\d+) Offset (\d+)", text)
    structs = {}
    for id_, idx, offset in offsets:
        if names.get(id_) in expected:
            structs.setdefault(id_, {})[fields[id_, idx]] = offset
    for id_, layout in structs.items():
        name = names[id_]
        check(layout == expected[name], f"{name} layout {layout} differs from C++ {expected[name]}")
    scene = any(names[i] == "SceneBlock" for i in structs)
    if scene:
        check({names[i] for i in structs} == expected.keys(), "missing nested struct")

    # Follow the display descriptor's actual variable, pointer and image types.
    # A sampled texture can also say Unknown, so a plain text search is insufficient.
    stem = module.name.split(".")[0]
    displays = {"print": 2, "optics": 3, "flightdeck": 0, "glasses": 6, "playback": 1}
    if stem in displays:
        native = ".native." in module.name
        read = stem == "flightdeck"
        bindings = {int(slot): id_ for id_, slot in
                    re.findall(r"OpDecorate (%\d+) Binding (\d+)", text)}
        image = bindings[displays[stem]]
        definitions = dict(re.findall(r"(%\d+) = (Op\w+ [^\n]+)", text))
        var = definitions[image].split()
        ptr = definitions[var[1]].split()
        typ = definitions[ptr[2]].split()
        check(var[0] == "OpVariable" and ptr[:2] == ["OpTypePointer", "UniformConstant"]
              and typ[0] == "OpTypeImage" and typ[2] == "2D" and typ[6] == "2"
              and typ[7] == ("Unknown" if native else "Rgba8"), f"unexpected output type {typ}")
        check((f"OpDecorate {image} NonReadable" in text) == (not read), "wrong read access")
        for op, needed in [("Write", native), ("Read", native and read)]:
            cap = f"OpCapability StorageImage{op}WithoutFormat"
            check((cap in text) == needed, f"unexpected capability state for {cap}")
        return scene, 1
    return scene, 0


if __name__ == "__main__":
    layouts = {}
    for line in output(sys.argv[1], "--layout").splitlines():
        struct, member, offset = line.split()
        layouts.setdefault(struct, {})[member] = offset
    modules = [Path(arg) for arg in sys.argv[2:]]
    results = [verify(module, layouts) for module in modules]
    blocks = sum(block for block, _ in results)
    variants = sum(display for _, display in results)
    if not blocks or variants != 10:
        raise SystemExit("Expected camera blocks and all ten display variants")
    print(f"{len(modules)} modules valid, {blocks} scene layouts match C++, "
          f"{variants} display variants match format and access")
