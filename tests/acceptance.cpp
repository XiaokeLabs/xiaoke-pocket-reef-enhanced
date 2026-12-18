#include "screen.hpp"
#include "play.hpp"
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
void checkToySwitch() {
    std::array<Color,240*240> visible{},hidden{},still{};
    for(int kind=0;kind<3;++kind) {
        Tank t;t.chooseToy(kind);t.state.stock={};
        for(bool reflected:{false,true}) {
            UI ui;
            if(reflected) ui.prismView={PrismView::Reflected,12,0,0};
            t.setToyEnabled(true);frame(visible.data(),t,{},{},ui,-1);
            t.setToyEnabled(false);frame(hidden.data(),t,{},{},ui,-1);
            t.toyX=57;frame(still.data(),t,{},{},ui,-1);
            assert(visible!=hidden && still==hidden);
            t.setToyEnabled(true);frame(still.data(),t,{},{},ui,-1);
            assert(visible==still && t.state.toy==kind);
        }
    }
    Tank t;t.setAuto(false);
    // Wait for interest in the toy instead of assuming slot 1 always goes first.
    for(int n=0;n<1200 && std::count(t.activity.begin(),t.activity.end(),Activity::Play)==0;++n)
        t.advance(.05f,{});
    assert(std::count(t.activity.begin(),t.activity.end(),Activity::Play)==1);
    const int visitor=t.playVisitor(t.state.seconds/7);
    assert(visitor>=0 && t.activity[visitor]==Activity::Play);
    t.setToyEnabled(false);
    const float x=t.toyX,y=t.toyY;
    const auto pushes=t.pushes;
    for(int k=0;k<2400;++k) {
        t.advance(.05f,{});
        assert(t.toyX==x && t.toyY==y && !t.toySpeed && t.pushes==pushes);
        for(auto a:t.activity) assert(a!=Activity::Play);
    }
    assert(std::string_view(play::apply(t,"word,012000101,42,c0"))=="ok");
    for(int k=0;k<6000 && !t.wordTouches;++k)t.advance(.05f,{});
    assert(t.wordTouches && t.pushes==pushes);
    t.setToyEnabled(true);
    for(int k=0;k<6000 && t.pushes==pushes;++k)t.advance(.05f,{});
    assert(t.pushes>pushes);
    std::puts("PASS three toys hidden on both views, no ghost play, independent word nudges and resume");
}

void checkDepthLayers() {
    using Frame=std::array<Color,240*240>;
    static Frame front,back,clear,strip;
    // The same rock must hide the far fish and leave the near fish
    // visible. A front frond can cover the middle fish above the rock.
    for(bool leaves:{false,true}) {
        Tank t;t.state.stock={};
        t.eco.places[3]={120,165};t.eco.places[1]={120,199};
        t.growth(1)=95;t.root(1).shoots=3;
        const int y=leaves?137:169;
        t.motion[0]={120.f,float(y),1};
        frame(clear.data(),t,{},{},{},-1);
        t.state.stock[0]=Tank::fry();t.state.stock[0].growth=100;
        frame(front.data(),t,{},{},{},-1);
        t.motion[0].z=leaves?.5f:1.f;
        frame(back.data(),t,{},{},{},-1);
        int hidden=0,shown=0;
        for(int v=y-4;v<=y+4;++v) for(int x=109;x<=131;++x) {
            const auto i=v*240+x;
            if(front[i]!=clear[i] && back[i]==clear[i]) ++hidden;
            if(back[i]!=clear[i]) ++shown;
        }
        assert(hidden>=3 && (leaves?shown>30:shown<40));
        for(int row=0;row<240;row+=8)frame(strip.data()+240*row,t,{},{},{},-1,row,8);
        assert(strip==back);
    }
    std::puts("PASS near and far rock and leaf occlusion and strip replay");
}

