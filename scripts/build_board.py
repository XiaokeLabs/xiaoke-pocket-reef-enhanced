#!/usr/bin/env python3
"""Build and identify an application BIN for one exact XiaoKe board."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys

from app_contract import check_config, check_port, load_base_profile
from sdk import verify_sdk

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board")
    parser.add_argument("--build-dir", type=Path)
    parser.add_argument("--out", type=Path, help="Directory for the board's installation package")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-z0-9][a-z0-9._-]{0,63}", args.board):
        parser.error("Invalid board code")
    try:
        port = json.loads((ROOT / "main/boards" / args.board / "board.json").read_text())
        profile = load_base_profile(ROOT, args.board)
        check_port(port, profile)
    except (OSError, KeyError, ValueError) as error:
        parser.error(str(error))
    sdk = os.environ.get("IDF_PATH")
    if not sdk:
        parser.error("Activate the pinned ESP-IDF SDK first")
    verify_sdk(Path(sdk))
    output = args.build_dir.resolve() if args.build_dir else ROOT / "build/idf-6.1" / args.board
    cache = output / "CMakeCache.txt"
    if cache.is_file():
        definitions = cache.read_text()
        existing = re.search(r"^XIAOKE_BOARD:STRING=(.+)$", definitions, re.MULTILINE)
        if existing and existing[1] != args.board:
            home = f"CMAKE_HOME_DIRECTORY:INTERNAL={ROOT}\n"
            if home not in definitions:
                parser.error("Build directory belongs to another source tree")
            (output / "sdkconfig").unlink(missing_ok=True)
    command = [
        sys.executable, str(Path(sdk) / "tools/idf.py"), "-B", str(output),
        "-DIDF_TARGET=" + port["target"], "-DXIAOKE_BOARD=" + args.board,
        "-DXIAOKE_FLASH_MB=" + str(port["flash_mb"]),
    ]
    build_environment = {**os.environ, "IDF_COMPONENT_MANAGER": "0"}
    subprocess.run([*command, "reconfigure"], cwd=ROOT, env=build_environment, check=True)
    check_config(output / "sdkconfig", profile)
    subprocess.run([*command, "build"], cwd=ROOT, env=build_environment, check=True)
    package = args.out.resolve() if args.out else ROOT / "dist" / args.board
    subprocess.run([sys.executable, str(ROOT / "scripts/package.py"), "--build", str(output),
                    "--out", str(package), "--board", args.board], check=True)


if __name__ == "__main__":
    main()
