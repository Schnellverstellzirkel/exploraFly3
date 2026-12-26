#!/usr/bin/env python3
"""Add the prototype to a private renderer translation unit."""
from pathlib import Path
import sys

source = Path("engine/renderer.cpp").read_text()
if 'farms.draw(' in source:
    raise SystemExit("Use the integrated farm hook instead of the prototype")
before = '    if (!state.surfaceMask && state.aircraft.visible) {'
if source.count(before) != 1:
    raise SystemExit("Identify the aircraft pass insertion point")
print('#include "renderer.hpp"')
print('namespace plots_test {void draw(fly::Renderer &,VkCommandBuffer,uint32_t,const fly::Camera &,fly::Frame *);}')
print(source.replace(before, '    if (!state.surfaceMask) plots_test::draw(*this,cmd,frame,camera,timer);\n'+before))
