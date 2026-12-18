// SPDX-License-Identifier: MIT
// Replays the actual steering loop at LCD and browser cadences.
#include "screen.hpp"
#include <cassert>
#include <cstdio>
#include <random>
using namespace band;

static Tank pair(bool headOn) {
    Tank t;
    t.setAuto(false);
    t.state.stock={};
    for(int i:{0,3}) {
        t.state.stock[i]=Tank::fry();
        t.eco.genes[i].temper=uint8_t(Temper::School);
    }
    t.motion[0]=headOn?Swimmer{85,75,1}:Swimmer{108,67,1};
    t.motion[3]=headOn?Swimmer{148,75,-1}:Swimmer{127,83,-1};
    return t;
}

static void encounters(int hz) {
    for(bool headOn:{true,false}) {
        auto t=pair(headOn);
        bool crossed=false;
        for(int k=0;k<hz*3;++k) {
            t.advance(1.f/hz,{});
            const auto& a=t.motion[0];
            const auto& b=t.motion[3];
            assert(a.direction==1 && b.direction==-1 && a.turn==1 && b.turn==-1);
            assert(a.visualVX>0 && b.visualVX<0);
            if(std::abs(a.visualX()-b.visualX())<3) {
                assert(std::abs(a.visualY()-b.visualY())>15);
                crossed=true;
            }
        }
        assert(crossed);
    }
}

static void school(int hz,int mode) {
    Tank t;t.setAuto(false);
    if(mode) for(int i=0;i<8;++i) {
        t.state.stock[i]=Tank::fry();
        t.eco.genes[i].temper=uint8_t(Temper::School);
        if(mode==2) t.motion[i]={120,119,i%2?1.f:-1.f};
    }
    float since[8]={};
    int changes=0,flashes=0;
    float elapsed=0;
    for(int k=0;elapsed<120;++k) {
        const auto previous=t.motion;
        const float times[]={.016f,.025f,.033f,.080f,.041f,.016f,.112f};
        const float dt=hz?1.f/hz:times[k%7];
        elapsed+=dt;
        t.advance(dt,{});
        for(int i=0;i<8;++i) if(t.state.stock[i].life==Life::Fish) {
            const auto& a=t.motion[i];
            const auto& b=previous[i];
            assert(a.visualX()>=Swimmer::leftWall && a.visualX()<=Swimmer::rightWall);
            // Every rendered delta must agree with the velocity sent to LAN.
            assert(std::abs(a.visualX()-b.visualX()-a.visualVX*dt)<.00004f);
            assert(std::abs(a.visualY()-b.visualY()-a.visualVY*dt)<.00004f);
            if(t.activity[i]==Activity::Swim && a.cruiseTime>1 &&
               std::abs(b.visualVX)<30 && std::abs(b.visualVY)<30) {
                assert(std::abs(a.visualVX-b.visualVX)<180*dt);
                assert(std::abs(a.visualVY-b.visualVY)<180*dt);
            }
            assert(std::abs(a.turn-b.turn)<=5*dt);
            assert(a.finPhase>=0 && a.finPhase<6.284f);
            if((a.turn>=0)!=(b.turn>=0)) {
                if(since[i]>0 && elapsed-since[i]<.50f) ++flashes;
                ++changes;since[i]=elapsed;
            }
        }
    }
    std::printf("school hz=%d mode=%d turns=%d rapid=%d\n",hz,mode,changes,flashes);
    assert(changes>1 && !flashes);
}

static void walls(int hz) {
    for(float heading:{-1.f,1.f}) {
        Tank t=pair(false);t.state.stock[3]={};
        auto& m=t.motion[0];
        m={120+heading*86,75,heading};
        float previous=0;
        int turns=0;
        for(int k=0;k<4*hz;k++) {
            const float sign=m.turn;
            t.advance(1.f/hz,{});
            if((sign>=0)!=(m.turn>=0)) ++turns;
            const auto box=fishOutline(t.state.stock[0],t.eco.genes[0],m,nullptr);
            const auto x=positionNearWall(m.visualX(),m.visualX(),1.f,1-box.minX,238-box.maxX);
            if(k) assert(std::abs(x-previous)<40.f/hz);
            previous=x;
        }
        assert(turns==1 && m.turn==-heading);
    }
}

static void feeding(int hz) {
    for(int x:{0,45,46,120,194,195,239}) {
        Tank t;t.setAuto(false);
        for(int j=0;j<3;j++) t.state.stock[j].growth=uint8_t(15+j*38);
        assert(t.feed(x));
        assert(t.food[0].x==std::clamp(x,18,222));
        for(int j=0;j<3;j++) {
            assert(t.food[j].active && t.food[j].x>=18 && t.food[j].x<=222);
            for(int p=0;p<j;p++) assert(std::abs(t.food[p].x-t.food[j].x)>=28);
        }
        for(int k=0;k<10*hz;k++) t.advance(1.f/hz,{});
        if(t.eco.meals!=3) std::fprintf(stderr,"meal miss hz=%d x=%d meals=%u\n",hz,x,unsigned(t.eco.meals));
        assert(t.eco.meals==3);
    }
}

