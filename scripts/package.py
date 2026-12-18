"""Package only the native board image, its source partition table and bootloader."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from app_contract import export_launcher_audit_contract, check_config, check_image_digest, check_image_identity, check_image_revision, load_base_profile
from artifact_contract import validate_image, validate_partition_table

ROOT = Path(__file__).resolve().parents[1]
APP = 'xiaoke-reef-band'
EDITION = 'community'

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    parser.add_argument('--board', required=True)
    args = parser.parse_args()
    profile = load_base_profile(ROOT, args.board)
    check_config(args.build/'sdkconfig', profile)
    binary = args.build/'xiaoke_reef_band_app.bin'
    raw = binary.read_bytes()
    performers = hashlib.sha256((ROOT/'main/performers.hpp').read_bytes()).hexdigest()
    marker = f'XIAOKE_REEF_ART_V1:{EDITION}:{performers}'.encode() + b'\0'
    if raw.count(marker) != 1:
        raise ValueError(f'The compiled image does not match the {EDITION} edition artwork')
    version, _ = validate_image(raw, profile['target'], 0x200000)
    check_image_digest(raw)
    check_image_revision(raw, profile)
    identity = check_image_identity(raw, profile, APP)
    table = args.build/'partition_table/partition-table.bin'
    csv = (ROOT/'partitions.csv').read_bytes()
    validate_partition_table(table.read_bytes(),csv.decode())
    args.out.mkdir(parents=True,exist_ok=True)
    merged = args.out/(APP+'.bin')
    flash_files = json.loads((args.build/'flasher_args.json').read_text())['flash_files']
    segments = []
    for offset, name in sorted(flash_files.items(), key=lambda entry: int(entry[0], 0)):
        segments.extend([offset, str(args.build/name)])
    subprocess.run(['esptool', '--chip', profile['target'], 'merge-bin', '-o', str(merged),
                    '--flash-size', f"{profile['flash_mb']}MB", *segments], check=True)
    data = merged.read_bytes()
    assert data[0x10000:] == raw and data[0x8000:0x8000+len(table.read_bytes())] == table.read_bytes()
    sha = lambda value: hashlib.sha256(value).hexdigest()
    install = {'app':{'label':'reefband','source_offset':0x10000,'image_size':len(raw),'partition_size':0x200000,'sha256':sha(raw)},
               'partitions':[{'type':'data','subtype':'nvs','label':'nvs','source_offset':0x9000,'copy_size':0,
                              'size':0x6000,'sha256':sha(b'')}],
               'nvs':{'partition':'nvs','namespace':'network','keys':{'wifi_ssid':'ssid','wifi_password':'pass'}}}
    manifest = {'schema_version':2,'id':APP,'name':'赛博养鱼改进版 · Pocket Reef Enhanced','version':version,
                'edition':EDITION,'performers_sha256':performers,
                'card_icon':(ROOT/'xiaoke/card-icon-48.b64').read_text(encoding='ascii').strip(),
                'supported_boards':[args.board],'target':profile['target'],
                'min_flash_size':profile['flash_mb']*0x100000,'build_identity':identity,
                'languages':['zh-CN'],'themes':['dark'],'layout_id':sha(csv),'category':'games','subcategory':'arcade',
                'size':len(data),'sha256':sha(data),'hardware_verified':False,'install':install}
    export_launcher_audit_contract(ROOT)
    (args.out/'app.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n')
    (args.out/'partitions.csv').write_bytes(csv)

if __name__ == '__main__':
    main()
