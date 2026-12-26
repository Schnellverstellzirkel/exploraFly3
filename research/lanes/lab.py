#!/usr/bin/env python3
"""Generate a private renderer with adjacent lane-enabled and baseline passes."""
from pathlib import Path
import re
import shutil


cache = Path('.cache/lanes/merged')
for part in ['engine', 'shaders']:
    (cache / part).mkdir(parents=True, exist_ok=True)


def replace(body, a, b):
    if body.count(a) != 1:
        raise ValueError(f'Update reference renderer recipe for {a}')
    return body.replace(a,b)


h = Path('engine/renderer.hpp').read_text()
h = replace(h, '    Buffer laneTable;', '''    Buffer laneTable;
    Pass laneBaseline, mirrorBaseline;
    bool noLanes{};''')
(cache/'engine/renderer.hpp').write_text(h)
shutil.copy2('engine/views.hpp', cache/'engine/views.hpp')

c = '#include <cstdlib>\n'+Path('engine/renderer.cpp').read_text()
c = replace(c, '    loadLanes(gpu, laneTable, field);', '''    const char* file=std::getenv("LANES_ASSET");
    loadLanes(gpu,laneTable,field,file?file:"assets/lanes.efl");
    noLanes=std::getenv("NO_LANES")!=nullptr;''')
for name,variant in [('pass','mirrorBaseline'),('shade','laneBaseline')]:
    start = c.index(name+'.compute(')
    block = c[start:c.index(');',start)+2]
    base = replace(block,name+'.compute(',variant+'.compute(')
    if name == 'pass':
        base = 'if(planar) '+replace(base,'gpu, shader,','gpu, "mirror-base.comp",')
        # Reuse the production mip views and keep exactly one owner.
        for i in range(4):
            base = replace(base, f'levels[{i}].target(target, {i})',
                f'Binding{{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,{{VK_NULL_HANDLE,levels[{i}].view,storeOnly.layout}}}}')
        name = 'reflection'
    else:
        base = replace(base,'"land.comp"', '"land-base.comp"')
    c = replace(c,block,block+'\n        '+base)
    c = replace(c,name+'.bind(cmd, frame',f'(noLanes?{variant}:{name}).bind(cmd, frame')
c = replace(c,'lanes::structures(field)' if 'lanes::structures(field)' in c else 'lanes::bridges(field)', '(std::getenv("LANES_GUARDS")?lanes::structures(field):lanes::bridges(field))')
(cache/'engine/renderer.cpp').write_text(c)

l = Path('shaders/landscape.glsl').read_text()
l, changed = re.subn(r'float route\s*=\s*laneSurface\([^;]+;', 'float route=0.;',l)
if changed != 1:
    raise ValueError('Update landscape call for current shader')
(cache/'shaders/landscape.glsl').write_text(l)
for name in ['land','mirror']:
    shutil.copy2(f'shaders/{name}.comp', cache/f'shaders/{name}.comp')