// Interrupt turns with food, hunting, changes in current, toys and taps.
static void interrupted() {
    int frames=0,turns=0,meals=0,catches=0,escapes=0;
    float shortest=100;
    for(unsigned seed=0;seed<32;++seed) {
        std::mt19937 gen(332+seed);
        Tank t;Climate c;t.fishGroup(3);
        // Cover different three-minute windows and leave time for hungry fish
        // to make a decision before the first meal in half of the runs.
        t.lagoon.shoal.clock=seed*517;
        if(seed%2)t.setAuto(false);
        for(int i=0;i<8;++i) {
            t.state.stock[i]=Tank::fry();
            t.state.stock[i].fullness=31+gen()%21;
            t.state.stock[i].growth=gen()%101;
            t.eco.genes[i].temper=seed%5?gen()%4:0;
            t.motion[i]={24.f+float(gen()%193),48.f+float(gen()%130),gen()%2?1.f:-1.f};
        }
        t.state.stock[0].growth=90;
        float since[8]={},now=0;
        int previous=-1;
        while(now<900) {
            const int second=int(now);
            if(second!=previous) {
                previous=second;
                if(second%91==6 && (!(seed%2) || second>=450)) t.feed(gen()%240);
                if(second%37==13) t.splash(gen()%240);
                if(second%25==0) c.weather.wind={float(gen()%18),18,int(gen()%360)};
                if(second%8==0) t.toySpeed=gen()%2?38:-38;
            }
            const float dt=(gen()%45+16)*.001f;
            const auto before=t.motion;
            now+=dt;t.advance(dt,c);++frames;
            for(int i=0;i<8;++i) {
                const auto& m=t.motion[i];
                assert(std::isfinite(m.visualX()) && std::isfinite(m.visualY()));
                assert(m.widthScale()>=.3999f && m.widthScale()<=1.0001f);
                if((m.turn<0)!=(before[i].turn<0)) {
                    if(since[i]>0) shortest=std::min(shortest,now-since[i]);
                    ++turns;since[i]=now;
                }
            }
        }
        catches+=t.lagoon.shoal.caught;escapes+=t.lagoon.shoal.escaped;meals+=t.eco.meals;
    }
    std::printf("Interrupted turns: frames=%d turns=%d minGap=%.4f meals=%d catches=%d escapes=%d\n",
                frames,turns,shortest,meals,catches,escapes);
    assert(turns>0 && shortest>=.5f && meals>0 && catches>0 && escapes>0);
}

// Check the small background shoal independently of the resident swimmers.
// Cross a visual clock wrap, approach food, scatter at a tap and re-form.
static void minnows(int hz,int count) {
    Tank t;t.setAuto(false);t.state.stock={};t.fishGroup(1);
    auto& s=t.lagoon.shoal;
    s.seed(count-8);
    t.elapsed=Tank::animationPeriod-4.f;
    std::mt19937 gen(327);
    int cruise=0,locked=0,staggered=0,close=0,turns=0;
    float now=0,previousTurn[12]{};
    auto tick=[&](bool quiet) {
        const float dt=hz?1.f/hz:(gen()%45+16)*.001f;
        const auto old=t.school;
        t.advance(dt,{});now+=dt;
        bool same=true,mixed=false;
        for(int i=0;i<count;++i) {
            const auto& p=t.school[i];
            assert(p.x>=14 && p.x<=226 && p.y>=42+t.water.surfaceDrop && p.y<=194);
            assert(p.phase>=0 && p.phase<6.284f && std::abs(p.turn())<=1.00001f);
            if(!old[i].x) continue;
            const float dx=p.x-old[i].x,dy=p.y-old[i].y;
            assert(std::abs(p.x-std::clamp(old[i].x+p.vx*dt,14.f,226.f))<.00002f);
            assert(std::abs(p.y-std::clamp(old[i].y+p.vy*dt,42.f+t.water.surfaceDrop,194.f))<.00002f);
            if(quiet) assert(dx*dx+dy*dy<=38*38*dt*dt+.001f);
            assert(std::abs(p.turn()-old[i].turn())<=9*dt+.001f);
            float advance=p.phase-old[i].phase;
            if(advance<0) advance+=6.2831853f;
            assert(std::abs(advance-p.beat()*dt)<.0001f);
            if((p.turn()<0)!=(old[i].turn()<0)) {
                if(previousTurn[i]) assert(now-previousTurn[i]>.46f);
                previousTurn[i]=now;++turns;
            }
            if(!quiet) continue;
            same&=std::abs(dx-(t.school[0].x-old[0].x))<.001f;
            mixed|=p.turn()*t.school[0].turn()<0;
            for(int j=0;j<i;++j)
                close+=std::abs(p.x-t.school[j].x)<9 && std::abs(p.y-t.school[j].y)<4;
        }
        if(quiet && old[0].x) {++cruise;locked+=same;staggered+=mixed;}
    };
    while(now<24) tick(true);
    std::printf("minnows hz=%d n=%d cruise=%d locked=%d mixed=%d close=%d\n",
                hz,count,cruise,locked,staggered,close);
    assert(!locked && staggered>cruise/10 && close<cruise/20 && turns>=count);
    assert(t.feedGroup() && !t.feedGroup());
    while(now<30) tick(false);
    assert(!t.crumbs.active && s.energy==93 && s.meal && !t.feedGroup());
    auto extent=[&] {
        float lo=240,hi=0;
        for(int i=0;i<count;++i) {lo=std::min(lo,t.school[i].x);hi=std::max(hi,t.school[i].x);}
        return hi-lo;
    };
    const float width=extent();
    t.splash(int((t.school[0].x+t.school[1].x)/2));
    while(now<31.1f) tick(false);
    const float burst=extent();
    while(now<39) tick(false);
    assert(burst>width+12 && extent()<burst && s.fish()==count);
}

