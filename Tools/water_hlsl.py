"""Load the HLSL embedded in OpenWater's Unreal material expressions."""
from pathlib import Path
import re
import textwrap

TOOLS = Path(__file__).resolve().parent
SHADERS = TOOLS.parent / "Plugins" / "OpenWater" / "Shaders"
INCLUDE = re.compile(r'(?m)^([ \t]*)#include "([a-zA-Z0-9_]+\.(?:hlsl|ush))"$')


def _expand(path):
    def embed(match):
        prefix, name = match.groups()
        folder = SHADERS if name.endswith(".ush") else TOOLS
        return textwrap.indent(_expand(folder / name).rstrip(), prefix)
    return INCLUDE.sub(embed, path.read_text(encoding="utf-8"))


def shader(name):
    return _expand(TOOLS / (name + ".hlsl"))
