"""Rebuild two prior binary prefix scans around the current shader's I/O."""
from pathlib import Path
import sys


source = Path(sys.argv[1]).read_text()
output = Path(sys.argv[2])
if output.name not in ("scanBinary.comp", "scanHint.comp"):
    raise ValueError(f"Unknown control shader {output}")

extension = "#extension GL_EXT_control_flow_attributes : require\n"
hint = output.name == "scanHint.comp"
source = source.replace(extension, "")
if hint:
    source = source.replace("#version 460\n", "#version 460\n" + extension)

after_seed = "        prefix[0][lane]=best;\n        barrier();\n"
start = source.index(after_seed) + len(after_seed)
end = source.index("        if(valid){", start)
control = """        int bank=0;
        for(int s=1;s<128;s*=2){
            if(lane>=s)best=max(best,prefix[bank][lane-s]);
            bank^=1;
            prefix[bank][lane]=best;
            barrier();
        }
        vec2 prev=carry;
        if(lane>0)prev=max(prev,prefix[1][lane-1]);
        carry=max(carry,prefix[1][127])-128.*slopes.xy;
"""
if hint:
    control = control.replace("for(int s=1;", "[[unroll]] for(int s=1;")
output.write_text(source[:start] + control + source[end:])
