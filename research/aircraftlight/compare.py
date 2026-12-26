"""Generate a private two-map variant of the current aircraft renderer."""
from pathlib import Path
import re

source = Path("engine/aircraft.cpp").read_text()
source = source.replace("namespace fly {", "namespace fly {\nAircraft *alternateAircraft=nullptr;", 1)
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
target = Path(".cache/aircraftlight/aircraft-ab.cpp")
target.parent.mkdir(parents=True, exist_ok=True)
target.write_text(source)