// Check the last visible suction frame, not just the simulation's
// post-contact coordinates. Cover the edges, pitch and the reflected LCD.
void checkFlakePixels() {
    int hits=0,frames=0;
    std::array<Color,240*240> pixels{};
    for(bool neon:{false,true}) for(float z:{0.f,.5f,1.f}) for(int kind=0;kind<speciesCount;++kind) for(int hz:{15,30,60})
    for(int growth:{15,35,60,95}) for(int x=18;x<=222;x+=3) {
        Tank t;t.setAuto(false);
        for(int i=1;i<8;++i) t.state.stock[i]={};
        t.motion[0].z=z;
        auto& diner=t.state.stock[0];
        diner.growth=growth;diner.fullness=25;
        t.eco.genes[0].shape=kind;t.eco.setNeon(neon);
        assert(t.feed(x));
        for(int step=0;step<hz*10;++step) {
            auto& p=t.food[0];
            if(p.active && p.pull==1) {
                assert(!t.eco.meals && p.eater==0);
                for(int margin:{0,12}) {
                    UI ui;
                    if(margin) ui.prismView={PrismView::Reflected,12,0,0};
                    const auto& m=t.motion[0];
                    const auto outline=fishOutline(diner,t.eco.genes[0],m,nullptr,neon);
                    const int lift=margin?margin-31:0;
                    const float scale=margin?(92-margin)/96.f:1.f;
                    const float cx=positionNearWall(m.visualX(),120+(m.visualX()-120)*scale,
                        scale,margin+1.f-outline.minX,238.f-margin-outline.maxX);
                    const float vy=34+margin+(m.visualY()-34)*(167-margin-lift)/167.f;
                    const float cy=std::max(t.water.surface(int(cx))+margin-outline.minY+1,
                                          std::min(vy,200.f-lift-outline.maxY));
                    auto mouth=t.lipAt(0,m);
                    if(neon) {mouth.dx*=Art::cyberScale;mouth.dy*=Art::cyberScale;}
                    const int px=std::lround(cx+mouth.dx),line=std::max(margin+56,int(std::lround(cy+mouth.dy)));
                    const int py=margin?239-line:line;
                    assert(px>=margin && px<240-margin && py>=margin && py<240-margin);
                    frame(pixels.data(),t,{},{},ui,-1);
                    Art art(pixels.data());art.neon=neon;
                    if(pixels[py*240+px]!=art.accent(prism::lemon))
                        std::fprintf(stderr,"occlusion hz=%d growth=%d x=%d margin=%d pixel=%d,%d\n",hz,growth,x,margin,px,py);
                    assert(pixels[py*240+px]==art.accent(prism::lemon));
                    ++frames;
                }
                t.advance(1.f/hz,{});
                assert(!p.active && t.eco.meals==1 && diner.fullness>25);
                ++hits;break;
            }
            t.advance(1.f/hz,{});
        }
    }
    assert(hits==6*speciesCount*828 && frames==6*speciesCount*1656);
    std::puts("PASS 49680 flake contacts and 99360 LCD mouth pixels, ten species, both skins, three depths, full and reflected");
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
    // Across the complete cycle the choreography must keep the same
    // numbered parts, including eyelids, fingers and drumsticks.
    struct Sample {
        int count=0;
        std::array<concert::Ink,320> colors{};
        std::array<concert::Brush,320> brushes{};
        std::array<std::array<float,4>,320> points{};
    };
    const auto capture=[](void* ctx,concert::Ink ink,concert::Brush brush,float x,float y,float a,float b) {
        auto& frame=*static_cast<Sample*>(ctx);
        const int i=frame.count++;
        assert(i<int(frame.points.size()) && x>0 && x<240 && y>0 && y<184);
        if(brush==concert::Oval) assert(a>0 && b>0 && a<128 && b<128);
        else assert(a>0 && b>0 && a<240 && b<184);
        frame.colors[i]=ink;frame.brushes[i]=brush;frame.points[i]={x,y,a,b};
    };
    Sample last;
    for(int phase=0;phase<=512;++phase) {
        const int pose=phase%512;
        Sample now;
        concert::perform({&now,capture},pose);
        assert(now.count>200);
        if(phase) {
            assert(last.count==now.count && last.colors==now.colors && last.brushes==now.brushes);
            for(int i=0;i<now.count;++i) for(int j=0;j<4;++j)
                assert(std::abs(last.points[i][j]-now.points[i][j])<1);
        }
        last=now;
        if(pose%4) continue;
        for(int shift:{0,4,12}) {
            resting.fill(0);playing.fill(0);
            Art full(resting.data());dancers(full,pose,shift);
            for(int top=0;top<240;top+=12) {
                Art slice(playing.data()+top*240,top,12);
                dancers(slice,pose,shift);
            }
            assert(resting==playing);
        }
    }
    std::printf("PASS band 512 phases, %d stable shapes, full and strip rendering\n",last.count);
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
    // Isolate current-driven diving from a play bid that can pull the
    // leading swimmer (and its companions) back towards the surface.
    for(auto* sample:{&calm,&west,&east}) sample->setToyEnabled(false);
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
        assert(event==(t==870?TankKey::Menu:TankKey::None));
    }
    for(unsigned t=3000;t<=5100;t+=10) {
        auto event=sample(t<5000,false,t);
        assert(event==((t==3810 || t==4260 || t==4710)?TankKey::Louder:TankKey::None));
    }
    for(unsigned t=5200;t<6400;t+=10) {
        auto event=sample(false,t<6300,t);
        assert(event==(t==6010?TankKey::Quieter:TankKey::None));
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
    Tank dark; dark.setAuto(false);dark.state=previous; c.sensors={0,240};
    for(int i=0;i<50;++i)dark.second(c);
    assert(dark.state.stock[0].growth==8);c.sensors.lux=700;
    for(int i=0;i<50;++i)dark.second(c);
    assert(dark.state.stock[0].growth>8);
    for(int temp:{-180,485}) {
        Tank h;h.migrate(previous);c.sensors={0,temp};
        h.state.stock[0].fullness=2;
        h.state.stock[1].health=32;
        h.care.level=75;h.care.oxygen=21;h.care.dissolved=80;
        h.care.clog=90;h.care.bed[1]={97,76,84,5};h.state.waste=84;
        h.care.water10=temp<0?120:379;
        bool fed=false,lit=false,changed=false,heated=false;
        for(int tick=0;tick<24*3600*4;++tick) {
            h.advance(.25f,c);
            auto a=h.job.action;
            fed|=a==Action::Nursery || a==Action::Feed;
            lit|=h.lamp;
            changed|=a==Action::Exchange;
            heated|=a==(temp<0?Action::Heat:Action::Cool);
            assert(h.count(Life::Fish)>=2 && h.care.valid());
            assert(h.state.stock[0].life==Life::Fish && h.state.stock[1].life==Life::Fish);
            if(!h.day(c)) assert(!h.lamp);
        }
        assert(fed && lit && changed && heated);
        assert(h.care.water10>=200 && h.care.water10<=300 && h.state.waste<35);
        for(auto f:h.state.stock) if(f.life==Life::Fish) assert(f.health>90 && f.fullness>10);
    }
    Tank empty;empty.migrate(Save{});empty.second(c);
    assert(empty.count(Life::Fish)==2);
    Tank h;h.setAuto(false);h.state=previous;h.care.water10=80;
    for(int i=0;i<120;++i) h.second(c);
    assert(h.count(Life::Fish)==2 && h.state.stock[0].health==98);
    h.care.water10=245;
    for(int i=0;i<60;++i) h.second(c);
    assert(h.state.stock[0].health==100);
    h.state.stock={};assert(h.feed() && h.count(Life::Fish)==2);
    Tank patch;patch.setAuto(false);patch.care.bed[1].film=90;patch.care.bed[2].film=88;
    assert(patch.start(Action::Wipe,1) && !patch.feed());
    for(int i=0;i<8;++i) patch.second(c);
    assert(!patch.care.bed[1].film && patch.care.bed[2].film==88);
    assert(patch.feed() && !patch.feed());
    for(int i=0;i<80;++i) patch.advance(.25f,c);
    assert(!patch.feed() && patch.state.stock[0].fullness>60);
    for(int k=1;k<int(Action::Total);++k) {
        Soundscape fx;fx.play(soundFor(Action(k)));int16_t block[800]{};
        assert(fx.render(block,800));
        assert(std::any_of(std::begin(block),std::end(block),[](auto v){return v!=0;}));
    }
}
void checkEcosystem() {
    Tank t;
    const SnapshotV2 old=t;
    t.adoptLegacy(old);
    assert(t.sane(cityCount+1,t.album) && t.eco.seen==63);
    auto cmd=[&](std::string_view line,std::string_view want="ok") {assert(play::apply(t,line)==want);};
    for(auto s:{"move,6118182","move,1023162","move,1217202","move,0056161","move,0056203",
                "move,0+12162","move,12121","theme,4","reset,1","spot,36","refuge,8","return,0"}) cmd(s,"invalid");
    cmd("move,3118182");cmd("theme,1");cmd("theme,2","locked");cmd("theme,3","locked");
    assert(t.eco.places[3].x==118 && t.eco.places[3].y==182 && t.eco.theme==1 && (t.eco.badges&1024));
    cmd("reset,0");assert(t.eco.places[3].x==87);
    auto id=t.eco.genes[0].id;
    cmd("refuge,0");cmd("refuge,1");cmd("refuge,2");cmd("refuge,3");cmd("refuge,4","wait");
    assert(t.refuge[0].gene.id==id && t.sane(cityCount+1,t.album));
    cmd("return,0");cmd("return,1");cmd("return,2");cmd("return,3");
    assert(t.eco.genes[0].id==id && t.count(Life::Fish)==6);
    for(auto &f:t.state.stock) if(f.life==Life::Empty) f=Tank::fry();
    cmd("refuge,0");t.state.stock[0]=Tank::fry();t.eco.genes[0].id=t.eco.nextId();
    const auto last=t.eco.genes[7].id;cmd("return,0");
    assert(t.eco.genes[7].id==id && t.refuge[0].gene.id==last);
    t=Tank{};cmd("auto,0");
    auto& patch=t.eco.plants[1];patch.cells[4]=8;patch.cells[5]=9;t.care.bed[1].film=17;
    cmd("spot,13","clear");cmd("spot,16");cmd("spot,17","wait");
    for(int i=0;i<8;++i)t.second({});
    assert(!patch.cells[4] && patch.cells[5]==9 && t.care.bed[1].film==9 && (t.eco.missions&2));
    auto bad=static_cast<Snapshot&>(t);bad.eco.places[1].y=9;assert(!bad.sane(cityCount+1,t.album));
    bad=t;bad.eco.genes[0].home=3;assert(!bad.sane(cityCount+1,t.album));
    bad=t;bad.eco.plants[0].cells[9]=19;assert(!bad.sane(cityCount+1,t.album));
    t=Tank{};auto& e=t.eco;auto& h=t.care;
    h.bed[0].film=20;h.bed[2].dirt=20;h.dissolved=10;
    for(int m=1;m<=96;++m)e.cycle(h,m,true,6,10);
    assert(e.divisions && e.stableMinutes==96 && e.cleaners[0].meals && e.cleaners[1].meals);
    assert(h.clog && e.biofilm>60 && e.nutrients!=32 && e.valid());
    int size=h.bed[0].plant;
    auto sleeping=e;auto night=h;
    for(int m=97;m<697;++m) {
        sleeping.cycle(night,m,false,6,0,false);
        night.level=98;night.clog=5;night.dissolved=10;
    }
    assert(!sleeping.plants[0].shade && night.bed[0].plant==size);
    for(int m=97;m<300;++m)e.cycle(h,m,false,6,10);
    assert(h.bed[0].plant<size && e.plants[0].shade>6);
    e.mission(0);e.mission(1);e.mission(2);e.mission(2);
    assert(e.missions==7 && e.completedDays==1);
    e.cycle(h,1440,true,6,0);assert(!e.missions);
    t=Tank{};t.state.stock[0].growth=t.state.stock[1].growth=80;t.advance(1,{});
    auto child=t.eco.genes[6];
    assert(t.count(Life::Egg)==1 && child.generation==2 && child.mother==1 && child.father==2);
    assert(t.activity[0]==Activity::Guard && t.activity[1]==Activity::Guard);
    for(int i=0;i<75;++i)t.advance(1,{});
    assert(t.state.stock[6].life==Life::Fish && t.eco.hatched==1 && (t.eco.seen&64));
    cmd("theme,3");
    for(int i=0;i<3;++i) cmd("shell,"+std::to_string(t.care.shell));
    cmd("theme,2");assert(t.sane(cityCount+1,t.album));
    for(int i=0;i<3*86400*4;++i) {
        t.advance(.25f,{});
        if(!(i%240)) {
            assert(t.sane(cityCount+1,t.album) && t.count(Life::Fish)>=7);
            for(auto b:t.care.bed) assert(b.plant>=12);
        }
    }
    assert(t.count(Life::Fish)==8 && t.eco.discovered()==0x3cf && t.eco.meals && t.eco.trimmed);
    for(auto f:t.state.stock) assert(f.health>90 && f.fullness>=10);
    assert(!(t.eco.badges&(1<<9)));
    cmd("refuge,0");cmd("refuge,1");
    for(int i=0;i<86400 && t.count(Life::Fish)<8;++i) t.advance(1,{});
    assert(t.count(Life::Fish)==8 && t.eco.discovered()==1023 && (t.eco.badges&(1<<9)));
    assert(t.eco.genes[0].shape==4 && t.eco.genes[1].shape==5);
    std::puts("PASS ten species with mint and violet hatchlings after two residents rest");
}
void checkCleaning() {
    Tank t;t.setAuto(false);
    auto command=[&](std::string_view request,std::string_view response) {
        assert(play::apply(t,request)==response);
    };
    for(auto a:{Action::Vacuum,Action::Wipe,Action::Leaves,Action::Trim}) {
        assert(!t.start(a,0) && t.job.action==Action::Idle && t.cue==Action::Idle);
    }
    for(auto request:{"sweep,12","sweep,9","sweep,14","vacuum,0","wipe,0","leaves,2","spot,35",
                     "service,7","service,8","service,10","service,11"}) command(request,"clear");
    command("sweep,13","invalid");assert(!t.care.cursor && !t.eco.missions);
    // The dropping is not sediment until it reaches the sand, even when the
    // fish was on the opposite side of a zone boundary.
    t.motion[0]={84,160,1};t.state.stock[0].digestion=1;t.advance(1,{});
    assert(t.droppings[0].active && t.droppings[0].x==78 && !t.state.waste);
    command("sweep,9","clear");
    for(int i=0;i<24;++i)t.advance(.25f,{});
    assert(!t.droppings[0].active && t.deposits.bottom[78]==5 && t.care.bed[0].dirt==5);
    t.addDirt(26,5);t.addDirt(178,2);
    command("vacuum,0","ok");
    assert(t.pass.length==2 && !t.pass.removed && t.cue==Action::Idle);
    t.contact(.65f);assert(t.state.waste==12);
    t.contact(2.2f);
    assert(t.deposits.bottom[26]==0 && t.deposits.bottom[78]==5 && t.state.waste==7);
    assert(t.cue==Action::Vacuum && t.pass.removed==5);
    // Fresh material at either an already swept or a pending position survives.
    t.addDirt(26,2);t.addDirt(78,2);t.addDirt(55,3);
    t.contact(4.9f);
    assert(t.deposits.bottom[78]==2 && t.deposits.bottom[26]==2 && t.deposits.bottom[55]==3);
    assert(t.deposits.bottom[178]==2 && t.state.waste==9);
    for(int i=0;i<5;++i)t.second({});
    assert(t.job.action==Action::Idle && t.sane(cityCount+1,t.album));
    command("sweep,9","ok");
    bool right=false;
    for(int i=0;i<18;++i) {
        if(t.job.action==Action::Vacuum) {assert(t.job.zone!=1);right|=t.job.zone==2;}
        t.second({});
    }
    assert(right && !t.state.waste);
    // A shrimp ate the only target before the mouth arrived.
    t=Tank{};t.setAuto(false);t.state.seconds=299;t.addDirt(189,1);
    assert(t.start(Action::Vacuum,2));t.advance(1,{});
    assert(!t.state.waste && t.cue==Action::Idle && t.job.action==Action::Idle && !t.care.cursor);
    // All cells disappear only as the bristles cross their actual coordinates.
    t=Tank{};t.setAuto(false);
    for(int i:{0,4,7,11})t.eco.plants[2].cells[i]=12;
    t.care.bed[2].film=48;t.restorePositions();
    command("wipe,2","ok");assert(t.pass.length==4);
    bool partial=false;
    for(int k=1;k<=700;++k) {
        auto old=t.deposits.glass;
        t.contact(k*.01f);
        const auto tip=t.pass.position(t.jobAge());
        for(int j=0;j<36;++j) if(old[j]!=t.deposits.glass[j]) {
            assert(j>=24 && tip.contact && t.pass.strokes[tip.target].cell==j%12);
            int removed=old[j]^t.deposits.glass[j];
            for(int bit=0;bit<12;++bit) if(removed&(1<<bit)) {
                assert(std::abs(Deposits::speckY(j%12,bit)-std::round(tip.y))<=2);
                assert(std::abs(Deposits::speckX(2,j%12,bit)-tip.x)<=10);
            }
            if(t.deposits.glass[j]) partial=true;
            assert(t.sane(cityCount+1,t.album));
        }
    }
    assert(partial && !t.care.bed[2].film && t.pass.removed==48);
    t=Tank{};t.setAuto(false);t.eco.places[2]={33,192};
    command("trim,2","ok");command("move,2198200","wait");
    for(int i=0;i<5;++i)t.second({});
    assert(t.care.bed[2].plant==48 && !t.care.bed[0].leaves && t.cue==Action::Trim);
    for(int i=0;i<3;++i)t.second({});
    assert(t.care.bed[0].leaves==2 && !t.care.bed[2].leaves);
    command("leaves,2","clear");command("leaves,0","ok");
    t.contact(.5f);assert(t.care.bed[0].leaves==2);
    t.contact(4.8f);assert(!t.care.bed[0].leaves && t.pass.removed==2);
    // Round-trip the positional save and upgrade a non-empty previous save.
    t=Tank{};t.addDirt(128,5);t.deposits.shed(t.care,59);
    t.eco.plants[1].cells[2]=7;t.care.bed[1].film=7;
    t.deposits.sync(t.care,t.eco);t.deposits.glass[14]=0x755;
    Snapshot stored=t;
    assert(stored.sane(cityCount+1,t.album) && stored.deposits.bottom[128]==5 && stored.deposits.glass[14]==0x755);
    stored.deposits.bottom[128]=0;assert(!stored.sane(cityCount+1,t.album));
    SnapshotV3 previous;
    previous.adoptLegacy(static_cast<const SnapshotV2&>(t));
    previous.eco.plants=t.eco.plants;
    Snapshot current;
    current.adoptLegacy(previous);
    assert(current.sane(cityCount+1,t.album) && current.care.bed[1].dirt==5 && current.care.bed[0].leaves==1);
}
void checkPlay() {
    static_assert(std::is_trivially_copyable_v<Snapshot> && std::is_trivially_copyable_v<Album>);
    Tank t;
    auto command=[&](std::string_view str,std::string_view expected) {
        auto actual=play::apply(t,str);
        if(actual!=expected) std::cerr<<str.substr(0,40)<<" expected "<<expected<<" got "<<actual<<std::endl;
        assert(actual==expected);
    };
    for(auto s:{"draw,aa,008080","draw,ff,ff00ff888808","draw,00,001080001001","draw,aa,000001889908",
                "draw,aa,00008001010z","feed,-1","feed,240","auto,2","garden,220","wipe,3","visit,4","erase,0","song,9"})
        command(s,"invalid");
    command("draw,e9b1bc,00808080ff0100ff05","ok");
    assert(t.albumDirty && t.count(Life::Fish)==7 && t.sane(cityCount+1,t.album));
    command("erase,0","invalid");
    command("draw,41,80808001ff01","ok");
    command("draw,42,80808001ff01","stored");
    auto original=t.state.stock[5];
    command("visit,2","ok");
    assert(t.care.fish[5].design==3 && t.count(Life::Fish)==8);
    t.state.stock[5].growth=47;
    Snapshot checkpoint=t;
    Tank restored;
    static_cast<Snapshot&>(restored)=checkpoint;restored.album=t.album;
    assert(restored.sane(cityCount+1,restored.album) && !restored.sane(cityCount+1,Album{}));
    t=restored;
    command("visit,2","ok");assert(t.state.stock[5].growth==original.growth);
    command("visit,2","ok");assert(t.state.stock[5].growth==47);
    command("visit,2","ok");command("erase,2","ok");
    command("auto,0","ok");assert(!t.care.automatic);command("auto,1","ok");
    command("feed,66","ok");command("feed,77","wait");
    command("song,1","ok");command("song,2","ok");command("song,0","ok");
    command("song,1","ok");command("song,2","ok");command("song,0","wait");
    for(int i=0;i<12;++i) t.second({});
    assert(t.showTicks && t.song==2 && t.queued==1 && t.waitingCount==2);
    for(int i=0;i<48;++i) t.second({});
    assert(!t.queued && !t.showTicks && t.eco.concerts==5 && (t.eco.badges&128));
    command("decor,2","invalid");
    for(int i=0;i<3;++i) command("shell,"+std::to_string(t.care.shell),"ok");
    command("decor,2","ok");
    t=Tank{};t.state.stock.fill(Tank::fry());
    for(int i=0;i<4;++i) {
        std::string line="draw,"+std::string(48,'7')+",";
        for(int k=0;k<96;++k) line+="808080";
        command(line,"stored");
    }
    command("draw,42,80808001ff01","full");
    for(auto& b:t.care.bed) {b.dirt=100;b.film=100;b.leaves=100;}
    t.restorePositions();t.sumDirt();
    for(auto& g:t.eco.genes) {g.id=65535;g.mother=65534;g.father=65533;g.generation=255;}
    for(auto& event:t.care.log) event={4294967295u,Action::Vacuum,2,100,100};
    for(auto& drop:t.droppings) drop={205,199,true};
    for(auto& p:t.food) p={209,180,true};
    assert(t.start(Action::Wipe,2));
    char json[play::replyLimit];
    assert(!play::describe(t,json,12) && play::describe(t,json,sizeof(json)));
    auto root=cJSON_Parse(json);
    assert(root && cJSON_GetArraySize(cJSON_GetObjectItem(root,"fish"))==8 &&
           cJSON_GetArraySize(cJSON_GetObjectItem(root,"art"))==4);
    cJSON_Delete(root);
    NetworkView net;UI ui;Climate climate;SoundLog log;
    net.custom=true;std::strcpy(net.customName,"港湾");
    std::strcpy(net.password,"NO_PASSWORD");std::strcpy(net.play.pin,"S3CRET");
    climate.weather={Sky::Rain,219,false,{3,5,270}};
    climate.sensors={311,238,46,-9};
    Live live{ui,net,climate,log,6000,172,[](int id){return id!=1;}};
    for(int i=0;i<13;++i) log.add(5800+i,Sound::Siphon);
    auto send=[&](const char* line,const char* result){
        assert(!std::strcmp(play::apply(t,line,&live),result));
    };
    send("volume,6","invalid");send("sound,-1","invalid");send("lamp,3","invalid");
    send("city,9","invalid");send("city,1","save");send("city,8","ok");assert(t.state.city==8);
    net.custom=false;send("city,8","invalid");net.custom=true;
    send("volume,0","ok");assert(!ui.soundOn && !ui.volume);
    send("sound,1","ok");assert(ui.soundOn && ui.volume==defaultVolume);
    send("volume,4","ok");send("sound,0","ok");assert(ui.volume==4 && !ui.soundOn);
    send("sound,1","ok");send("lamp,2","ok");assert(t.state.lamp==2 && !live.gain(t));
    send("prism,0122020","invalid");send("prism,0122020112200a","invalid");
    send("prism,01220201123320","invalid");send("prism,01220201212020","invalid");
    ui.controls.round=true;send("prism,01220201122218","invalid");ui.controls.round=false;
    ui.page=Page::Prism;send("prism,01220201122218","changed");ui.page=Page::Tank;
    send("prism,01220201122218","ok");assert(ui.view().reflected() && ui.view().dx==2 && ui.view().dy==-2);
    send("prism,01220202122020","changed");send("prism,11222182122020","ok");
    assert(!ui.view().reflected() && ui.view().size()==216);
    for(auto a:{Action::Wipe,Action::Heat,Action::Cool,Action::Air,Action::Filter,Action::Rinse,
                Action::Exchange,Action::Refill,Action::Settle,Action::Rescue,Action::Trim}) {
        t.job.action=a;t.elapsed=2.5f;
        // Full-size artwork and active care must fit both protocol shapes.
        assert(!play::describe(t,json,12,&live,"0") && play::describe(t,json,sizeof(json),&live,"0"));
        assert(!strstr(json,"NO_PASSWORD") && !strstr(json,"S3CRET"));
        root=cJSON_Parse(json);assert(root);
        assert(cJSON_IsObject(cJSON_GetObjectItem(root,"details")));
        assert(std::strlen(cJSON_GetObjectItem(root,"basis")->valuestring)==16);
        cJSON_Delete(root);
        assert(play::describe(t,json,sizeof(json),&live));
        assert(!strstr(json,"NO_PASSWORD") && !strstr(json,"S3CRET"));
        root=cJSON_Parse(json);assert(root);
        auto device=cJSON_GetObjectItem(root,"device");
        assert(cJSON_GetArraySize(cJSON_GetObjectItem(device,"cues"))==8);
        assert(cJSON_GetArraySize(cJSON_GetObjectItem(device,"cities"))==cityCount+1);
        assert(cJSON_GetArrayItem(cJSON_GetObjectItem(device,"sensors"),2)->valueint==46);
        assert(cJSON_GetArrayItem(cJSON_GetObjectItem(device,"weather"),5)->valueint==270);
        assert(std::strlen(cJSON_GetObjectItem(device,"scene")->valuestring)>800);
        cJSON_Delete(root);
    }
    live.now+=1600;live.externalPose=-1;t.job.action=Action::Idle;
    assert(play::describe(t,json,sizeof(json),&live) && strstr(json,"\"cues\":[]") && strstr(json,"\"scene\":\"\""));
    TankSpeaker speaker;int16_t samples[160]{};Sound ambient=Sound::Silent;
    for(int i=0;i<=350;i++) ambient=speaker.render(samples,160,2,0,Sky::Rain,Sound::Silent,false);
    assert(ambient==Sound::Rain);
    t.album.drawings[0].size=255;assert(!t.sane(cityCount+1,t.album));
}
void checkFloatingWords() {
    Tank tank;
    UI ui;NetworkView net;Climate c;SoundLog audio;
    Live live{ui,net,c,audio,0,-1,nullptr};
    auto add=[&](std::string_view command,std::string_view expected) {
        assert(play::apply(tank,command,&live)==expected);
    };
    const int fish=tank.count(Life::Fish);
    for(auto invalid:{"word,012000101,41,00","word,012000101,41424344454647,c0",
                      "word,012000101,00,c0","word,012000101,c180,c0",
                      "word,012000101,eda080,c0","word,012000101,f4908080,c0",
                      "word,012000101,2020,c0","word,01200001a,41,c0",
                      "word,032006d1a,41,c0","word,064000101,41,c0","unword,00000000"}) add(invalid,"invalid");

    const std::string six="e6b5b7e6b5aae99c93e899b94232";
    const std::string mask(textMaskLimit*2,'f');
    add("word,252126c1a,"+six+","+mask,"ok");
    add("word,012000101,41,c0","ok");
    add("word,031010404,f09f90a0,cc33cc33","ok");
    add("word,012000101,41,c0","textfull");
    assert(tank.textDirty && tank.floatingText.valid());
    const auto initial=tank.floatingText.items[0];
    assert(initial.width==108 && initial.height==26 && initial.bytes()==textMaskLimit);
    assert(initial.coverage(-1,0)==0 && initial.coverage(107,25)==3);
    for(int margin:{0,12,20}) {
        for(int i=0;i<900;++i) {
            const auto pos=textPosition(initial,0,i*.1f,margin,bottomLift(margin));
            assert(pos.x-initial.width/2.f>=margin+3 && pos.x+initial.width/2.f<=240-margin-3);
        }
    }
    char json[play::replyLimit];
    assert(play::describe(tank,json,sizeof(json),&live));
    auto* root=cJSON_Parse(json);assert(root);
    const auto* words=cJSON_GetObjectItem(root,"words");
    assert(cJSON_GetArraySize(words)==3);
    assert(cJSON_GetArrayItem(cJSON_GetArrayItem(words,0),0)->valueint==1);
    assert(cJSON_GetArrayItem(cJSON_GetArrayItem(words,0),8)->valueint==26);
    cJSON_Delete(root);
    auto oldPose=textPosition(initial,0,tank.elapsed);
    for(int i=0;i<120;++i)tank.advance(.1f,c);
    assert(tank.count(Life::Fish)==fish && tank.eco.meals==0 && tank.care.mealWait==0 &&
           tank.care.cursor==0 && tank.eco.spawned==0);
    assert(textPosition(initial,0,tank.elapsed).x!=oldPose.x);
    add("unword,00000001","ok");add("unword,00000001","changed");
    add("word,012000101,41,c0","ok");
    assert(tank.floatingText.items[0].id==4);
    add("unword,00000001","changed");

    // Artwork styles and text decorations are independent of fish biology.
    add("draw,41,80809001ff06","ok");
    const auto slot=play::occupied(tank,0);
    assert(slot>=0 && tank.album.drawings[0].scaleIndex()==2);
    tank.state.stock[slot].fullness=13;
    add("feed,120","ok");
    assert(tank.job.zone==slot && tank.job.action==Action::Nursery);
    for(int i=0;i<200;++i)tank.advance(.1f,c);
    assert(tank.state.stock[slot].fullness>13);
    add("refuge,"+std::to_string(slot),"ok");
    assert(tank.refuge[0].resident.design==1 && tank.sane(cityCount+1,tank.album));
    add("erase,0","wait");add("visit,0","wait");
    add("return,0","ok");
    const int parent=play::occupied(tank,0);
    assert(parent>=0);
    Tank family;
    add("draw,42,8080c801ff01","invalid");
    add("draw,42,80808801ff01","ok");
    assert(tank.album.drawings[1].scaleIndex()==1);
    add("draw,43,80808001ff08","invalid");
    assert(play::apply(family,"draw,41,80809001ff06")==std::string_view("ok"));
    const int guest=play::occupied(family,0);
    assert(guest>=0);
    const auto id=family.eco.genes[guest].id;
    family.state.stock[guest].growth=80;family.state.stock[0].growth=80;
    family.care.fish[guest].settling=0;
    family.advance(1,c);
    assert(family.count(Life::Egg)==1 && family.eco.genes[7].father==id);
}
void image(const fs::path& path,const Tank& tank,const Climate& c,const NetworkView& net,const UI& ui,int sample,bool front=false) {
    std::array<uint16_t,240*240+2> p{};
    p.front()=0x1357;p.back()=0x2468;frame(p.data()+1,tank,c,net,ui,sample);
    assert(p.front()==0x1357 && p.back()==0x2468);
    std::ofstream f(path,std::ios::binary);f<<"P6\n240 240\n255\n";
    for(unsigned i=1;i+1<p.size();++i) {
        const int x=(i-1)%240,y=(i-1)/240;
        const int dx=2*x-239,dy=2*y-239;
        const int v=ui.controls.round && dx*dx+dy*dy>240*240 ? 0 : p[front?1+(239-y)*240+x:i];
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
    auto tap=[&](Page page,uint32_t t) {
        assert(press(page,true,t)==Control::None && press(page,true,t+31)==Control::None);
        assert(press(page,false,t+80)==Control::None);
        return press(page,false,t+111);
    };
    for(Page page:{Page::Tank,Page::Menu,Page::Habitat,Page::Prism,Page::Setup}) {
        assert(tap(page,1)==Control::None);
        const bool cycle=page==Page::Menu || page==Page::Habitat || page==Page::Prism;
        assert(press(page,false,462)==(cycle?Control::Next:Control::Primary));
        assert(tap(page,500)==Control::None);
        const auto pair=page==Page::Tank?Control::Menu:page==Page::Setup?Control::Back:Control::Primary;
        assert(tap(page,680)==(cycle?Control::None:pair));
        if(cycle) assert(press(page,false,1141)==pair);
        assert(press(page,false,1200)==Control::None);
        assert(tap(page,1250)==Control::None);
        for(auto t:{1450,1480,2250,4449,4450}) assert(press(page,true,t)==Control::None);
        assert(press(page,false,4451)==Control::None);
        assert(press(page,false,4481)==Control::Restart);
        assert(press(page,false,4840)==Control::None);
        if(cycle) {
            assert(tap(page,5000)==Control::None && tap(page,5150)==Control::None);
            assert(tap(page,5300)==Control::Back && press(page,false,5900)==Control::None);
        }
    }

    ControlMode touch;touch.touch=true;touch.round=true;
    assert(keys.pointer(Page::Tank,touch,true,CareButton.round.x+4,CareButton.round.y+4,0).action==Control::Menu);
    assert(keys.pointer(Page::Menu,touch,false,0,0,0,false).action==Control::None);
    assert(keys.pointer(Page::Menu,touch,true,100,75,0).action==Control::None);
    keys.pointer(Page::Menu,touch,false,0,0,0);
    assert(keys.pointer(Page::Menu,touch,true,100,190,0).row==4);
    keys.pointer(Page::Menu,touch,false,0,0,4);
    auto select=keys.pointer(Page::Menu,touch,true,100,75,4);
    assert(select.action==Control::Primary && select.row==4);
}
void checkPrismView() {
    Calibration editor;
    editor.begin({});
    assert(editor.draft.reflected() && editor.draft.size()==216);
    editor.adjust(-1,false);
    assert(editor.draft.mode==PrismView::Off && editor.confirm());
    editor.begin({});
    editor.adjust(1,false);
    assert(editor.draft.mode==PrismView::Direct && !editor.confirm());
    for(int i=0;i<50;++i) editor.adjust(-1,false);
    assert(editor.draft.size()==200 && !editor.confirm());
    for(int i=0;i<50;++i) editor.adjust(-1,false);
    assert(editor.draft.dx==-20 && !editor.confirm());
    for(int i=0;i<50;++i) editor.adjust(1,false);
    assert(editor.draft.dy==20 && editor.confirm() && editor.draft.valid());
    editor.begin(editor.draft);
    assert(!editor.confirm());
    for(int i=0;i<20;++i) editor.adjust(1,false);
    assert(editor.draft.size()==240 && editor.draft.valid() && editor.confirm());
    assert((!PrismView{9,12,0,0}.valid() && !PrismView{1,21,0,0}.valid() && !PrismView{1,12,13,0}.valid()));

    ReefControls keys;
    ControlMode touch;touch.touch=true;
    const PrismView shifted{PrismView::Reflected,20,-12,17};
    auto tap=[&](Page page,HitBox box,int selected=0) {
        keys.pointer(page,touch,false,0,0,selected,true,shifted);
        const int x=box.x+box.w/2+shifted.dx,y=box.y+box.h/2+shifted.dy;
        return keys.pointer(page,touch,true,x,reef::H-1-y,selected,true,shifted);
    };
    assert(tap(Page::Tank,tankButton(FeedButton,20)).action==Control::Primary);
    assert(tap(Page::Tank,tankButton(CareButton,20)).action==Control::Menu);
    assert(tap(Page::Menu,MenuMore).row==5);
    assert(tap(Page::Menu,MenuBack).action==Control::Back);
    assert(tap(Page::Habitat,MenuBack,25).action==Control::Back);
    assert(tap(Page::Prism,PrismBack).action==Control::Back);
    assert(tap(Page::Menu,menuItem(2,touch),5).row==7);
    assert(menuAction(7,touch)==toySwitchAction && menuAction(8,touch)==7);
    assert(tap(Page::Menu,MenuMore,5).row==10 && tap(Page::Menu,MenuMore,10).row==0);
    assert(tap(Page::Play,ReturnButton).action==Control::Back);
    assert(tap(Page::Prism,PrismMinus).action==Control::Next);
    assert(tap(Page::Prism,PrismPlus).action==Control::Previous);
    assert(tap(Page::Prism,PrismConfirm).action==Control::Primary);
    assert(tap(Page::Climate,ReturnButton).action==Control::Back);
    int x=0,y=0;assert(!shifted.touch(x,y));
    UI ui;ui.controls.round=true;ui.prismView=shifted;
    assert(ui.view().mode==PrismView::Off && menuCount(ui.controls)==14 && menuAction(10,ui.controls)==11 &&
           menuAction(11,ui.controls)==skinAction && menuAction(12,ui.controls)==autoDanceAction && menuAction(13,ui.controls)==10);
    ui.controls=controlMode(UpKey|DownKey);
    Tank tank;Climate climate;NetworkView net;
    climate.weather={Sky::Storm,243,true,Wind{12,18,160}};
    tank.advance(.1f,climate);
    std::array<uint16_t,reef::W*reef::H> direct{},reflected{};
    std::array<uint16_t,reef::W*37+2> strip{};
    for(int inset:{0,1,10,12,20}) for(int sign:{-1,0,1}) {
        PrismView view{PrismView::Direct,uint8_t(inset),int8_t(sign*inset),int8_t(-sign*inset)};
        for(auto page:{Page::Tank,Page::Menu,Page::Climate,Page::Setup,Page::Play,Page::Prism}) {
            ui.page=page;ui.row=7;
            ui.prismView=ui.calibration.draft=view;
            ui.calibration.field=Calibration::Size;
            direct.fill(0xabcd);
            frame(direct.data(),tank,climate,net,ui,128);
            ui.prismView.mode=ui.calibration.draft.mode=PrismView::Reflected;
            reflected.fill(0x9876);
            frame(reflected.data(),tank,climate,net,ui,128);
            for(int y=0;y<reef::H;++y) for(int x=0;x<reef::W;++x) {
                const auto pixel=reflected[(reef::H-1-y)*reef::W+x];
                if(page!=Page::Menu) assert(pixel==direct[y*reef::W+x]);
                if(x<view.left() || x>=view.left()+view.size() || y<view.top() || y>=view.top()+view.size())
                    assert(pixel==0 && direct[y*reef::W+x]==0);
            }
            for(int top=0;top<reef::H;top+=37) {
                const int rows=std::min(37,reef::H-top),n=rows*reef::W;
                strip.fill(0xbeef);
                frame(strip.data()+1,tank,climate,net,ui,128,top,rows);
                assert(strip.front()==0xbeef && strip[n+1]==0xbeef);
                assert(std::equal(strip.data()+1,strip.data()+n+1,reflected.data()+top*reef::W));
            }
        }
    }
}
void checkTankAge() {
    char age[20];
    auto check=[&](uint32_t seconds,const char* expected) {
        formatTankAge(age,seconds);
        assert(std::strcmp(age,expected)==0);
    };
    check(0,"00:00:00");check(59,"00:00:59");check(3600,"01:00:00");
    check(86399,"23:59:59");check(86400,"1天");
    check(315360000,"3650天");check(UINT32_MAX,"49710天");
    Tank tank;Climate climate;NetworkView net;UI ui;
    ui.controls=controlMode(UpKey|DownKey);
    climate.weather={Sky::Clear,244,true,Wind{3.05f,8.3f,357}};
    ui.prismView={PrismView::Direct,0,0,0};
    auto visible=[&](int dance=-1){return showTankAge(tank,ui,prismStatus(tank,climate,ui,dance));};
    tank.state.seconds=3;assert(!visible());
    tank.state.seconds=4;assert(visible() && !visible(0));
    ui.notice="音量 5/5";assert(!visible());ui.notice=nullptr;
    tank.care.water10=340;assert(!visible());tank.care.water10=250;
    tank.job.action=Action::Feed;assert(!visible());tank.job={};
    tank.setAuto(false);assert(visible());
    tank.state.seconds=8;assert(!visible());
    std::array<uint16_t,reef::W*reef::H> first{},second{};
    for(auto page:{Page::Tank,Page::Menu}) {
        ui.page=page;
        tank.state.seconds=3;frame(first.data(),tank,climate,net,ui,-1);
        tank.state.seconds=4;frame(second.data(),tank,climate,net,ui,-1);
        int changes=0;
        for(int i=0;i<reef::W*reef::H;++i) if(first[i]!=second[i]) {
            assert(i%reef::W>=145 && i/reef::W>=35 && i/reef::W<54);
            ++changes;
        }
        assert(page==Page::Tank?changes>4:changes==0);
        if(page==Page::Tank) {
            // The two labels have different widths. Verify the timer's complete panel.
            first.fill(0);
            Art expected(first.data());
            prismReadings(expected,0,"缸温 25.0°C","00:00:04",prism::white);
            const int left=reef::W-11-Art::textWidth("00:00:04");
            for(int y=35;y<54;++y) for(int x=left;x<reef::W-5;++x)
                assert(first[y*reef::W+x]==second[y*reef::W+x]);
        }
    }
}
void checkPrismReadings() {
    Tank tank;Climate climate;NetworkView net;UI ui;
    ui.controls=controlMode(UpKey|DownKey);
    climate.weather={Sky::Clear,240,true};
    auto status=[&](int pose=-1){return std::string_view(prismStatus(tank,climate,ui,pose));};
    assert(status()=="自动照料" && status(10)=="随乐起舞");
    tank.setAuto(false);assert(status()=="手动照料");
    tank.care.water10=340;assert(status(10)=="缸温偏高");
    tank.care.water10=250;
    for(int k=1;k<int(Action::Total);++k) {
        tank.job.action=Action(k);
        assert(status(10)==actionName(Action(k)) && Art::textWidth(status())<=84);
    }
    tank.job={};tank.setAuto(true);
    for(auto text:{"音量 5/5","玩具 · 小黄鸭","返回失败","稍后再喂","画面已调整","存档不可用"})
        assert(Art::textWidth(text)<=84);
    std::array<uint16_t,reef::W*reef::H> base{},changed{};
    for(int inset:{0,12,20}) {
        ui.prismView={PrismView::Direct,uint8_t(inset),0,0};
        ui.controls=controlMode(UpKey|DownKey);ui.notice=nullptr;
        frame(base.data(),tank,climate,net,ui,-1);
        // Outdoor weather shares only the sky row. It must not replace the
        // tank reading or shift any other pixels, even in a smaller aperture.
        Climate outside=climate;
        outside.weather.temperature10=-5;
        frame(changed.data(),tank,outside,net,ui,-1);
        const int x0=inset+10+Art::textWidth("珠海  晴 ");
        int different=0;
        for(int i=0;i<reef::W*reef::H;++i) if(base[i]!=changed[i]) {
            assert(i/reef::W>=inset+5 && i/reef::W<inset+26);
            assert(i%reef::W>=x0 && i%reef::W<x0+44);
            ++different;
        }
        assert(different>20);
        // A change of physical button layout must not draw any key legend.
        ui.controls=controlMode(BackKey|DownKey);
        frame(changed.data(),tank,climate,net,ui,-1);
        assert(changed==base);
        int sand=0;
        for(int x=inset;x<reef::W-inset;++x)
            sand+=base[(reef::H-inset-1)*reef::W+x]!=prism::panel;
        assert(sand>ui.view().size()/2);
        ui.notice="画面已调整";
        frame(changed.data(),tank,climate,net,ui,-1);
        // Transient feedback replaces only the upper right status.
        int delta=0;
        for(int y=0;y<reef::H;++y) for(int x=0;x<reef::W;++x) {
            int i=y*reef::W+x;
            if(changed[i]==base[i]) continue;
            ++delta;
            assert(y>=inset+35 && y<inset+54 && x>=reef::W-inset-95 && x<reef::W-inset-5);
        }
        assert(delta>40);
    }
}
void checkOutdoorReading() {
    Tank tank; Climate climate;
    std::array<uint16_t,reef::W*32> expected{},actual{};
    Art a(actual.data(),0,32),b(expected.data(),0,32);
    climate.sensors.temperature10=312;
    auto check=[&](int margin,int x,const char* reading) {
        atmosphere(a,climate,"上海",tank,margin,true);
        atmosphere(b,climate,"上海",tank,margin,false);
        if(reading) {
            b.rect(x-3,5,Art::textWidth(reading)+4,21,prism::panel);
            b.text(x,7,reading,prism::white);
        }
        assert(actual==expected);
    };
    check(0,0,nullptr);
    climate.weather={Sky::Rain,173,true,Wind{3,5,270}};
    check(0,58,"17.3°C");
    check(12,70,"17.3°");
    check(20,121,"17.3°C");
    climate.weather={Sky::Rain,-5,true};
    check(0,58,"-0.5°C");
}
void checkStripRendering() {
    Tank tank;Climate climate;NetworkView net;UI ui;
    climate.weather={Sky::Storm,236,true,Wind{12,18,160}};
    tank.feed();tank.advance(.1f,climate);
    std::array<uint16_t,reef::W*reef::H> whole{};
    std::array<uint16_t,reef::W*37+2> strip{};
    for(auto page:{Page::Tank,Page::Menu,Page::Climate,Page::Setup,Page::Play}) {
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
    if(argc==2 && std::string_view(argv[1])=="--sync-only") {checkFloatingWords();checkPlay();checkSoundInteractions();return 0;}
    checkBoardControls();checkStripRendering();checkPrismView();checkTankAge();checkPrismReadings();checkOutdoorReading();
    if(argc==2 && std::string_view(argv[1])=="--board-smoke") return 0;
    assert(argc==3 || argc==4);
    const int layout=std::stoi(argv[2]);
    assert(layout>=0 && layout<=63);
    fs::path out=argv[1];fs::create_directories(out);
    // Match the host-rendered fish atlas byte for byte against the ESP image.
    std::ofstream(out/"atlas.bin",std::ios::binary).write(reinterpret_cast<const char*>(plates::fishPixels),
                                                        sizeof(plates::fishPixels));
    checkToySwitch();checkDepthLayers();checkFlakePixels();checkWindAndLight();checkSoundInteractions();checkRhythm();checkKeys();checkWeather();checkEcology();checkEcosystem();checkCleaning();checkPlay();checkFloatingWords();checkPrismPalette();checkPerformers();
    Tank t;Climate c;NetworkView net;UI ui;ui.controls=controlMode(layout);
    c.weather={Sky::Clear,223,true};
    image(out/"aquarium.ppm",t,c,net,ui,-1);
    {
        Tank sample=t;
        assert(sample.admit(mantaKind) && sample.admit(jellyKind));
        sample.eco.setNeon(true);
        sample.restorePositions();
        sample.motion[6]={134,76,-1};sample.motion[7]={73,102,1};
        sample.state.stock[6].growth=80;sample.state.stock[7].growth=60;
        image(out/"neon.ppm",sample,c,net,ui,-1);
        image(out/"neon-stage.ppm",sample,c,net,ui,174);
        if(!ui.controls.round) for(int margin:{0,12}) {
            UI lens=ui;lens.prismView={PrismView::Reflected,uint8_t(margin),0,0};
            image(out/(margin?"neon-216.ppm":"neon-240.ppm"),sample,c,net,lens,289,true);
        }
    }
    if(!ui.controls.round) {
        UI preview=ui;
        preview.calibration.begin({});
        preview.prismView=preview.calibration.draft;
        image(out/"prism-lcd.ppm",t,c,net,preview,-1);
        image(out/"prism-front.ppm",t,c,net,preview,-1,true);
        image(out/"prism-band.ppm",t,c,net,preview,174,true);
        Tank manual=t;manual.setAuto(false);
        image(out/"prism-manual.ppm",manual,c,net,preview,-1,true);
        manual.care.water10=340;
        image(out/"prism-alert.ppm",manual,c,net,preview,-1,true);
        preview.page=Page::Menu;preview.row=7;
        image(out/"prism-menu.ppm",t,c,net,preview,-1,true);
        preview.page=Page::Prism;
        image(out/"prism-direction.ppm",t,c,net,preview,-1,true);
        preview.calibration.field=Calibration::Size;
        image(out/"prism-size.ppm",t,c,net,preview,-1,true);
    }
    {
        UI panel=ui;
        if(!panel.controls.round) panel.prismView={PrismView::Reflected,12,0,0};
        panel.page=Page::Play;
        NetworkView local=net;
        // The screen reserves 25 x 25 modules with a four-module quiet zone.
        // Exercise the longest host and ensure a new code changes the symbol.
        auto& invite=local.play;
        strcpy(invite.address,"192.168.100.100:8080");
        strcpy(invite.pin,"000073");
        assert(invite.encode() && invite.qr[0]==25);
        const auto previous=invite;
        strcpy(invite.pin,"12345");
        assert(!invite.encode() && !invite.qr[0]);
        strcpy(invite.pin,"12345a");
        assert(!invite.encode() && !invite.qr[0]);
        strcpy(invite.pin,"314159");
        assert(invite.encode() && invite.qr[0]==25);
        assert(std::memcmp(invite.qr,previous.qr,sizeof(invite.qr))!=0);
        image(out/"lan-invite.ppm",t,c,local,panel,-1,panel.view().reflected());
        panel.page=Page::Menu;panel.row=panel.controls.round?8:9;
        image(out/"lan-menu.ppm",t,c,local,panel,-1,panel.view().reflected());
        {
            UI menu=panel;menu.row=menuCount(menu.controls)-2;menu.micReady=true;
            Tank band;
            image(out/"dance-on.ppm",band,c,net,menu,-1,menu.view().reflected());
            band.setAutoDance(false);
            image(out/"dance-off.ppm",band,c,net,menu,-1,menu.view().reflected());
            menu.page=Page::Climate;
            image(out/"dance-status.ppm",band,c,net,menu,-1,menu.view().reflected());
        }
        {
            Tank garden;
            assert(garden.fishGroup(2));
            garden.care.found=3;
            assert(garden.gardenEdit(0,9,{110,190})==std::string_view("ok"));
            assert(garden.gardenEdit(0,4,{87,199})==std::string_view("ok"));
            garden.growth(3)=78;garden.growth(4)=63;garden.lagoon.garden.flowers|=8;
            for(int i=0;i<150;++i) garden.advance(.04f,c);
            UI habitat=panel;habitat.page=Page::Tank;
            image(out/"ecology.ppm",garden,c,net,habitat,-1,habitat.view().reflected());
            habitat.page=Page::Habitat;
            for(int row=0;row<habitatCount;row+=pageRows(habitat.controls)) {
                habitat.row=row;
                image(out/("habitat-"+std::to_string(row)+".ppm"),garden,c,net,habitat,-1,habitat.view().reflected());
            }
            for(int row:{28,30,mantaRow,jellyRow}) {
                UI dialog=habitat;
                dialog.row=dialog.confirmRow=row;dialog.outgoingId=65535;
                dialog.selectedRoster=garden.roster;dialog.pickingPicture=row==30;
                image(out/("confirm-swap-"+std::to_string(row)+".ppm"),garden,c,net,dialog,-1,dialog.view().reflected());
            }
            habitat.row=3;habitat.confirmHunt=true;
            image(out/"natural-confirm.ppm",garden,c,net,habitat,-1,habitat.view().reflected());
        }
        panel.page=Page::Tank;
        Tank visitor;
        assert(std::string_view(play::apply(visitor,
            "draw,e5b08fe6b5aae88ab1,4678801841001d7e0014b8004689006fb5009abf00c8ad00ed8100d45f00af4400823f005e5300467800be6886be6d06bf69877460816a8001719701"))=="ok");
        image(out/"drawing-fish.ppm",visitor,c,net,panel,-1,panel.view().reflected());
        assert(std::string_view(play::apply(visitor,
            "handword,035,002086802006404086ffc006"))=="ok");
        assert(std::string_view(play::apply(visitor,
            "handword,535,001082ff100240408280f002c04082"))=="ok");
        image(out/"handwriting.ppm",visitor,c,net,panel,-1,panel.view().reflected());
        Tank cleaning;cleaning.setAuto(false);
        cleaning.eco.plants[1].cells[1]=10;cleaning.eco.plants[1].cells[5]=8;
        cleaning.eco.plants[1].cells[9]=11;cleaning.care.bed[1].film=29;cleaning.restorePositions();
        for(int x:{85,120,148})cleaning.addDirt(x,5);
        cleaning.deposits.shed(cleaning.care,173);cleaning.deposits.shed(cleaning.care,204);
        int frameNo=0;
        for(auto a:{Action::Wipe,Action::Vacuum,Action::Leaves}) {
            assert(cleaning.start(a,a==Action::Leaves?2:1));
            while(cleaning.job.action!=Action::Idle) {
                char file[28];std::snprintf(file,sizeof(file),"maintenance-%03d.ppm",frameNo++);
                image(out/file,cleaning,c,net,panel,-1,panel.view().reflected());
                cleaning.advance(.125f,c);
            }
        }
        assert(!cleaning.care.bed[1].film && !cleaning.state.waste && !cleaning.care.bed[2].leaves);
        Tank garden;
        garden.eco.places[3]={104,174};garden.care.bed[1]={82,25,4,2};
        garden.eco.plants[1].sync(25);garden.eco.plants[1].shoots=4;garden.restorePositions();
        for(int i=0;i<4;++i) {
            garden.eco.theme=i;
            image(out/("theme-"+std::to_string(i)+".ppm"),garden,c,net,panel,-1,panel.view().reflected());
        }
        Climate night=c;night.weather.sky=Sky::Clear;night.weather.day=false;night.sensors.lux=1;
        for(int i=0;i<40;++i) garden.advance(.25f,night);
        image(out/"night.ppm",garden,night,net,panel,-1,panel.view().reflected());
        std::ofstream flow(out/"flow.pcm",std::ios::binary);
        for(auto sound:{Sound::Current,Sound::Pearls,Sound::Outflow}) {
            Soundscape synth;synth.play(sound);int16_t block[160];
            int peak=0;
            for(int i=0;i<110;++i) {
                synth.render(block,160);
                for(auto x:block)peak=std::max(peak,std::abs(int(x)));
                flow.write(reinterpret_cast<char*>(block),sizeof(block));
            }
            assert(peak>0 && peak<32767);
        }
        std::ofstream audio(out/"care.pcm",std::ios::binary);
        for(int k=1;k<int(Action::Total);++k) {
            Tank sample;sample.setAuto(false);
            sample.care.bed[1]={88,44,22,4};sample.eco.plants[1].sync(44);sample.state.waste=22;
            auto a=Action(k);
            Climate indoors=c;
            if(a==Action::Light) {sample.setAuto(true);indoors.sensors.lux=3;}
            if(a==Action::Rescue) sample.state.stock={};
            if(a==Action::Nursery) sample.state.stock[0].growth=8;
            if(a==Action::Heat) sample.care.water10=180;
            if(a==Action::Cool) sample.care.water10=320;
            if(a==Action::Refill) sample.care.level=76;
            sample.care.clog=75;sample.care.dissolved=45;sample.restorePositions();
            assert(sample.start(a,1));
            for(int i=0;i<12;++i) sample.advance(.25f,indoors);
            image(out/("care-"+std::to_string(k)+".ppm"),sample,indoors,net,panel,-1,panel.view().reflected());
            Soundscape synth;synth.play(soundFor(a));
            int16_t buf[160];
            for(int i=0;i<55;++i) {synth.render(buf,160);audio.write(reinterpret_cast<char*>(buf),sizeof(buf));}
        }
    }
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
    // 25 fps preserves stick rebound and finger changes in the preview.
    constexpr int framesWithMusic=192,framesPerSecond=25;
    for(int i=0;i<255;++i) {
        t.advance(1.f/framesPerSecond,c);
        char name[32];snprintf(name,sizeof(name),"band-%03d.ppm",i);
        for(int block=0;block<100/framesPerSecond;++block) {
            if(i<framesWithMusic) {music.read(reinterpret_cast<char*>(pcm.data()),sizeof(pcm));assert(music.good());}
            else pcm.fill(0);
            rhythm.listen(pcm.data());
        }
        if(i<framesWithMusic && dancingFrames) assert(rhythm.pose()>=0);
        if(i>=240) assert(rhythm.pose()<0);
        if(i<framesWithMusic && rhythm.pose()>=0) ++dancingFrames;
        image(out/name,t,c,net,ui,rhythm.pose());
    }
    assert(dancingFrames>=120);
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
        ui.page=pair.second;
        if(ui.page==Page::Setup) {
            net.setup=true;strcpy(net.password,"0123456789");
            auto& qr=net.setupQr;
            assert(qr.encode("4294967295"));
            const auto previous=qr;
            assert(!qr.encode("01234") && !qr.data[0]);
            assert(!qr.encode("012345678x") && !qr.data[0]);
            assert(qr.encode(net.password) && qr.data[0]==29);
            assert(std::memcmp(previous.data,qr.data,sizeof(qr.data))!=0);
            uint8_t expected[sizeof(qr.data)],scratch[sizeof(qr.data)];
            assert(qrcodegen_encodeText("WIFI:T:WPA;S:ReefBand;P:0123456789;;",scratch,expected,
                                        qrcodegen_Ecc_MEDIUM,3,3,qrcodegen_Mask_AUTO,true));
            assert(std::memcmp(expected,qr.data,sizeof(expected))==0);
        }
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
    std::cout<<"Passed 2x24h stress, 72h ecology, targeted cleaning, LAN actions, art restore, weather, sensors, keys, saves, audio, dance and native frames.\n";
}