static void nursery() {
    Tank t;t.setAuto(false);t.fishGroup(1);
    auto& s=t.lagoon.shoal;
    s.age[8]=10;
    t.advance(.02f,{});
    assert(!t.school[8].x);
    s.age[8]=11;t.advance(.02f,{});
    assert(std::abs(t.school[8].x-t.eco.places[3].x)<5 && t.school[8].y>185);
    t.fishGroup(0);
    const auto saved=t.school[8];
    t.advance(.2f,{});
    assert(saved.phase==t.school[8].phase && saved.x==t.school[8].x);
    t.fishGroup(1);t.advance(.02f,{});
    assert(t.school[8].phase!=saved.phase);
    t.water.drop=t.water.surfaceDrop=48;
    t.school[8].y=90;t.school[8].vy=-13;
    t.moveSchool(.03f);
    assert(t.school[8].y>=90);
    // Four nonconsecutive slots must emerge from four separate eggs, even
    // after moving the cave to a raised rock shelf.
    s.age={};t.school={};t.eco.places[3]={155,172};
    for(int k:{0,4,8,11})s.age[k]=11;
    t.moveSchool(.02f);
    int column=0;
    for(int k:{0,4,8,11}) {
        assert(std::abs(t.school[k].x-(149+4*column++))<.5f);
        assert(std::abs(t.school[k].y-167)<.5f);
    }
}

// Compare the mouths after projection, including the shorter, rounded
// clownfish heads. Slot identity must never decide the reach of a fish.
static void mouthShapes() {
    for(int kind:{2,6}) {
        assert(mouthProfiles[kind].reach+1<mouthProfiles[4].reach);
        assert(mouthProfiles[kind].fullness>.9f);
        assert(mouthProfiles[kind].curve>0 && mouthProfiles[4].curve<0);
    }
    Tank t;
    for(int k=0;k<speciesCount;++k) for(int tier=0;tier<4;++tier) for(float direction:{-1.f,1.f}) {
        t.eco.genes[0].shape=k;
        auto& f=t.state.stock[0];f.growth=25*tier;
        Swimmer m{120,120,direction};
        const auto lip=t.lipAt(0,m);
        assert(std::abs(t.mouthReach(0)-direction*lip.dx)<.001f);
        assert(std::abs(lip.dy-mouthProfiles[k].height*Snout::width(f.growth,k)/54)<.001f);
        for(float turn:{-1.f,-.7f,0.f,.7f,1.f}) {
            m.turn=turn;m.pitch=.17f;
            const auto contact=t.lipAt(0,m);
            Swimmer opposite=m;opposite.turn=-turn;opposite.direction=-direction;
            const auto mirror=t.lipAt(0,opposite);
            assert(std::abs(contact.dx+mirror.dx)<.001f && std::abs(contact.dy-mirror.dy)<.001f);
        }
    }
    std::puts("PASS mouth reach and mirrored contact across 10 species and 4 sizes");
}

