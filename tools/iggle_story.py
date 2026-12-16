"""Add a touch-only subscription to the translated Story Screen state."""
from inputs_iggle import WORK

def story_shard(work):
    source=(WORK/"src/game_0047.c").read_text(encoding="utf8")
    # State 2 starts after the original story player's action. Natural end
    # and the title's Escape callback both leave it using the original code.
    # Observe these transitions; never set the guest state or bypass a scene.
    for anchor,state in [
        ("L_00475928: /* mov dword ptr [esi + 0x220], 2 */ ;",1),
        ("L_00475698: /* mov dword ptr [esi + 0x220], 0 */ ;",0),
        ("L_00475adb: /* mov dword ptr [esi + 0x220], ebx */ ;",0),
        ("L_0047501c: /* mov dword ptr [esi + 0x220], ebx */ ;",0),
        ("L_00473e29: /* mov dword ptr [esi + 0x220], 1 */ ;",0),
    ]:
        if source.count(anchor)!=1: raise ValueError("Unexpected Iggle story lift: "+anchor)
        source=source.replace(anchor,anchor+f"\n  iggle_story_prompt(cpu->esi,{state}u);")
    out=work/"game_0047.c"
    prefix="#include <stdint.h>\nextern void iggle_story_prompt(uint32_t,uint32_t);\n"
    out.write_text(prefix+source,encoding="utf8")
    return out
