# SPDX-License-Identifier: MIT
"""Verify every declared adapter, with native frames shared only by identical layouts.

Run tests/business_host.sh build/eco-qa/host first. Use --build with the project's
activated SDK or point --root at saved, per-adapter packages and their sdkconfig.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import argparse
import json
import shutil
import subprocess
import sys
import hashlib
import os
import re
import zlib

repo = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(repo / 'scripts'))
from app_contract import check_config, check_image_digest, check_image_identity, check_image_revision, load_base_profile
from artifact_contract import validate_image
from verify import image_layout
from pack_places import pack


def digest(data):
    return hashlib.sha256(data).hexdigest()


def build(root, name, target):
    dest = root / 'boards' / name
    dest.mkdir(parents=True, exist_ok=True)
    work = root / ('matrix-' + target)
    with (dest / 'build.log').open('w') as log:
        subprocess.run([sys.executable, 'scripts/build_board.py', name,
                        '--build-dir', work, '--out', dest], cwd=repo, stdout=log,
                       stderr=subprocess.STDOUT, check=True)
    shutil.copyfile(work / 'sdkconfig', dest / 'sdkconfig')


def render(root, flags):
    # Do not save a separate copy of all animation frames for every board.
    dest = root / 'layouts' / str(flags)
    dest.mkdir(parents=True, exist_ok=True)
    binary = root / 'host' / 'acceptance'
    assert binary.stat().st_mtime_ns >= (repo / 'tests/acceptance.cpp').stat().st_mtime_ns
    key = digest(binary.read_bytes())
    required = {'ecology.ppm', 'natural-confirm.ppm', 'habitat-0.ppm', 'lan-invite.ppm'}
    required.update(f'confirm-swap-{row}.ppm' for row in (28, 30, 32, 33))
    cache = dest / 'screens.json'
    if cache.is_file():
        info = json.loads(cache.read_text())
        if (info['binary'] == key and required <= info['frames'].keys() and (dest / 'atlas.bin').is_file()
            and info['atlas'] == digest((dest / 'atlas.bin').read_bytes())
            and all((dest / n).is_file() and digest((dest / n).read_bytes()) == v for n, v in info['frames'].items())):
            return (dest / 'atlas.bin').read_bytes(), info['frames']
    with TemporaryDirectory(dir=root) as tmp:
        with (dest / 'test.log').open('w') as log:
            subprocess.run([binary, tmp, str(flags)], cwd=repo, stdout=log, check=True)
        stage = Path(tmp)
        assert 'Passed 2x24h stress' in (dest / 'test.log').read_text()
        screens = {}
        for p in stage.glob('*.ppm'):
            raw = p.read_bytes()
            assert raw.startswith(b'P6\n240 240\n255\n') and len(raw) == 172815
            if not p.stem.startswith(('wind-', 'band-', 'swim-', 'maintenance-')):
                (dest / p.name).write_bytes(raw)
                screens[p.name] = digest(raw)
        assert required <= screens.keys()
        atlas = (stage / 'atlas.bin').read_bytes()
        (dest / 'atlas.bin').write_bytes(atlas)
        cache.write_text(json.dumps(dict(binary=key, frames=screens, atlas=digest(atlas))))
        return atlas, screens


def verify(root, name, profile, hashes, last, layouts, edition):
    folder = root / 'boards' / name
    manifest = json.loads((folder / 'app.json').read_text())
    package = folder / 'xiaoke-reef-band.bin'
    assert package.stat().st_mtime_ns >= last, (name, 'package predates source')
    data = package.read_bytes()
    assert manifest['target'] == profile['target'] and manifest['min_flash_size'] == profile['flash_mb'] * 1024**2
    assert manifest['supported_boards'] == [name] and manifest['size'] == len(data)
    assert manifest['sha256'] == digest(data)
    assert manifest.get('edition', 'community') == edition
    assert manifest['languages'] == ['zh-CN'] and manifest['themes'] == ['dark']
    app = manifest['install']['app']
    assert app['source_offset'] >= 0
    raw = data[app['source_offset']:]
    assert app['image_size'] == len(raw) <= app['partition_size']
    assert digest(raw) == app['sha256']
    check_config(folder / 'sdkconfig', profile)
    configured = dict(line.split('=', 1) for line in (folder / 'sdkconfig').read_text().splitlines()
                      if line.startswith('CONFIG_') and '=' in line)
    assert configured['CONFIG_COMPILER_OPTIMIZATION_SIZE'] == 'y'
    # Verify flash mode, RAM timing, console and boot requirements declared
    # by each adapter, including disabled settings which Kconfig can omit.
    defaults = repo / 'main/boards' / name / 'sdkconfig.defaults'
    for line in defaults.read_text().splitlines():
        if line.startswith('CONFIG_') and '=' in line:
            key, expected = line.split('=', 1)
            assert configured.get(key, 'n') == expected, (name, key, expected, configured.get(key))
    version, _ = validate_image(raw, profile['target'], app['partition_size'])
    check_image_digest(raw)
    check_image_revision(raw, profile)
    identity = check_image_identity(raw, profile, manifest['id'])
    assert manifest['build_identity'] == identity
    assert manifest['target'] == identity['target'] and manifest['version'] == version
    nvs = [p for p in manifest['install']['partitions'] if p['subtype'] == 'nvs']
    assert len(nvs) == 1 and nvs[0]['copy_size'] == 0 and nvs[0]['size'] == 24576
    # Compare the actual embedded compressed stream, including its CRC.
    html = (repo / 'main/play.html').read_bytes()
    found = 0
    at = raw.find(b'\x1f\x8b\x08')
    while at >= 0:
        try:
            if zlib.decompress(raw[at:], wbits=31) == html:
                found += 1
        except zlib.error:
            pass
        at = raw.find(b'\x1f\x8b\x08', at + 1)
    assert found == 1
    layout = image_layout(raw)
    if layout not in layouts:
        layouts[layout] = render(root, layout)
    atlas, screens = layouts[layout]
    assert raw.count(atlas) == 1
    assert raw.count(pack((repo / 'main/weather_places.tsv').read_bytes())) == 1
    meta = json.loads((repo / 'main/boards' / name / 'board.json').read_text())
    assert meta['logical_canvas'] == [240, 240]
    info = dict(board=name, target=profile['target'], input=meta['input'], psram=meta['psram'],
                layout=layout, msize=len(raw), free=app['partition_size'] - len(raw),
                edition=edition, version=version, sha256=manifest['sha256'], language='zh-CN',
                theme='dark', physical_board_tested=False, native_dimensions=[240, 240],
                atlas_sha256=digest(atlas), html_sha256=digest(html))
    (folder / 'native.json').write_text(json.dumps(dict(info, screens=screens, sources=hashes), indent=2))
    return info


def power_outputs(source, launcher):
    """Read only ordered, constant power outputs. Never infer levels from pin numbers."""
    code = re.sub(r'/\*.*?\*/|//[^\n]*', '', source, flags=re.S)
    if launcher:
        blocks = re.findall(r'\bInitializePower\s*\(\s*\)[^{;]*\{(.*?)\}', code, re.S)
        if not blocks:
            return []
        code = '\n'.join(blocks)
        pattern = r'\bSetOutput\s*\(\s*(\d+)\s*,\s*(true|false)\s*\)'
        expected = len(re.findall(r'\bSetOutput\s*\(', code))
    else:
        blocks = re.findall(r'\.power\s*=\s*\{((?:[^{}]|\{[^{}]*\})*)\}', code)
        if len(blocks) != len(re.findall(r'\.power\s*=', code)):
            raise ValueError('Unsupported board power declaration')
        code = '\n'.join(blocks)
        pattern = r'\.pin\s*=\s*(\d+)\s*,\s*\.high\s*=\s*(true|false)'
        expected = code.count('{')
    pins = re.findall(pattern, code)
    if len(pins) != expected:
        raise ValueError('Power output needs a matching adapter test')
    return pins


def verify_power(names):
    core = Path(os.environ.get('XIAOKE_CORE_ROOT', repo.parent / 'xiaoke-esp32-launcher'))
    if not core.is_dir():
        if 'XIAOKE_CORE_ROOT' in os.environ:
            raise ValueError('Missing configured launcher checkout')
        print('SKIP GPIO comparison (set XIAOKE_CORE_ROOT to the launcher checkout)')
        return
    catalog = json.loads((core / 'catalog/base-boards.json').read_text())
    ports = {v['name']: v['base_adapter'] for v in catalog['variants'] if v.get('sdk_compatible')}
    outputs = 0
    for name in names:
        board = repo / 'main/boards' / name / 'board.cpp'
        reference = core / 'main/boards' / ports[name] / 'base_board.cc'
        expected = power_outputs(reference.read_text(), True)
        actual = power_outputs(board.read_text(), False)
        if actual != expected:
            raise ValueError(f'{name} startup GPIO levels/order {actual} differ from launcher {expected}')
        outputs += len(actual)
    print(f'PASS startup GPIO levels and order across {len(names)} adapters, {outputs} outputs')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--root', type=Path, default=Path('build/eco-qa'))
    parser.add_argument('--build', action='store_true')
    parser.add_argument('--edition', required=True)
    args = parser.parse_args()
    root = args.root.resolve()
    inputs = [p for p in (repo / 'main').rglob('*') if p.is_file() and not p.name.startswith('.')]
    inputs += [repo / name for name in ('sdkconfig.defaults', 'scripts/pack_play.py', 'scripts/pack_places.py', 'CMakeLists.txt')]
    hashes = {str(p.relative_to(repo)): digest(p.read_bytes()) for p in sorted(inputs)}
    last = max(p.stat().st_mtime_ns for p in inputs)
    names = sorted(p.parent.name for p in (repo / 'main/boards').glob('*/board.json'))
    assert names and len(set(names)) == len(names)
    verify_power(names)
    layouts, reports = {}, []
    for name in names:
        profile = load_base_profile(repo, name)
        if args.build:
            build(root, name, profile['target'])
        report = verify(root, name, profile, hashes, last, layouts, args.edition)
        print("PASS", name, report['msize'], report['free'], report['layout'], flush=True)
        reports.append(report)
    assert all(digest((repo / path).read_bytes()) == sha for path, sha in hashes.items())
    (root / 'verified-boards.json').write_text(json.dumps(reports, indent=2))
    print(f"PASS {len(reports)} packages, {len(layouts)} compiled layouts")


if __name__ == '__main__':
    main()