// Exercise the native images and column interpolation, including zero yaw,
// fractional anchors, deep dives, and the seams between LCD strips.
static void volume() {
    static_assert(std::size(plates::fishPoses)==8*4*plates::fishViews);
    static_assert(std::size(growthWidths)==speciesCount);
    std::array<Color,240*240> full{},strips{};
    int samples=0;
    for(int k=0;k<8;++k) for(int tier=0;tier<4;++tier) {
        Gene gene;gene.shape=k;
        auto fish=Tank::fry();fish.growth=25*tier;
        for(int j=0;j<plates::fishViews;++j) {
            const auto& view=plates::fishPoses[(4*k+tier)*plates::fishViews+j];
            assert(view.width==growthWidths[k][tier] && view.width==Snout::width(fish.growth,k));
            assert(Snout::width(fish.growth+24,k)==view.width);
            const auto lip=Snout::at(Swimmer{},view.width,k);
            assert(std::abs(lip.dx-view.width*mouthProfiles[k].reach/54.f)<.001f);
            assert(std::abs(lip.dy-view.width*mouthProfiles[k].height/54.f)<.001f);
            assert(view.column+view.width<=std::size(plates::fishColumns));
            assert(view.offset+view.bytes<=std::size(plates::fishPixels));
            FishReader forward(view,1),reverse(view,-1);
            std::array<FishColumn,50> columns{};
            for(int x=0;x<view.width;++x) {
                auto column=columns[x]=forward.read(x,1);
                assert(!column.end || (column.top<column.end && column.end<=view.height));
            }
            assert(forward.cursor==reverse.cursor);
            for(int x=view.width-1;x>=0;--x) {
                const auto column=reverse.read(x,-1);
                assert(column.data==columns[x].data && column.end==columns[x].end && column.top==columns[x].top);
            }
            assert(reverse.cursor==plates::fishPixels+view.offset+(view.mirrored?view.bytes:0));
            assert(view.mirrored==(j==0));
            if(view.mirrored) {
                const auto& side=plates::fishPoses[(4*k+tier+1)*plates::fishViews-1];
                assert(side.offset==view.offset && side.column==view.column && side.bytes==view.bytes);
                FishReader plain(side,1);
                for(int x=0;x<view.width;++x) {
                    const auto col=plain.read(x,1);
                    for(int y=0;y<view.height;++y)assert(col.at(y)==columns[view.width-1-x].at(y));
                }
            }
        }
        for(float pitch:{-.24f,0.f,.24f}) for(float phase:{.05f,1.57f,3.14f,4.71f}) {
            int front=0;
            for(float turn:{0.f,.12f,-.12f,.35f,-.35f,.63f,-.63f,.92f,-.92f,1.f,-1.f}) {
                Swimmer m;
                m.x=119.35f;m.y=119.76f;m.turn=turn;m.pitch=pitch;m.finPhase=phase;
                const auto box=fishOutline(fish,gene,m,nullptr);
                full.fill(0);strips.fill(0);
                Art a(full.data());animal(a,m,fish,gene);
                for(int y=0;y<240;y+=12) {
                    Art part(strips.data()+y*240,y,12);
                    animal(part,m,fish,gene);
                }
                assert(full==strips);
                int left=240,right=0;
                for(int y=84;y<156;++y) for(int x=88;x<152;++x) if(full[y*240+x]) {
                    assert(x>=m.x+box.minX && x<=m.x+box.maxX);
                    assert(y>=m.y+box.minY && y<=m.y+box.maxY);
                    left=std::min(left,x);right=std::max(right,x);
                }
                const int width=right-left+1;
                assert(width>growthWidths[k][tier]/4);
                if(turn==0) front=width;
                if(std::abs(turn)==1) assert(width>front*1.6f);
                ++samples;
            }
        }
    }
    std::printf("PASS %d native fish orientations, bounds and LCD strips\n",samples);
}

// A sign change in the destination must leave the broadside frame intact.
// At mid-turn the rear is still on the incoming side of the shoulder.
static void turningArc() {
    std::array<Color,240*240> a{},b{};
    for(int k=0;k<8;k++) for(int tier=0;tier<4;tier++) {
        auto f=Tank::fry();f.growth=tier*25;
        Gene g;g.shape=k;
        const auto& view=plates::fishPoses[(k*4+tier)*plates::fishViews];
        Swimmer m{view.width%2?120.f:119.5f,119.5f,1};
        const auto render=[&](auto& pixels,float turn,float target) {
            pixels.fill(0);
            m.turn=turn;m.direction=target;
            Art pen(pixels.data());animal(pen,m,f,g);
        };
        for(float heading:{-1.f,1.f}) {
            render(a,heading,heading);render(b,heading,-heading);
            assert(a==b);
        }
        render(a,0,1);render(b,0,-1);
        float tail=0,middle=0;int tips=0,body=0;
        for(int y=90;y<150;y++) for(int x=90;x<150;x++) {
            const auto px=a[y*240+x];
            assert(px==b[y*240+int(2*m.x)-x]);
            if(!px) continue;
            if(y<115) {tail+=x;++tips;}
            else if(y<125) {middle+=x;++body;}
        }
        assert(tips && body && tail/tips>middle/body+1.5f);
    }
    // The longest possible two-point hand drawing must visibly bend too.
    Sketch line;line.size=2;
    line.path[0]={0,127,128|(8<<3)};line.path[1]={255,127,0};
    Swimmer m{120,120,1};m.turn=0;
    Art art(a.data());a.fill(0);
    drawingFish(art,m,line,100);
    int top=0,center=0,bottom=0;
    for(int y=90;y<150;++y)for(int x=90;x<150;++x)if(a[240*y+x]) {
        if(x>123 && y<113) ++top;
        if(x<119 && y>=117 && y<=123) ++center;
        if(x>123 && y>127) ++bottom;
    }
    assert(top && center && bottom);
    std::puts("PASS continuous side profiles, curved mid-turn, mirrored exits and sparse hand-drawn strokes");
}

