#!/usr/bin/env python3
"""Measure a private copy of the active renderer, toggling the entire settlement pass."""
from pathlib import Path
import re

src = Path('engine/renderer.cpp').read_text()
declarations = '''#include "frames.hpp"
#include "villages.hpp"
namespace fly {
extern Villages *candidate;
void createVillageLab(const Gpu&,const Terrain&,Binding,const Image&,const Image&,const Image&,const Image&,const Image&,const Image&,const Image&);
void drawVillageLab(VkCommandBuffer,uint32_t,const Camera&,Image&,Image&,Frame*,float,float);
}
'''
src, start = re.subn(r'villages\.create\([^;]+\);',
                     'createVillageLab(gpu,field,scene,shadow.field,clouds.shade,scatter,through,clouds.view,forest.grove.view?forest.grove:shadow.field,aircraft.map);',
                     src)
src, stop = re.subn(r'if \(!state\.surfaceMask &&\s*villages\.draw\([^;]+\)\) \{\s*measure\(timer, "villages"\);\s*\}',
                    'if (!state.surfaceMask) drawVillageLab(cmd,frame,camera,hdr,depth,timer,mesh.density,mesh.clearanceSquared);', src)
src = src.replace('villages.cover', 'candidate->cover').replace('villages.settle', 'candidate->settle')
if start != 1 or stop != 1:
    raise ValueError('Renderer has changed since the profiler was written. Review the call sites.')
Path('.cache/villages').mkdir(exist_ok=True, parents=True)
Path('.cache/villages/renderer.cpp').write_text(declarations + src)
