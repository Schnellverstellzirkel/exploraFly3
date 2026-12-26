"""Generate a private two-map variant of the current aircraft renderer."""
from pathlib import Path
import re
import sys

source = Path("engine/aircraft.cpp").read_text()
source = source.replace("namespace fly {", "namespace fly {\nAircraft *alternateAircraft=nullptr;", 1)
focus = "--focus" in sys.argv
if focus:
    source, count = re.subn(
        r"cockpitMap\.create\(gpu,\s*(\{\d+,\s*\d+\}),",
        r"cockpitMap.create(gpu,this==alternateAircraft?VkExtent2D\1:VkExtent2D{1,1},",
        source,
    )
    assert count == 1
    pattern = "castMap(cockpitMap, 3.f);"
    assert source.count(pattern) == 1
    source = source.replace(pattern, "if(this==alternateAircraft)" + pattern)
else:
    source, count = re.subn(
        r"map\.create\(gpu,\s*\{\d+,\s*\d+\},\s*VK_FORMAT_D(?:16_UNORM|32_SFLOAT),",
        """bool alternate=this==alternateAircraft;
        uint32_t size=alternate?1536:1024;
        map.create(gpu,{size,size},alternate?VK_FORMAT_D16_UNORM:VK_FORMAT_D32_SFLOAT,""",
        source,
    )
    assert count == 1
for action, extra in (("cast", ""), ("draw", ",hdr,depth")):
    brace = source.index("{", source.index(f"void Aircraft::{action}(")) + 1
    route = (
        "\n    if(frame==1 && this!=alternateAircraft)"
        f"return alternateAircraft->{action}(cmd,frame,eye,craft{extra});"
    )
    source = source[:brace] + route + source[brace:]
target = Path(".cache/aircraftlight") / ("aircraft-cabin.cpp" if focus else "aircraft-ab.cpp")
target.parent.mkdir(parents=True, exist_ok=True)
target.write_text(source)