static void propulsion() {
    // A single fish on an open course must show a power stroke, coasting
    // and renewed acceleration without changing its goal or its heading.
    for(int hz:{15,24,30,60}) {
        auto t=pair(false);
        t.state.stock[3]={};t.motion[0]={45,75,1};
        const auto& m=t.motion[0];
        float slow=100,fast=0,light=1,hard=0;
        int glides=0;
        for(int f=0;f<hz*6;++f) {
            t.advance(1.f/hz,{});
            assert(m.turn==1 && m.x<210 && m.visualVX>0);
            if(f<hz) continue;
            slow=std::min(slow,m.visualVX);fast=std::max(fast,m.visualVX);
            light=std::min(light,m.effort());hard=std::max(hard,m.effort());
            if(m.visualVX>8 && m.effort()<.13f) ++glides;
        }
        assert(fast>slow*1.35f && hard>light+.19f && glides>hz/2);
    }
    // Keep posture, position and phase fixed. Fin effort alone must
    // change the tail while the mouth stays on the same contact point.
    std::array<Color,240*240> lazy{},power{};
    for(int k=0;k<8;++k) for(int growth:{0,25,50,75}) for(float dir:{1.f,-1.f}) {
        Swimmer m{120,120,dir};m.finPhase=1.43f;
        Gene g;g.shape=k;
        auto f=Tank::fry();f.growth=growth;
        Art a(lazy.data()),b(power.data());lazy.fill(0);power.fill(0);
        m.finRate=2.45f;animal(a,m,f,g);
        m.finRate=11;animal(b,m,f,g);
        int tail=0;
        for(int y=90;y<150;++y) for(int x=90;x<150;++x) {
            if(lazy[240*y+x]==power[240*y+x]) continue;
            const float along=(x-120)*dir/Snout::width(growth,k);
            if(along<-.29f)++tail;
            assert(along<.29f);
        }
        assert(tail>12);
    }
    std::puts("PASS propulsion, coast, quiet head and active tails in all 64 profiles");
}

static void fairMealsAndHover() {
    for(int start=0;start<8;++start) {
        Tank t;t.setAuto(false);
        for(auto& a:t.state.stock) {a=Tank::fry();a.fullness=56;}
        t.state.stock[start].fullness=16;
        t.state.stock[(start+5)%8].fullness=22;
        t.state.stock[(start+7)%8].fullness=29;
        assert(t.feed(120));
        assert(t.food[0].target==start);
        assert(t.food[1].target==(start+5)%8);
        assert(t.food[2].target==(start+7)%8);
    }
    for(int hz:{15,24,30,60}) for(float dir:{-1.f,1.f}) {
        Swimmer m{120,89,dir};
        float tx=0,ty=0;
        for(int j=0;j<5*hz;++j) m.cruise(1.f/hz,1,true,tx,ty);
        assert(m.cruiseTime<0 && m.drive<.32f && (tx-m.x)*dir>0 && ty==m.y);
        tx=10;ty=42;
        m.cruise(1.f/hz,1,false,tx,ty);
        assert(m.cruiseTime>0 && m.drive==1 && tx==10 && ty==42);
    }
    std::puts("PASS all roster rotations, hover, and immediate override");
}

// A tap from the far side of the school used to undo a recent turn
// for just a few pixels of horizontal travel, then immediately undo it again.
static void smallFishStartle() {
    struct Flip {int tick=0;float x=0,y=0;};
    for(int hz:{10,15,30,60}) {
        Tank t;t.setAuto(false);t.fishGroup(1);
        std::array<std::array<Flip,3>,12> history{};
        int facing[12]={},count[12]={};
        for(int tick=0;tick<hz*600;++tick) {
            if(tick%(hz*37)==hz*13) t.splash(120);
            t.advance(1.f/hz,{});
            for(int i=0;i<12;++i) {
                const auto& m=t.school[i];
                if(t.lagoon.shoal.age[i]<=10 || std::abs(m.turn())<.8f) continue;
                int side=m.turn()>0?1:-1;
                if(facing[i] && facing[i]!=side) {
                    auto& h=history[i];h[count[i]++%3]={tick,m.x,m.y};
                    if(count[i]>=3) {
                        const auto& a=h[0];const auto& b=h[1];const auto& c=h[2];
                        assert(tick-std::min({a.tick,b.tick,c.tick})>3*hz ||
                               std::max({a.x,b.x,c.x})-std::min({a.x,b.x,c.x})>5 ||
                               std::max({a.y,b.y,c.y})-std::min({a.y,b.y,c.y})>15);
                    }
                }
                facing[i]=side;
            }
        }
    }
    std::puts("PASS tap recovery without three short reversals, 10/15/30/60 Hz");
}

