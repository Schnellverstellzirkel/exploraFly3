"""Instrument a private renderer for the paired pass measurements."""
from pathlib import Path
import sys

source = Path("engine/renderer.cpp").read_text()


def replace(marker, code):
    global source
    if source.count(marker) != 1:
        raise ValueError(f"ambiguous renderer stage {marker!r}")
    source = source.replace(marker, code)


replace('#include "renderer.hpp"', '''#include "renderer.hpp"
#include <chrono>
namespace fly {
extern bool labEnabled;
extern double labCPU;
}
''')
replace("    bool stones = ", """    auto started = std::chrono::steady_clock::now();
    bool stones = labEnabled && """)
ready = "shore.prepare(cmd, frame, field, relief.tiles, camera, size, state.density);"
replace(ready, ready+"""
    labCPU = std::chrono::duration<double,std::micro>(
        std::chrono::steady_clock::now() - started).count();""")
if "through, depth, laneTable);" in source:
    replace("through, depth, laneTable);","through, depth, laneTable, &forest.atlas, &plots);")
Path(sys.argv[1]).write_text(source)
