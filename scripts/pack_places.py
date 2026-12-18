# SPDX-License-Identifier: MIT
"""Losslessly front-code the offline weather list. Keep the TSV as the source."""
from pathlib import Path
import os
import sys

DIGITS = b"0123456789.,-\t"


def pack(tsv):
    if not tsv.endswith(b"\n") or b"\0" in tsv or b"\r" in tsv:
        raise ValueError("Expected newline-terminated TSV")
    previous = b""
    output = bytearray()
    for index, row in enumerate(tsv[:-1].split(b"\n")):
        key, tail = row, b""
        if index:
            *fields, coords, code = row.split(b"\t")
            if len(fields) != 3:
                raise ValueError("Invalid location")
            key = b"\t".join(fields) + b"\t"
            tail = coords + b"\t" + code
        if not row or len(row) >= 128:
            raise ValueError("Location exceeds decoder buffer")
        shared = len(os.path.commonprefix((key, previous)))
        output.extend((shared, len(key) - shared, len(tail)))
        output.extend(key[shared:])
        for i in range(0, len(tail), 2):
            low = DIGITS.index(tail[i+1]) if i+1 < len(tail) else 0
            output.append(16 * DIGITS.index(tail[i]) + low)
        previous = key
    return bytes(output)


if __name__ == "__main__":
    Path(sys.argv[2]).write_bytes(pack(Path(sys.argv[1]).read_bytes()))