static void depthLayers() {
    using Frame=std::array<Color,240*240>;
    static Frame front;
    for(int k=0;k<8;++k) for(int growth:{0,25,50,75}) for(float dir:{1.f,-1.f}) {
        Tank t;
        auto& m=t.motion[0];m={120,115,dir};
        auto& f=t.state.stock[0];f.growth=growth;
        auto& gene=t.eco.genes[0];gene.shape=k;
        int area=0;
        double light=0;
        for(float z:{0.f,.5f,1.f}) {
            m.z=z;
            const auto lip=t.lipAt(0,m);
            assert(std::abs(dir*lip.dx-t.mouthReach(0))<.001f);
            front.fill(0);
            Art a(front.data());animal(a,m,f,gene);
            int n=0;
            double sum=0;
            for(auto pixel:front) if(pixel) {
                n++;sum+=(pixel>>11)+((pixel>>5)&63)+(pixel&31);
            }
            assert(n && (!area || (n<area && sum/n<light)));
            area=n;light=sum/n;
        }
    }
    for(int hz:{15,30,60}) {
        Swimmer m{75,100,1};
        float low=1,high=0;
        for(int tick=0;tick<hz*50;++tick) {
            const float before=m.z;
            m.approachDepth(Swimmer::course(4,float(tick)/hz),1.f/hz);
            assert(std::abs(m.z-before)<=.161f/hz);
            low=std::min(low,m.z);high=std::max(high,m.z);
        }
        assert(low<.05f && high>.95f);
        for(unsigned id=1;id<40;++id)
            assert(std::abs(Swimmer::course(id,0)-Swimmer::course(id,Tank::animationPeriod))<.0001f);
    }
    std::puts("PASS projection, illumination, lips and depth rollover");
}

// Replay unmodified steering. Measure displacement at the subpixel position
// that both the screen and the web page use, not a nominal speed setting.
static void activityPaces() {
    auto solo=[](float x,float y) {
        Tank t;t.setAuto(false);t.setToyEnabled(false);
        t.state.stock={};auto& a=t.state.stock[0];a=Tank::fry();a.growth=90;a.fullness=30;
        t.eco.genes[0].temper=uint8_t(Temper::School);
        t.motion[0]={x,y,1};
        return t;
    };
    auto speed=[](const Swimmer& m) {return std::hypot(m.visualVX,m.visualVY);};
    auto small=[](const Tank::Minnow& m) {return std::hypot(m.vx,m.vy);};
    for(int hz:{10,15,24,32,60}) {
        const float dt=1.f/hz;
        auto t=solo(53,75);
        float cruise=0,hover=100;
        for(int f=0;f<hz*7;++f) {
            t.advance(dt,{});
            const auto& m=t.motion[0];
            if(t.activity[0]==Activity::Hover) hover=std::min(hover,speed(m));
            if(t.activity[0]==Activity::Swim) cruise=std::max(cruise,speed(m));
        }
        assert(hover<5 && cruise>12 && cruise>4*hover);

        t=solo(45,82);t.food[0]={169,86,true,0};
        float rush=0,brake=100;
        for(int f=0;f<5*hz;++f) {
            t.advance(dt,{});
            if(t.activity[0]==Activity::Eat) rush=std::max(rush,speed(t.motion[0]));
            if(t.activity[0]==Activity::Swallow) brake=std::min(brake,speed(t.motion[0]));
        }
        assert(t.eco.meals==1 && rush>cruise*1.65f && brake<rush*.34f);

        t=solo(86,110);t.fishGroup(1);t.moveSchool(dt);t.splash(64,86);
        float flee=0,scatter=0;
        for(int f=0;f<hz;++f) {
            t.advance(dt,{});
            flee=std::max(flee,speed(t.motion[0]));
            for(auto& p:t.school) scatter=std::max(scatter,small(p));
        }
        assert(flee>50 && scatter>38);
        t=solo(66,103);t.fishGroup(1);t.moveSchool(dt);
        assert(t.feedGroup());
        float fine=0;
        for(int f=0;f<hz*5 && t.crumbs.active;++f) {
            t.advance(dt,{});
            for(auto& p:t.school) fine=std::max(fine,small(p));
        }
        assert(fine>38 && !t.crumbs.active && t.lagoon.shoal.energy==93);

        // The same initial positions must support both play and a real hunt.
        for(int mode:{2,3}) {
            t=solo(66,103);t.fishGroup(mode);t.moveSchool(.001f);
            t.hunts[0]={0,t.eco.genes[0].id};
            float stalk=0,strike=0,hunt=0,swallow=100,escape=0,play=0;
            for(int f=0;f<6*hz && t.leadHunter()>=0;++f) {
                t.advance(dt,{});
                const float v=speed(t.motion[0]);
                const auto a=t.activity[0];
                if(mode==2) {
                    assert(!t.hunts[0].intake);
                    if(t.leadHunter()>=0) {
                        assert(a==Activity::Chase);
                        play=std::max(play,v);
                    }
                } else {
                    if(a==Activity::Stalk) {
                        assert(!strike && !hunt);
                        stalk=std::max(stalk,v);
                    }
                    if(a==Activity::Ambush) {
                        assert(!hunt);
                        strike=std::max(strike,v);
                        escape=std::max(escape,small(t.school[0]));
                    }
                    if(a==Activity::Hunt) hunt=std::max(hunt,v);
                    if(a==Activity::Swallow) swallow=std::min(swallow,v);
                }
            }
            assert(t.leadHunter()<0 && t.hunts[0].sprangAt<0);
            const auto& s=t.lagoon.shoal;
            if(mode==2) {
                assert(play>31 && play<rush && !s.caught && s.fish()==8);
            } else {
                std::printf("pace %d Hz: hover %.1f cruise %.1f rush %.1f flee %.1f stalk %.1f ambush %.1f pursuit %.1f swallow %.1f fry food %.1f escape %.1f scatter %.1f\n",
                    hz,hover,cruise,rush,flee,stalk,strike,hunt,swallow,fine,escape,scatter);
                assert(stalk>0 && stalk<7 && strike>rush && hunt>40 && swallow<10 && escape>38);
                assert(s.caught==1 && s.fish()==7);
            }
        }
    }
}

