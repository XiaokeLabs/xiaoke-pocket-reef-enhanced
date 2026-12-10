#include "screen.hpp"
#include "keys.hpp"
#include "rhythm.hpp"
#include "camera_light.hpp"
#include "weather.hpp"
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <type_traits>
using namespace band;
namespace fs=std::filesystem;
static_assert(std::is_trivially_copyable_v<Save>);
double luminance(Color c) {
    auto linear=[](int channel) {
        double v=channel/255.;
        return v<=.04045 ? v/12.92 : std::pow((v+.055)/1.055,2.4);
    };
    return .2126*linear((c>>11)*255/31)+.7152*linear((c>>5&63)*255/63)+.0722*linear((c&31)*255/31);
}
void checkPrismPalette() {
    assert(prism::white==0xffff);
    for(auto ink:{prism::mint,prism::ice,prism::lemon,prism::peach,prism::rose,prism::lilac,prism::surface})
        assert(luminance(ink)>=.90);
    assert(luminance(prism::waterTop)<.004 && prism::waterDeep==0);
}
// Each seat must show a performer and change pose as the beat advances.
void checkPerformers() {
    std::array<Color, 240 * 240> resting{}, playing{};
    Art first(resting.data()), second(playing.data());
    dancers(first, 0);
    dancers(second, 128 + 256);
    for (int left : {12, 84, 161}) {
        int visible = 0, changed = 0;
        for (int y = 110; y < 193; ++y) {
            for (int x = left; x < left + 70; ++x) {
                const int i = y * 240 + x;
                visible += resting[i] != 0;
                changed += resting[i] != playing[i];
            }
        }
        assert(visible > 64 && changed > 16);
    }
}
void checkRhythm() {
    std::array<int16_t,Rhythm::blockSize> pcm{};
    for(int period:{36,50,80,100}) {
        Rhythm rhythm;
        for(int block=0;block<7*period;++block) {
            for(int i=0;i<Rhythm::blockSize;++i) {
                double t=(block%period)*.01+i/16000.;
                pcm[i]=static_cast<int16_t>(1850*std::exp(-t*25)*std::sin(6.283185*96*t));
            }
            rhythm.listen(pcm.data());
        }
        assert(rhythm.pose()>=0);
        pcm.fill(0);
        for(int block=0;block<225;++block) rhythm.listen(pcm.data());
        assert(rhythm.pose()==-1);
    }
    // An unmetered melody, a long break in percussion, stop, then replay.
    Rhythm melody;
    double phase=0;
    const int notes[]={261,330,392,294,349,440};
    auto roomTone=[&](int block) {
        for(int i=0;i<Rhythm::blockSize;++i)
            pcm[i]=int16_t(145*std::sin(6.283185*125*(block*.01+i/16000.)));
    };
    for(int block=0;block<320;++block) {
        roomTone(block);melody.listen(pcm.data());assert(melody.pose()<0);
    }
    for(int round=0;round<2;++round) {
        for(int block=0;block<1250;++block) {
            int frequency=block<450?notes[(block/44)%6]:294;
            for(auto& sample:pcm) {
                phase+=6.283185*frequency/16000;
                sample=int16_t(700*std::sin(phase)+160*std::sin(2*phase));
            }
            melody.listen(pcm.data());
            if(block>240) assert(melody.pose()>=0);
        }
        pcm.fill(0);
        for(int block=0;block<190;++block) {
            if(round==1) roomTone(block);
            melody.listen(pcm.data());
            if(block<80) assert(melody.pose()>=0);
        }
        assert(melody.pose()==-1);
    }
    // Steady fan-like noise, a DC offset and one sharp knock must stay idle.
    Rhythm room;
    uint32_t generator=123;
    for(int block=0;block<600;++block) {
        for(auto& sample:pcm) {
            generator=1664525u*generator+1013904223u;
            sample=200+int(generator>>24)-128;
            if(block==220) sample*=28;
        }
        room.listen(pcm.data());assert(room.pose()==-1);
    }
}
void checkWindAndLight() {
    Weather w;
    const char* response=R"({"current":{"temperature_2m":25,"weather_code":2,"is_day":1,"wind_speed_10m":6.5,"wind_gusts_10m":14,"wind_direction_10m":270},"current_units":{"wind_speed_10m":"m/s","wind_gusts_10m":"m/s","wind_direction_10m":"°"}})";
    assert(parseWeather(response,w) && w.wind.speed==6.5f && w.wind.gust==14 && w.wind.from==270);
    std::string wrong=response;wrong.replace(wrong.find("m/s"),3,"km/h");
    assert(parseWeather(wrong.c_str(),w) && w.wind.speed<0 && w.sky==Sky::Cloud);
    assert(parseWeather(R"({"current":{"temperature_2m":24,"weather_code":0,"is_day":1,"wind_speed_10m":null}})",w)
           && w.wind.speed<0 && w.wind.from<0);
    Tank calm,west,east;
    Climate c;c.weather={Sky::Clear,240,true};
    for(int i=0;i<100;++i) {
        calm.advance(.1f,c);
        Climate windy=c;windy.weather.wind={15,22,270};west.advance(.1f,windy);
        windy.weather.wind.from=90;east.advance(.1f,windy);
    }
    auto height=[](const Water& water) {
        float lo=100,hi=0;
        for(int x=0;x<240;++x){lo=std::min(lo,water.surface(x));hi=std::max(hi,water.surface(x));}
        return hi-lo;
    };
    assert(height(calm.water)<2 && height(west.water)>9 && height(east.water)>9);
    assert(west.water.drift>.85f && east.water.drift<-.85f);
    assert(west.motion[0].y>calm.motion[0].y+12);
    east.state.stock={};west.state.stock={};
    east.food[0]=west.food[0]={110,55,true};
    for(int i=0;i<10;++i) {
        c.weather.wind={15,22,270};west.advance(.1f,c);
        c.weather.wind.from=90;east.advance(.1f,c);
    }
    assert(west.food[0].x>120 && east.food[0].x<100);
    c.weather.wind={};
    for(int i=0;i<120;++i) west.advance(.1f,c);
    assert(height(west.water)<2 && std::abs(west.water.drift)<.001f);
    Water steady,gusty;
    for(int i=0;i<40;++i){steady.advance({4,4,270},i*.1f,.1f);gusty.advance({4,18,270},i*.1f,.1f);}
    assert(gusty.strength>steady.strength+.15f);
    std::array<uint8_t,96*96> gray{};
    int bias=0;
    for(int y=0;y<96;++y) std::fill_n(gray.begin()+y*96+48,48,230);
    assert(relativeLight(gray.data(),gray.size(),&bias)>25 && bias>95);
    for(auto& p:gray) p=230-p;
    assert(relativeLight(gray.data(),gray.size(),&bias)>25 && bias<-95);
    c.sensors.cameraLevel=50;c.sensors.lightBias=bias;
    for(int i=0;i<40;++i) calm.advance(.1f,c);
    assert(calm.beamBias<-90);
    c.sensors.lux=400;
    for(int i=0;i<80;++i) calm.advance(.1f,c);
    assert(std::abs(calm.beamBias)<.1f);
}
void checkSoundInteractions() {
    constexpr int n=Rhythm::blockSize;
    std::array<int16_t,n> pcm{},echo{};
    Rhythm detector;
    for(int block=0;block<180;++block) assert(!detector.listen(pcm.data()));
    for(int i=0;i<n;++i) pcm[i]=(i%8<4?5400:-5400);
    assert(!detector.listen(pcm.data()));
    pcm.fill(0);
    int knocks=0;
    for(int block=0;block<30;++block) knocks+=detector.listen(pcm.data());
    assert(knocks==1 && detector.pose()==-1);
    Tank startled,normal;Climate climate;
    startled.splash();
    for(int i=0;i<6;++i){startled.advance(.1f,climate);normal.advance(.1f,climate);}
    assert(startled.motion[0].y>normal.motion[0].y+8);
    for(int i=0;i<12;++i) startled.advance(.1f,climate);
    assert(startled.startled==0);
    TankSpeaker speaker;
    bool audible=false;
    for(int block=0;block<1400;++block) {
        // Feed back the last loudspeaker block after acoustic amplification.
        for(int i=0;i<n;++i) echo[i]=static_cast<int16_t>(pcm[i]*2);
        assert(!detector.listen(echo.data(),speaker.maskingEcho()) && detector.pose()==-1);
        const bool quiet=block>=1180;
        speaker.render(pcm.data(),n,block<1300?defaultVolume:0,1.f,Sky::Storm,
                       block%49==0?Sound::Feed:Sound::Silent,quiet && block<1300);
        bool signal=std::any_of(pcm.begin(),pcm.end(),[](auto v){return v!=0;});
        audible|=signal;assert(!quiet || !signal);
    }
    assert(audible);
    // A radio playing near the board must still be detected through local rain
    // sounds and delayed speaker bleed. Once dancing, the speaker stays silent.
    std::ifstream tune("main/tide_song.pcm",std::ios::binary);
    Rhythm withMusic;TankSpeaker rain;
    std::array<int16_t,n> source{};
    int danced=0;
    for(int block=0;block<1150;++block) {
        if(block>=375) {
            tune.read(reinterpret_cast<char*>(source.data()),sizeof(source));
            if(!tune) {tune.clear();tune.seekg(0);tune.read(reinterpret_cast<char*>(source.data()),sizeof(source));}
        }
        for(int i=0;i<n;++i) echo[i]=static_cast<int16_t>(source[i]/5+pcm[i]);
        withMusic.listen(echo.data(),rain.maskingEcho());
        const bool dancing=withMusic.pose()>=0;
        rain.render(pcm.data(),n,defaultVolume,.9f,Sky::Rain,Sound::Silent,dancing);
        if(danced) assert(dancing);
        if(dancing) {++danced;assert(std::all_of(pcm.begin(),pcm.end(),[](auto v){return v==0;}));}
    }
    assert(danced>375);
    echo.fill(0);
    for(int block=0;block<190;++block) withMusic.listen(echo.data());
    assert(withMusic.pose()<0);
    // Resume a feed cue at precisely the user's level, including manual mute.
    for(int volume=0;volume<=maxVolume;++volume) {
        TankSpeaker restored,reference;
        for(int block=0;block<10;++block) {
            restored.render(pcm.data(),n,volume,0.f,Sky::Clear,Sound::Hatch,true);
            assert(std::all_of(pcm.begin(),pcm.end(),[](auto v){return v==0;}));
        }
        const auto cue=Sound::Feed;
        restored.render(pcm.data(),n,volume,0.f,Sky::Clear,cue,false);
        reference.render(echo.data(),n,volume,0.f,Sky::Clear,cue,false);
        assert(pcm==echo);
        assert(std::any_of(pcm.begin(),pcm.end(),[](auto v){return v!=0;})==(volume!=0));
    }
    for(auto sound:{Sound::Wash,Sound::Rain,Sound::Thunder,Sound::Feed,Sound::Hatch}) {
        Soundscape synth;synth.play(sound,.8f);
        int peak=0;
        for(int block=0;block<40;++block) {
            synth.render(pcm.data(),n);for(auto v:pcm) peak=std::max(peak,std::abs(int(v)));
        }
        assert(peak>100 && peak<=1600);
        assert(!synth.render(pcm.data(),n));
        int previousPeak=0;
        for(int volume=0;volume<=maxVolume;++volume) {
            Soundscape adjustable;adjustable.play(sound,.8f);
            int measured=0;
            for(int block=0;block<40;++block) {
                adjustable.render(pcm.data(),n,volume);
                for(auto v:pcm) measured=std::max(measured,std::abs(int(v)));
            }
            assert(volume==0 ? measured==0 : measured>previousPeak);
            assert(std::abs(measured-int(peak*volume/float(defaultVolume)))<=3);
            previousPeak=measured;
        }
    }
}
void checkKeys() {
    TankKeys keys;Key up,down;
    auto sample=[&](bool u,bool d,unsigned t) {
        auto high=up.sample(u,t,800),low=down.sample(d,t,800);
        return keys.sample(up.stable,down.stable,high,low,t);
    };
    for(unsigned t=0;t<=2800;t+=10) {
        auto event=sample(t<1600,t>=60 && t<2000,t);
        assert(event==(t==890?TankKey::Menu:TankKey::None));
    }
    for(unsigned t=3000;t<=5100;t+=10) {
        auto event=sample(t<5000,false,t);
        assert(event==((t==3830 || t==4280 || t==4730)?TankKey::Louder:TankKey::None));
    }
    for(unsigned t=5200;t<6400;t+=10) {
        auto event=sample(false,t<6300,t);
        assert(event==(t==6030?TankKey::Quieter:TankKey::None));
    }
    Key k;
    auto press=[&](bool d,uint32_t t){return k.sample(d,t,800);};
    assert(press(true,10)==Press::None && press(false,15)==Press::None);
    assert(press(true,20)==Press::None && press(true,55)==Press::None);
    assert(press(false,90)==Press::None && press(false,122)==Press::Short);
    assert(press(true,200)==Press::None && press(true,240)==Press::None);
    assert(press(true,1039)==Press::None && press(true,1040)==Press::Long);
    assert(press(true,1200)==Press::None && press(false,1300)==Press::None && press(false,1332)==Press::None);
}
void checkWeather() {
    Weather w{};
    assert(parseWeather(R"({"current":{"is_day":0,"temperature_2m":-3.2,"weather_code":73}})",w));
    assert(w.sky==Sky::Snow && !w.day && w.temperature10==-32);
    for(int code:{61,67,82})assert(interpret(code)==Sky::Rain);
    assert(interpret(3)==Sky::Cloud && interpret(95)==Sky::Storm && interpret(48)==Sky::Fog);
    for(const auto* s:{"{}", "not-json",R"({"current":{"weather_code":3,"temperature_2m":null,"is_day":1}})",
        R"({"current":{"weather_code":3,"temperature_2m":30,"is_day":1}} trailing)"}) assert(!parseWeather(s,w));
    Climate c{};assert(!c.hasTemperature() && c.lit());c.weather={Sky::Rain,290,false};
    assert(c.hasTemperature() && c.temperature()==290 && !c.lit());c.sensors={350,140};c.lamp=2;
    assert(c.lit() && c.temperature()==140);c.sensors.lux=10;assert(!c.lit());
    std::array<uint8_t,96*96> gray{};
    assert(relativeLight(gray.data(),gray.size())==0);
    gray.fill(255);assert(relativeLight(gray.data(),gray.size())==100);
    assert(relativeLight(gray.data(),1)==-1);
    c.sensors.cameraLevel=95;assert(!c.lit());
    c.sensors.lux=-1;assert(c.lit());c.sensors.cameraLevel=8;assert(!c.lit());
}
void checkEcology() {
    Climate c{};Tank t;
    assert(t.count(Life::Fish)==6);
    Save previous{};
    previous.stock[0]=Tank::fry();
    previous.stock[1]=Tank::fry();
    assert(valid(previous,cityCount+1));
    t.state=previous;
    bool fryGrew=false,spawned=false,hatched=false,excreted=false,ate=false;
    for(int i=0;i<20*60*10;++i) {
        if(i%180==0)t.feed();
        if(t.state.waste>55)t.clean();
        t.advance(.1f,c);
        for(const auto& f:t.state.stock){
            if(f.growth>=65)fryGrew=true;
            if(f.digestion)ate=true;
        }
        for(const auto& p:t.droppings) if(p.active)excreted=true;
        if(t.count(Life::Egg)>0)spawned=true;
        if(spawned && t.count(Life::Fish)>2)hatched=true;
    }
    assert(ate && excreted && fryGrew && spawned && hatched && t.pushes);
    assert(t.count(Life::Fish)+t.count(Life::Egg)<=8);
    t.clean();assert(!t.state.waste);auto before=t.state.toy;
    for(int i=0;i<3;++i)t.changeToy();assert(t.state.toy==before);
    Save data;memcpy(&data,&t.state,sizeof(data));assert(valid(data,cityCount+1));
    data.stock[0].growth=101;assert(!valid(data,cityCount+1));
    Tank dark; dark.state=previous; c.sensors={0,240};
    for(int i=0;i<50;++i)dark.second(c);
    assert(dark.state.stock[0].growth==8);c.sensors.lux=700;
    for(int i=0;i<50;++i)dark.second(c);
    assert(dark.state.stock[0].growth>8);
    for(int temp:{60,385}) {
        Tank h;h.state=previous;c.sensors={250,temp};
        for(int i=0;i<20;++i)h.second(c);
        assert(h.count(Life::Fish)==2 && h.state.stock[0].health<100);
        c.sensors.temperature10=240;
        auto hp=h.state.stock[0].health;
        for(int i=0;i<24;++i)h.second(c);
        assert(h.state.stock[0].health>hp);
        c.sensors.temperature10=temp;
        for(int i=0;i<310;++i)h.second(c);
        assert(h.count(Life::Fish)==0);h.feed();assert(h.count(Life::Fish)==2);
    }
}
void image(const fs::path& path,const Tank& tank,const Climate& c,const NetworkView& net,const UI& ui,int sample) {
    std::array<uint16_t,240*240+2> p{};
    p.front()=0x1357;p.back()=0x2468;frame(p.data()+1,tank,c,net,ui,sample);
    assert(p.front()==0x1357 && p.back()==0x2468);
    std::ofstream f(path,std::ios::binary);f<<"P6\n240 240\n255\n";
    for(unsigned i=1;i+1<p.size();++i) {
        const int x=(i-1)%240,y=(i-1)/240;
        const int dx=2*x-239,dy=2*y-239;
        const int v=ui.controls.round && dx*dx+dy*dy>240*240 ? 0 : p[i];
        const char triple[]={char((v>>11)*255/31),char((v>>5&63)*255/63),char((v&31)*255/31)};
        f.write(triple,3);
    }
}
void checkBoardControls() {
    ReefControls keys;
    ControlMode single;
    auto press=[&](Page page,bool down,uint32_t time) {
        return keys.buttons(page,single,down,false,false,false,down,time).action;
    };
    assert(press(Page::Tank,true,1)==Control::None);
    assert(press(Page::Tank,true,31)==Control::None);
    assert(press(Page::Tank,false,100)==Control::None);
    assert(press(Page::Tank,false,130)==Control::Primary);
    press(Page::Tank,true,200);press(Page::Tank,true,230);press(Page::Tank,false,1030);
    assert(press(Page::Tank,false,1060)==Control::Menu);
    press(Page::Menu,true,1200);press(Page::Menu,true,1230);press(Page::Menu,false,1240);
    assert(press(Page::Menu,false,1270)==Control::Next);
    press(Page::Menu,true,1300);press(Page::Menu,true,1330);press(Page::Menu,false,2150);
    assert(press(Page::Menu,false,2180)==Control::Primary);
    press(Page::Menu,true,2300);press(Page::Menu,true,2330);
    assert(press(Page::Menu,true,5330)==Control::Exit);
    press(Page::Menu,false,5350);
    assert(press(Page::Menu,false,5380)==Control::None);

    ControlMode touch;touch.touch=true;touch.round=true;
    assert(keys.pointer(Page::Tank,touch,true,CareButton.x+4,CareButton.y+4,0).action==Control::Menu);
    assert(keys.pointer(Page::Menu,touch,false,0,0,0,false).action==Control::None);
    assert(keys.pointer(Page::Menu,touch,true,100,75,0).action==Control::None);
    keys.pointer(Page::Menu,touch,false,0,0,0);
    assert(keys.pointer(Page::Menu,touch,true,100,190,0).row==4);
    keys.pointer(Page::Menu,touch,false,0,0,4);
    auto select=keys.pointer(Page::Menu,touch,true,100,75,4);
    assert(select.action==Control::Primary && select.row==4);
}
void checkStripRendering() {
    Tank tank;Climate climate;NetworkView net;UI ui;
    climate.weather={Sky::Storm,236,true,Wind{12,18,160}};
    tank.feed();tank.advance(.1f,climate);
    std::array<uint16_t,reef::W*reef::H> whole{};
    std::array<uint16_t,reef::W*37+2> strip{};
    for(auto page:{Page::Tank,Page::Menu,Page::Climate,Page::Setup}) {
        ui.page=page;
        for(auto mode:{ControlMode{true,true},ControlMode{false,false,false,false,true},ControlMode{false,false,false,true,true}}) {
            ui.controls=mode;
            frame(whole.data(),tank,climate,net,ui,12);
            for(int top=0;top<reef::H;top+=37) {
                const int rows=std::min(37,reef::H-top),size=rows*reef::W;
                strip.front()=0x1357;strip[size+1]=0x2468;
                frame(strip.data()+1,tank,climate,net,ui,12,top,rows);
                assert(strip.front()==0x1357 && strip[size+1]==0x2468);
                assert(std::equal(strip.data()+1,strip.data()+size+1,whole.data()+top*reef::W));
            }
        }
    }
}
int main(int argc,char**argv) {
    checkBoardControls();checkStripRendering();
    if(argc==2 && std::string_view(argv[1])=="--board-smoke") return 0;
    assert(argc==3 || argc==4);
    const int layout=std::stoi(argv[2]);
    assert(layout>=0 && layout<=63);
    fs::path out=argv[1];fs::create_directories(out);
    // Match the host-rendered fish atlas byte for byte against the ESP image.
    std::ofstream(out/"atlas.bin",std::ios::binary).write(reinterpret_cast<const char*>(plates::fishPixels),
                                                        sizeof(plates::fishPixels));
    checkWindAndLight();checkSoundInteractions();checkRhythm();checkKeys();checkWeather();checkEcology();checkPrismPalette();checkPerformers();
    Tank t;Climate c;NetworkView net;UI ui;ui.controls=controlMode(layout);
    c.weather={Sky::Clear,223,true};
    image(out/"aquarium.ppm",t,c,net,ui,-1);
    Tank swimming=t;
    for(int i=0;i<64;++i) {
        char name[32];snprintf(name,sizeof(name),"swim-%02d.ppm",i);
        image(out/name,swimming,c,net,ui,-1);
        swimming.advance(.12f,c);
    }
    std::ifstream music("main/tide_song.pcm",std::ios::binary);
    assert(music.good());
    Rhythm rhythm;
    std::array<int16_t,Rhythm::blockSize> pcm{};
    int dancingFrames=0;
    ui.micReady=true;
    c.weather={Sky::Rain,223,true};t.feed();
    for(auto& animal:t.state.stock)if(animal.life==Life::Fish)animal.growth=44;
    for(int i=0;i<85;++i) {
        t.advance(.12f,c);
        char name[32];snprintf(name,sizeof(name),"band-%02d.ppm",i);
        for(int block=0;block<12;++block) {
            if(i<64) {music.read(reinterpret_cast<char*>(pcm.data()),sizeof(pcm));assert(music.good());}
            else pcm.fill(0);
            rhythm.listen(pcm.data());
        }
        if(i<64 && dancingFrames) assert(rhythm.pose()>=0);
        if(i>=80) assert(rhythm.pose()<0);
        if(i<64 && rhythm.pose()>=0) ++dancingFrames;
        image(out/name,t,c,net,ui,rhythm.pose());
    }
    assert(dancingFrames>=40);
    for(auto pair:{std::pair{"snow",Sky::Snow},{"rain",Sky::Rain},{"cloud",Sky::Cloud},{"clear",Sky::Clear},{"offline",Sky::Unknown}}) {
        c.weather={pair.second,pair.second==Sky::Snow?-23:223,true};
        image(out/(std::string(pair.first)+".ppm"),t,c,net,ui,-1);
    }
    // Same seed and time for all three visual comparisons. Wind values are
    // scenario inputs, independent of whichever city the real board uses.
    for(int level=0;level<3;++level) {
        Tank sample;Climate weather;
        weather.weather={Sky::Clear,223,true,Wind{level*7.f,level*10.f,270}};
        for(int k=0;k<60;++k) sample.advance(.1f,weather);
        const char* name=level==0?"calm":level==1?"breeze":"gale";
        image(out/(std::string(name)+".ppm"),sample,weather,net,ui,-1);
    }
    Tank stormTank;Climate storm;
    storm.weather={Sky::Storm,223,true,Wind{14,23,270}};
    TankSpeaker speaker;
    std::array<int16_t,Rhythm::blockSize> sound{};
    std::ofstream ambience(out/"weather.pcm",std::ios::binary);
    for(int i=0;i<80;++i) {
        char name[32];snprintf(name,sizeof(name),"wind-%02d.ppm",i);
        for(int k=0;k<12;++k) {
            stormTank.advance(.01f,storm);
            speaker.render(sound.data(),sound.size(),defaultVolume,stormTank.water.strength,storm.weather.sky,Sound::Silent,false);
            ambience.write(reinterpret_cast<const char*>(sound.data()),sizeof(sound));
        }
        image(out/name,stormTank,storm,net,ui,-1);
    }
    c.weather={Sky::Cloud,223,true,Wind{3.7f,7.2f,163}};
    c.sensors={560,225};net.online=true;
    for(auto pair:{std::pair{"care",Page::Menu},{"sensors",Page::Climate},{"setup",Page::Setup}}) {
        ui.page=pair.second;if(ui.page==Page::Setup){net.setup=true;strcpy(net.password,"0123456789");}
        image(out/(std::string(pair.first)+".ppm"),t,c,net,ui,-1);
    }
    ui.page=Page::Menu;ui.row=5;ui.volume=0;ui.soundOn=false;
    image(out/"muted.ppm",t,c,net,ui,-1);
    ui.page=Page::Tank;ui.notice="鱼缸音量  5 / 5";
    image(out/"volume.ppm",t,c,net,ui,-1);
    if(layout&OptionalTouch) {
        ui.controls=controlMode(layout,false);
        ui.page=Page::Tank;ui.notice=nullptr;
        image(out/"without-touch-tank.ppm",t,c,net,ui,-1);
        ui.page=Page::Menu;ui.row=0;
        image(out/"without-touch-care.ppm",t,c,net,ui,-1);
    }
    if(argc==4) {
        Weather live{};std::ifstream stream(argv[3]);std::string body{std::istreambuf_iterator<char>(stream),{}};
        assert(parseWeather(body.c_str(),live));
        std::cout<<"Forecast accepted. Wind "<<live.wind.speed<<" m/s, gust "<<live.wind.gust<<" m/s, from "<<live.wind.from<<" degrees.\n";
    }
    std::cout<<"Passed ecology, weather, sensors, keys, save format, offline beat detection, dance and native frames.\n";
}
