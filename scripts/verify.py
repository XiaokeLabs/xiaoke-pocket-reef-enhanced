"""Build host replay and bind native frames to the local ESP32 application package."""
import argparse, hashlib, json, shutil, subprocess, tempfile, wave
from pathlib import Path
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
BOARD='bread-compact-wifi-s3cam-st7789-240x240-4key'
def sha(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()
def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--forecast',type=Path)
    args=parser.parse_args()
    package=ROOT/'dist'/BOARD
    manifest=json.loads((package/'app.json').read_text())
    binary=package/'xiaoke-reef-band.bin'
    assert sha(binary)==manifest['sha256']
    data=binary.read_bytes();desc=manifest['install']['app']
    assert hashlib.sha256(data[desc['source_offset']:]).hexdigest()==desc['sha256']
    song=ROOT/'main/tide_song.pcm'
    assert song.read_bytes() not in data
    assert len(song.read_bytes())==32*3840*2
    out=package/'preview';out.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        stage=Path(d)
        subprocess.run(['cc','-c','components/cjson/cJSON.c','-o',stage/'json.o'],cwd=ROOT,check=True)
        subprocess.run(['c++','-std=c++17','-O2','-Wall','-Wextra','-Werror','-Imain','-Icomponents/cjson',
                        'tests/acceptance.cpp',stage/'json.o','-o',stage/'replay'],cwd=ROOT,check=True)
        subprocess.run([stage/'replay',stage,*([args.forecast.resolve()] if args.forecast else [])],cwd=ROOT,check=True)
        assert data.count((stage/'atlas.bin').read_bytes())==1
        # The former fixed-score preview is obsolete for this firmware version.
        (out/'band-03.png').unlink(missing_ok=True)
        for p in sorted(stage.glob('*.ppm')):
            if p.name.startswith(('swim-','wind-')):continue
            if p.name.startswith('band-') and p.stem!='band-32':continue
            with Image.open(p) as im:
                assert im.size==(240,240)
                im.save(out/('dance.png' if p.stem=='band-32' else p.stem+'.png'))
        for prefix, keyframe, video in [('band','band-32','concert'),('swim','swim-00','aquarium'),('wind','wind-40','weather')]:
            with Image.open(stage/(keyframe+'.ppm')) as key:
                palette=key.quantize(colors=255)
            frames=[]
            for p in sorted(stage.glob(prefix+'-*.ppm')):
                with Image.open(p) as f: frames.append(f.quantize(palette=palette,dither=Image.Dither.NONE))
            frames[0].save(out/(video+'.gif'),save_all=True,append_images=frames[1:],duration=120,
                           loop=0,optimize=False)
        with wave.open(str(out/'tide-duet.wav'),'wb') as wav:
            wav.setparams((1,2,16000,0,'NONE',''));wav.writeframes(song.read_bytes())
        if shutil.which('ffmpeg'):
            subprocess.run(['ffmpeg','-v','error','-y','-framerate','25/3','-i',str(stage/'wind-%02d.ppm'),
                            '-f','s16le','-ar','16000','-ac','1','-i',str(stage/'weather.pcm'),
                            '-c:v','libx264','-crf','15','-pix_fmt','yuv420p','-c:a','aac','-b:a','80k',
                            '-movflags','+faststart',str(out/'weather.mp4')],check=True)
            subprocess.run(['ffmpeg','-v','error','-y','-framerate','25/3','-i',str(stage/'band-%02d.ppm'),
                            '-an','-c:v','libx264','-crf','15','-pix_fmt','yuv420p',
                            '-movflags','+faststart',str(out/'concert.mp4')],check=True)
    sources=sorted([*ROOT.glob('main/*.cpp'),*ROOT.glob('main/*.hpp'),*ROOT.glob('main/boards/**/*.cpp'),
                    *ROOT.glob('main/boards/**/*.hpp'),song])
    evidence={'wind_audio_replay':'simulated wind, rain, speaker echo mask, camera light direction and knock response',
              'music_input':'local 16 kHz mono PCM; music fixture, changing melody, silence, restart and speaker echo',
              'concert_audio':'silent while performing at all six volume settings',
              'tank_audio':'0..5; default 2; previous level resumes on exit',
              'app':manifest['id'],'board':BOARD,'version':manifest['version'],'sha256':manifest['sha256'],
              'native_dimensions':[240,240],'language':'zh-CN','theme':'dark','physical_board_tested':False,
              'direct_forecast_parsed':bool(args.forecast),'render_and_runtime_sources':{str(p.relative_to(ROOT)):sha(p) for p in sources},
              'previews':{p.name:sha(p) for p in sorted(out.glob('*')) if p.suffix in ('.gif','.wav','.png','.mp4')}}
    (out/'verification.json').write_text(json.dumps(evidence,indent=2)+'\n')
if __name__=='__main__':main()