static void noSpeedPlateau() {
    Tank late;late.fishGroup(3);
    auto even=late;
    late.advanceFrame(2625,{});
    for(int k=0;k<21;++k) even.advanceFrame(125,{});
    assert(late.state.seconds==2 && late.lagoon.shoal.clock==2 && late.nextSecond==.625f);
    for(int i=0;i<8;++i) {
        assert(late.motion[i].x==even.motion[i].x && late.school[i].y==even.school[i].y);
    }
    for(float distance:{3.f,20.f,120.f}) {
        float last=0;
        for(float pace:{12.f,48.f,96.f,192.f,384.f}) {
            const float v=Swimmer::steering(distance,0,pace,8.f)*distance;
            assert(!last || v>last*1.99f);
            last=v;
        }
    }
    Swimmer m;
    m.finRate=16;const float light=m.effort();
    m.finRate=32;assert(m.effort()>light);
    for(float pace:{45.f,90.f,180.f}) {
        Tank::Minnow slow{72,126},fast=slow;
        slow.swim(79,126,pace,.016f,.06f,40,true);
        fast.swim(79,126,2*pace,.016f,.06f,40,true);
        assert(fast.vx>1.99f*slow.vx);
    }
    std::puts("PASS uncapped steering, fin response and minnow acceleration");
}
// Exercise the actual steering loop. Compare all eight species in the same
// water with unchanged hunger, light and observation period.
static void temperaments() {
    Tank t;t.setAuto(false);
    for(auto& fish:t.state.stock) {
        fish=Tank::fry();fish.fullness=72;fish.growth=80;
    }
    unsigned acts[8][int(Activity::Swallow)+1]={},visits[8]={},hunts[8]={};
    float distance[8]={};
    for(int i=0;i<8;++i) {
        auto& gene=t.eco.genes[i];
        gene.shape=uint8_t(i);
        auto p=Disposition::of(gene);
        auto sibling=gene;sibling.id+=137;
        assert(p.ratings()!=Disposition::of(sibling).ratings());
        auto copy=t;
        std::swap(copy.eco.genes[i],copy.eco.genes[7-i]);
        assert(p.ratings()==Disposition::of(copy.eco.genes[7-i]).ratings());
        assert(p.huntingDrive()==Disposition::of(copy.eco.genes[7-i]).huntingDrive());
        for(int temper=0;temper<4;++temper) {
            sibling.temper=uint8_t(temper);
            const auto drive=Disposition::of(sibling).huntingDrive();
            assert(Shoal::huntingOdds(100,drive)==0);
            for(int f=0;f<100;++f)
                assert(Shoal::huntingOdds(f,drive)>Shoal::huntingOdds(f+1,drive));
        }
        Shoal school;school.mode=2;
        for(school.clock=0;school.clock<1000000;school.clock++)
            hunts[i]+=school.seeksPrey(gene.id,50,p.huntingDrive());
        assert(std::abs(int(hunts[i])-int(Shoal::huntingOdds(50,p.huntingDrive())))<200);
    }
    for(unsigned k=0;k<20000;k++) {
        const int player=t.playVisitor(k);
        if(player>=0) ++visits[player];
        assert(player==t.playVisitor(k));
    }
    for(unsigned tick=0;tick<20*1800;tick++) {
        t.state.seconds=tick/20;
        t.elapsed=std::fmod(tick*.05f,Tank::animationPeriod);
        t.moveFish(.05f,{});
        for(int i=0;i<8;++i) {
            const auto& m=t.motion[i];++acts[i][int(t.activity[i])];
            distance[i]+=.05f*std::hypot(m.visualVX,m.visualVY);
        }
    }
    for(int i=0;i<8;++i) {
        std::printf("character %d school %u hide %u patrol %u chase %u hover %u visits %u hunts %u distance %.0f\n",
            i,acts[i][1],acts[i][3],acts[i][4],acts[i][2],acts[i][11],visits[i],hunts[i],distance[i]);
        assert(visits[i] && hunts[i]);
    }
    auto count=[&](int i,Activity a){return acts[i][int(a)];};
    assert(count(1,Activity::School)>3*count(5,Activity::School));
    assert(count(4,Activity::Hide)>6000 && count(7,Activity::Hide)>4000);
    assert(count(5,Activity::Chase)>3*count(1,Activity::Chase));
    assert(count(6,Activity::Patrol)>4*count(0,Activity::Patrol));
    assert(count(3,Activity::Hover)>2*count(2,Activity::Hover));
    assert(distance[4]>1.35f*distance[7] && visits[2]>2*visits[7]);
    assert(hunts[5]>1.5f*hunts[4]);
    t.motion[4]=t.motion[5]={140,110,1};t.splash(120,104);
    assert(t.flights[4].delay<t.flights[5].delay);
    assert(t.flights[4].speed>1.2f*t.flights[5].speed);
    t.care.oxygen=15;t.moveFish(.04f,{});
    for(auto a:t.activity) assert(a==Activity::Surface);
    std::puts("PASS stable individual traits, behaviour, appetite and oxygen priority");
}
// Slow disc strokes are independent of the tail-beat oscillator. Replay
// a wall turn in both directions, including phase wrap within a bank.
static void mantaGlide() {
    constexpr float tau=6.283185307f;
    static std::array<Color,240*240> pixels;
    Art a(pixels.data());
    for(float direction:{-1.f,1.f}) {
        luminous::Pen pen{a,0,0,1,direction,0,true};
        const luminous::MantaPose down(pen,0,direction),up(pen,tau*.5f,direction);
        assert(down.span(1,2)>2*down.span(-1,2));
        assert(up.span(-1,2)>3*up.span(1,2));
        assert(std::abs(up.edge(-1,2).x-down.edge(-1,2).x)>4);
        // At a given span, the returning shoulder is still moving forward.
        const luminous::MantaPose reach(pen,.2f*tau,direction),recover(pen,.8f*tau,direction);
        assert(std::abs(reach.span(-1,2)-recover.span(-1,2))<.1f);
        assert(std::abs(reach.edge(-1,2).x-recover.edge(-1,2).x)>3);
        for(int y=-20;y<=20;y++) {
            pen.turn=y*.05f;
            const luminous::MantaPose start(pen,0,direction),end(pen,tau,direction);
            for(int i=0;i<=8;i++) {
                const auto x=start.tail(i*.125f),z=end.tail(i*.125f);
                assert(std::abs(z.y-x.y)<.001f && std::abs(z.x-x.x)<.001f);
            }
            for(int j=0;j<120;j++) {
                const luminous::MantaPose pose(pen,tau*j/120,direction);
                for(int side:{-1,1})for(int i=0;i<6;i++) {
                    const auto v=pose.edge(side,i);
                    assert(std::abs(v.x)<=27 && v.y*side>0 && v.y*side<=26);
                    if(!y) assert(std::abs(v.x-direction*(.57f*v.y+.011f*v.y*v.y))<.001f);
                }
            }
        }
        for(int hz:{10,15,20,30,60}) {
            Swimmer m{120,112,direction};
            const float dt=1.f/hz;
            for(int j=0;j<3*hz;j++)m.swim(dt,60*direction,0,8,34,false,1,nullptr,true);
            const float seconds=tau/m.finRate;
            assert(seconds>1.95f && seconds<2.22f);
            m.face(-direction);
            auto urgent=m;
            int frames=0,crossings=0;
            while(m.turn*direction>-.999f && frames<5*hz) {
                const float before=m.turn;
                m.swim(dt,-60*direction,0,8,34,false,1,nullptr,true);
                assert(before*direction>=m.turn*direction);
                crossings+=(before>=0)!=(m.turn>=0);
                ++frames;
            }
            assert(crossings==1 && frames*dt>2.7f && frames*dt<3.3f);
            for(int j=0;j<hz;j++)urgent.swim(dt,-60*direction,0,64,34,true,1,nullptr,true);
            assert(urgent.turn*direction<-.99f && urgent.vx*direction<-40);
        }
    }
    std::puts("PASS continuous ray wings and tail, bank, glide and urgent response at five frame rates");
}

int main() {
    mantaGlide();
    temperaments();
    noSpeedPlateau();
    activityPaces();
    depthLayers();
    smallFishStartle();
    fairMealsAndHover();
    propulsion();
    turningArc();
    mouthShapes();volume();
    interrupted();
    nursery();
    for(int hz:{15,24,30,60,0}) {
        for(int count:{8,12}) minnows(hz,count);
        for(int mode:{0,1,2}) school(hz,mode);
        if(!hz) continue;
        encounters(hz);walls(hz);feeding(hz);
    }
    std::puts("PASS encounters, crowded schools, variable frames, walls and meals");
}
