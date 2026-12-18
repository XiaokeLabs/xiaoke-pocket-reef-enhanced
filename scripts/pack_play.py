"""Produce a deterministic gzip stream for the embedded LAN page."""
from pathlib import Path
import gzip
import sys

content = Path(sys.argv[1]).read_bytes()
image = gzip.compress(content, compresslevel=9, mtime=0)
output = Path(sys.argv[2])
if not output.is_file() or output.read_bytes() != image:
    output.write_bytes(image)
