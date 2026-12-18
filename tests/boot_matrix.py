# SPDX-License-Identifier: MIT
"""Replay the actual GPIO reader and BOOT dispatch for each adapter, including alternate PCBs."""
from pathlib import Path
import sys

sys.path.insert(0, "scripts")
from app_contract import load_base_profile
from board_inputs import pin_sets


def extract(path, start, end):
    source = Path(path).read_text()
    left = source.index(start)
    return source[left:source.index(end, left)]


rows = []
boards = sorted(Path("main/boards").glob("*/board.json"))
assert boards
for meta in boards:
    name = meta.parent.name
    profile = load_base_profile(Path.cwd(), name)
    source = meta.with_name("board.cpp").read_text()
    for pins in pin_sets(source, profile):
        rows.append('    {"%s",{%s}},' % (name, ','.join(map(str, pins))))

reader = "main/boards/common/game_board.cpp"
content = [
    extract(reader, "GameKeys GameBoard::keys()", "GameTouch GameBoard::touch()"),
    extract(reader, "band::ControlMode GameBoard::controls()", "\n}") + "\n}",
    "void dispatch(ControlEvent key) {",
    extract("main/main.cpp", "        if(key.action==Control::Restart)", "        if(displayFailures) key="),
    "}",
    "const Adapter adapters[]={", *rows, "};",
    f"constexpr unsigned boardCount={len(boards)};",
]
Path(sys.argv[1]).write_text("\n".join(content) + "\n")
