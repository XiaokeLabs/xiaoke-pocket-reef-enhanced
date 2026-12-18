"""Build host replay and bind native frames to the local ESP32 application package."""
import argparse, hashlib, json, re, shutil, subprocess, tempfile, wave
from pathlib import Path
from PIL import Image
from app_contract import check_image_digest, check_image_identity, load_base_profile
from artifact_contract import validate_image
ROOT=Path(__file__).resolve().parents[1]
def sha(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()
def image_layout(image):
    flags = set(re.findall(rb'REEF_LAYOUT_V1\x00(.)', image, flags=re.DOTALL))
    if len(flags) != 1:
        raise ValueError('Missing or conflicting compiled display/input profile')
    value = flags.pop()[0]
    if value > 63 or (value & 32 and not value & 8):
        raise ValueError('Invalid compiled display/input profile')
    return value

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--forecast',type=Path)
    parser.add_argument('--build-dir', type=Path, help='Build directory used by scripts/build_board.py')
    parser.add_argument('--package-dir', type=Path, help='Directory containing the installation package and manifest')
    boards = sorted(path.parent.name for path in (ROOT/'main/boards').glob('*/board.json'))
    parser.add_argument('--board', choices=boards, required=len(boards) != 1,
                        default=boards[0] if len(boards) == 1 else None)
    args=parser.parse_args()
    board = args.board
    package=(args.package_dir or ROOT/'dist'/board).resolve()
    manifest=json.loads((package/'app.json').read_text())
    if manifest['supported_boards'] != [board]:
        raise ValueError(f'{package}: package board differs from the selected adapter')
    profile = load_base_profile(ROOT, board)
    data = (package/'xiaoke-reef-band.bin').read_bytes()
    if len(data) != manifest['size'] or hashlib.sha256(data).hexdigest() != manifest['sha256']:
        raise ValueError(f'{package}: package size or digest differs from the manifest')
    desc = manifest['install']['app']
    start, size = desc['source_offset'], desc['image_size']
    if start < 0 or size <= 0 or start + size != len(data):
        raise ValueError(f'{package}: application section size differs from the merged image')
    raw = data[start:start + size]
    if hashlib.sha256(raw).hexdigest() != desc['sha256']:
        raise ValueError(f'{package}: application digest differs from the manifest')
    version, _ = validate_image(raw, profile['target'], desc['partition_size'])
    check_image_digest(raw)
    layout = image_layout(raw)
    identity = check_image_identity(raw, profile, 'xiaoke-reef-band')
    if (manifest['build_identity'] != identity or manifest['id'] != identity['app']
            or manifest['target'] != identity['target'] or manifest['version'] != version):
        raise ValueError(f'{package}: manifest differs from the compiled firmware identity')
    build = args.build_dir or ROOT/'build/idf-6.1'/board
    if args.build_dir is None and not build.exists():
        print('Package verified. Build this checkout to generate previews for the matching firmware.')
        return
    project = json.loads((build/'project_description.json').read_text())
    if (Path(project['project_path']).resolve() != ROOT.resolve()
            or (build/project['app_bin']).read_bytes() != raw):
        raise ValueError('The package does not match the firmware built from this checkout')
    song=ROOT/'main/tide_song.pcm'
    assert song.read_bytes() not in data
    assert len(song.read_bytes())==32*3840*2
    out=package/'preview';out.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        stage=Path(d)
        subprocess.run(['cc','-c','components/cjson/cJSON.c','-o',stage/'json.o'],cwd=ROOT,check=True)
        subprocess.run(['cc','-c','main/qrcodegen.c','-o',stage/'qr.o'],cwd=ROOT,check=True)
        subprocess.run(['c++','-std=c++17','-O2','-Wall','-Wextra','-Werror','-Imain','-Icomponents/cjson',
                        'tests/acceptance.cpp',stage/'json.o',stage/'qr.o','-o',stage/'replay'],cwd=ROOT,check=True)
        subprocess.run([stage/'replay',stage,str(layout),*([args.forecast.resolve()] if args.forecast else [])],cwd=ROOT,check=True)
        assert data.count((stage/'atlas.bin').read_bytes())==1
        # The former fixed-score preview is obsolete for this firmware version.
        (out/'band-03.png').unlink(missing_ok=True)
        for p in sorted(stage.glob('*.ppm')):
            if p.name.startswith(('swim-','wind-','maintenance-')):continue
            if p.name.startswith('band-') and p.stem!='band-096':continue
            with Image.open(p) as im:
                assert im.size==(240,240)
                im.save(out/('dance.png' if p.stem=='band-096' else p.stem+'.png'))
        for prefix, keyframe, video in [('band','band-096','concert'),('swim','swim-00','aquarium'),('wind','wind-40','weather'),
                                        ('maintenance','maintenance-000','cleaning')]:
            with Image.open(stage/(keyframe+'.ppm')) as key:
                palette=key.quantize(colors=255)
            frames=[]
            for p in sorted(stage.glob(prefix+'-*.ppm')):
                with Image.open(p) as f: frames.append(f.quantize(palette=palette,dither=Image.Dither.NONE))
            frames[0].save(out/(video+'.gif'),save_all=True,append_images=frames[1:],duration={'band':40,'maintenance':125}.get(prefix,120),
                           loop=0,optimize=False)
        with wave.open(str(out/'flow.wav'),'wb') as wav:
            wav.setparams((1,2,16000,0,'NONE',''));wav.writeframes((stage/'flow.pcm').read_bytes())
        with wave.open(str(out/'care.wav'),'wb') as wav:
            wav.setparams((1,2,16000,0,'NONE',''));wav.writeframes((stage/'care.pcm').read_bytes())
        with wave.open(str(out/'tide-duet.wav'),'wb') as wav:
            wav.setparams((1,2,16000,0,'NONE',''));wav.writeframes(song.read_bytes())
        if shutil.which('ffmpeg'):
            subprocess.run(['ffmpeg','-v','error','-y','-framerate','25/3','-i',str(stage/'wind-%02d.ppm'),
                            '-f','s16le','-ar','16000','-ac','1','-i',str(stage/'weather.pcm'),
                            '-c:v','libx264','-crf','15','-pix_fmt','yuv420p','-c:a','aac','-b:a','80k',
                            '-movflags','+faststart',str(out/'weather.mp4')],check=True)
            subprocess.run(['ffmpeg','-v','error','-y','-framerate','25','-i',str(stage/'band-%03d.ppm'),
                            '-f','s16le','-ar','16000','-ac','1','-i',str(song),
                            '-af','apad','-shortest','-c:a','aac','-b:a','80k','-c:v','libx264','-crf','15','-pix_fmt','yuv420p',
                            '-movflags','+faststart',str(out/'concert.mp4')],check=True)
    sources=sorted([*ROOT.glob('main/*.inc'),*ROOT.glob('main/*.cpp'),*ROOT.glob('main/*.hpp'),*ROOT.glob('main/*.html'),
                    *ROOT.glob('main/*.c'),*ROOT.glob('main/*.h'),*ROOT.glob('main/boards/**/*.cpp'),
                    *ROOT.glob('main/boards/**/*.hpp'),song])
    import gzip
    embedded=(build/'esp-idf/main/play.html.gz').read_bytes()
    assert gzip.decompress(embedded)==(ROOT/'main/play.html').read_bytes() and raw.count(embedded)==1
    evidence={'cleaning':'contact-only glass, suction and leaf pickups, falling waste, partial saves, empty targets and new debris',
              'care':'24 hours each in cold and hot environments, 72 hours continuous, flora, filter, archive restore',
              'web':'on-device page verified in image, LAN commands, localized wipe, family, refuge, drag and theme replays on host',
              'wind_audio_replay':'simulated wind, rain, speaker echo mask, camera light direction and knock response',
              'music_input':'local 16 kHz mono PCM; music fixture, changing melody, silence, restart and speaker echo',
              'concert_audio':'external music suppresses speaker output at all six volume settings',
              'tank_audio':'0..5; default 2; previous level resumes on exit',
              'app':manifest['id'],'board':board,'version':manifest['version'],'sha256':manifest['sha256'],
              'layout_flags':layout,'native_dimensions':[240,240],'language':'zh-CN','theme':'dark','physical_board_tested':False,
              'direct_forecast_parsed':bool(args.forecast),'render_and_runtime_sources':{str(p.relative_to(ROOT)):sha(p) for p in sources},
              'previews':{p.name:sha(p) for p in sorted(out.glob('*')) if p.suffix in ('.gif','.wav','.png','.mp4')}}
    (out/'verification.json').write_text(json.dumps(evidence,indent=2)+'\n')
if __name__=='__main__':main()
