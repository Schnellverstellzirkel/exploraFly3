"""Emit an instrumented lab copy of the renderer test, or its prior material.

The generated source lives only in BUILD. Everything except the aircraft
fragment program is shared by the two draws, including the descriptor sets.
"""

from pathlib import Path
import re
import sys


def once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"Update the lab for the new renderer. Missing unique {old!r}")
    return source.replace(old, new)


def baseline():
    skin = Path("shaders/skin.glsl").read_text()
    skin = once(skin, '#include "grime.glsl"', "")
    calls = re.findall(r"airWear\s*\([^;]+\);", skin)
    if len(calls) != 1:
        raise ValueError("This benchmark requires the integrated airWear call")
    skin = once(skin, calls[0], "float channel=band(d,j.width+.026,wd);")
    skin = once(skin, "base*=1.-.69*gap;", "base*=1.-.69*gap-.085*channel;")
    skin = once(skin, "rough+.16*gap+", "rough+.16*gap+.082*channel+")
    end = "rough=mix(rough,.17,paintEdge(r-.129,w));"
    skin = once(skin, end, end + """
        float aft=max(0.,-y-1.1);
        float z=p.z+.14-.043*aft;
        float smoke=exp2(-z*z/(.021+.025*aft)-.89*aft)*smoothstep(0.,.48,aft);
        base*=1.-vec3(.55,.59,.63)*smoke;
        rough+=.15*smoke;""")
    return once(Path("shaders/wyvern.frag").read_text(), '#include "skin.glsl"', skin)


def probe():
    pipeline = Path("engine/pass.cpp").read_text()
    call = "VK_TRY(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pc, nullptr, &pipeline));"
    pipeline = once(pipeline, call, call + """
    if (frag && !std::strcmp(frag, "wyvern.frag")) {
        Module old(device, "grimeBefore.frag");
        shaders[1].module = old.handle;
        VK_TRY(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pc, nullptr, &prior));
    }""")
    shots = Path("tests/wyvern-shot.cpp").read_text()
    shots = once(shots, "int warm = 40;", """int warm = 48;
    static_assert(framesInFlight == 2);
    if (!prior || frames % 4) throw std::runtime_error("Need four-frame batches");""")
    shots = once(shots, "scene.time = i / 240.;", "scene.time = (i / 2) / 240.;")
    record = "renderer.record(cmd, slot.index, field, scene, &slot);"
    swap = "if (i % 4 == 0 || i % 4 == 3) std::swap(prior, renderer.aircraft.hull.pipeline);"
    shots = once(shots, record, "\n        ".join([swap, record, swap]))
    shots = once(shots, 'report("draw", colour);', """std::vector<double> before, after, delta;
    if (colour.size() != size_t(frames)) throw std::runtime_error("Missing aircraft timestamps");
    for (int i = 0; i < frames; i += 2) {
        double a = colour[i], b = colour[i + 1];
        if (i % 4 == 2) std::swap(a, b);
        before.push_back(a);
        after.push_back(b);
        delta.push_back(b - a);
    }
    frames /= 2;
    report("before", before);
    report("after", after);
    report("paired delta", delta);""")
    finish = "} catch (const std::exception &e) {"
    shots = once(shots, finish, "    vkDestroyPipeline(gpu.device, prior, nullptr);\n" + finish)
    return '#include "pass.hpp"\nstatic VkPipeline prior{};\n' + pipeline + "\n" + shots


if __name__ == "__main__":
    print({"shader": baseline, "probe": probe}[sys.argv[1]]())
