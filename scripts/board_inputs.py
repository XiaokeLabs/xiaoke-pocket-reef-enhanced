# SPDX-License-Identifier: MIT
"""Read pin roles from the same board declarations used to build the image."""
import re


def pin_sets(source, profile):
    blocks = re.findall(r"\.keys\s*=\s*\{([^{}]*)\}", source)
    if not blocks or len(blocks) != len(re.findall(r"\.keys\s*=", source)):
        raise ValueError("Missing or unsupported key declaration")
    for block in blocks:
        fields = {}
        for field in block.split(","):
            if not field.strip():
                continue
            match = re.fullmatch(r"\s*\.(\w+)\s*=\s*(-?\d+)\s*", field)
            if not match:
                raise ValueError("Unsupported GPIO declaration: " + field)
            fields[match[1]] = int(match[2])
        pins = tuple(fields.get(key, -1) for key in ("primary", "up", "down", "back", "exit", "primary_alias"))
        if pins[4] < 0 or pins[4] != profile["exit_gpio"] or pins[4] not in pins[:4]:
            raise ValueError("Verify BOOT mapping for " + profile["name"])
        yield pins
