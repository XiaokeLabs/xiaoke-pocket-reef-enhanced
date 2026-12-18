// Included in Tank. The only long-lived fields live in Snapshot::lagoon.
// Root identifiers 0..4 are independent of the three cleaning regions.
// Velocities, heading and tail beats belong to the live scene, never the save.
struct Minnow {
    float x=0,y=0,vx=0,vy=0;
    float direction=vx<0?-1.f:1.f,yaw=direction,hold=0,phase=0,dodge=0;
    // A shallow ribbon on the open side of the nursery, so fry can
    // weave through leaves without disappearing behind their own cave.
    float z=0;
    float projection() const {return 1.f-.21f*z;}
    float turn() const {return yaw*(1.5f-.5f*yaw*yaw);}
    // At the front plane the side profile grows continuously from
    // about 7 to 11 px. Use this same scale for contact and rendering.
    float scale(int age) const {
        const float growth=std::clamp((age-11.f)/(Shoal::adult-11),0.f,1.f);
        return (.46f+.26f*growth)*projection();
    }
    float extent(float approach) const {
        const float yaw=turn(),side=yaw+.35f*(1-yaw*yaw)*direction;
        const float head=5.55f*std::sqrt(.18f+.82f*side*side);
        return std::max(head,(10.3f*yaw-4.8f*(1-yaw*yaw)*direction)*approach);
    }
    float beat() const {
        const float stroke=.26f*std::abs(vx)+.16f*std::abs(vy);
        return 3.55f+stroke/std::sqrt(1+.055f*stroke);
    }
    float effort() const {return Swimmer::finEffort((beat()-3.55f)*.15f);}
    void swim(float tx,float ty,float pace,float dt,float response,float surface,bool burst) {
        const float dx=tx-x,dy=ty-y;
        const float pull=Swimmer::steering(dx,dy,pace,(burst?103.f:46.f)*response);
        float u=dx*pull,v=dy*pull;
        hold=std::max(0.f,hold-dt);
        // Only a real threat or a dash for food can cut short a turn lock.
        if((hold==0 || (burst && hold<=.88f)) && u*direction<-(burst?2.2f:4.f)) {
            direction=-direction;hold=1.64f;
        }
        const float step=dt/(burst?.17f:.25f);
        yaw+=std::clamp(direction-yaw,-step,step);
        const float blend=dt/(response+dt);
        if(u*yaw<0) u*=.24f;
        vx+=(u-vx)*blend;vy+=(v-vy)*blend;
        x=std::clamp(x+vx*dt,14.f,226.f);
        y=std::clamp(y+vy*dt,surface,194.f);
        phase+=beat()*dt;
        constexpr float period=6.2831853f;
        if(phase>=period) phase-=period*std::floor(phase/period);
    }
};
std::array<Minnow,12> school{};
// Live only. The hunter owns its pursuit until it leaves the slot or
// loses the target. No other hunter can claim the same swimming minnow.
struct Pursuit {
    int8_t prey=-1;
    uint16_t id=0;
    float age=0,sprangAt=-1,intake=0,spent=0;
    bool active() const {return prey>=0;}
};
std::array<Pursuit,8> hunts{};
static constexpr float gulpSeconds=.64f;
int leadHunter() const {
    int lead=-1;
    for(int i=0;i<int(hunts.size());++i) if(hunts[i].active() &&
        (lead<0 || hunts[i].intake>hunts[lead].intake)) lead=i;
    return lead;
}
bool claimed(int j,bool swallowing=false) const {
    for(const auto& h:hunts) if(h.prey==j && (!swallowing || h.intake>0)) return true;
    return false;
}
Activity huntActivity(int i) const {
    const auto& h=hunts[i];
    if(h.intake>0) return Activity::Swallow;
    if(lagoon.shoal.mode==1) return Activity::Chase;
    if(h.sprangAt<0) return Activity::Stalk;
    return h.age-h.sprangAt<.45f?Activity::Ambush:Activity::Hunt;
}
// Each catch startles its own neighbours immediately. Only the one
// shared band queues performances. A restart never replays a catch.
struct Farewell {
    static constexpr float duration=8.5f;
    float age=duration;
    unsigned pending=0;
    struct Wave {float age=1.8f,x=0,y=0;};
    std::array<Wave,8> waves{};
    bool active() const {return age<duration;}
    bool scattering() const {
        for(const auto& wave:waves) if(wave.age<1.8f) return true;
        return false;
    }
    void cancel() {age=duration;pending=0;}
    void start(int i,float x,float y,bool perform) {
        // School behaviour is independent of the optional band.
        waves[i]={0,x,y};
        if(!perform) return;
        if(active()) ++pending;
        else age=0;
    }
    void step(float dt) {
        for(auto& wave:waves) if(wave.age<1.8f) wave.age+=dt;
        if(!active()) return;
        age+=dt;
        while(age>=duration && pending) {age-=duration;--pending;}
    }
    int pose() const {return int(age*(512.f/2.4f))%512;}
} farewell;
void setFarewell(bool enabled) {
    // Keep the existing persistent bit and LAN key for saved tanks.
    lagoon.setFarewellMusic(enabled);
    if(!enabled) farewell.cancel();
}
int transplant=-1;
Scenery destination{};
Pellet crumbs{};
bool servedPortion=false;
uint8_t checkpointMealWait() const {
    const bool unfinished=job.action==Action::Feed || job.action==Action::Nursery ||
        std::any_of(food.begin(),food.end(),[](auto p){return p.active;});
    return unfinished && !servedPortion?0:care.mealWait;
}
int species(int i) const {return lagoon.garden.kind[i];}
bool planted(int i) const {return i>=0 && i<Garden::capacity && species(i)!=Garden::empty;}
uint8_t& growth(int i) {return i<3?care.bed[i].plant:lagoon.garden.extra[i-3].growth;}
int growth(int i) const {return i<3?care.bed[i].plant:lagoon.garden.extra[i-3].growth;}
Patch& root(int i) {return i<3?eco.plants[i]:lagoon.garden.extra[i-3].patch;}
const Patch& root(int i) const {return i<3?eco.plants[i]:lagoon.garden.extra[i-3].patch;}
Scenery& soil(int i) {return i<3?eco.places[i]:lagoon.garden.extra[i-3].place;}
Scenery location(int i) const {
    if(Garden::attached(species(i))) return eco.places[3];
    return i<3?eco.places[i]:lagoon.garden.extra[i-3].place;
}
int gardenZone(int i) const {return location(i).x/80;}
int thickest(int zone=-1) const {
    int pick=-1;
    for(int i=0;i<Garden::capacity;++i) if(planted(i) && (zone<0 || gardenZone(i)==zone) &&
        (pick<0 || growth(i)>growth(pick))) pick=i;
    return pick;
}
int homeX(int preferred=-1) const {
    int i=planted(preferred) && growth(preferred)>=20?preferred:thickest();
    return i>=0 && growth(i)>0?location(i).x:eco.places[3].x;
}
bool insideCave(float x,float y) const {
    const auto& rock=eco.places[3];
    return std::abs(x-rock.x)<11 && std::abs(y-rock.y+9)<8;
}
bool caveBusy() const {
    const auto& s=lagoon.shoal;
    if(s.eggs()) return true;
    for(int k=0;k<12;++k) if(s.enabled && s.age[k]>10 && insideCave(school[k].x,school[k].y)) return true;
    return false;
}
bool sheltered(float x,float y,int only=-1) const {
    if(only<0 && insideCave(x,y)) return true;
    for(int i=0;i<Garden::capacity;++i) if(planted(i) && (only<0 || only==i) && growth(i)>=35) {
        auto p=location(i);
        if(std::abs(x-p.x)>6+growth(i)/9) continue;
        if(Garden::floating(species(i))) {if(y<52+water.drop) return true;}
        else if(y<=p.y && y>=p.y-Garden::height(species(i),growth(i))) return true;
    }
    return false;
}
bool guardedRoot(int i) const {
    auto p=location(i);
    for(int j=0;j<8;++j) if(state.stock[j].life==Life::Egg && p.y>=185 &&
        std::abs(int(p.x)-(55+j*12))<14 && !Garden::floating(species(i))) return true;
    return false;
}
bool occupiedRoot(int i) const {
    if(guardedRoot(i)) return true;
    if(lagoon.shoal.enabled) for(int k=0;k<12;++k)
        if(lagoon.shoal.age[k]>10 && sheltered(school[k].x,school[k].y,i)) return true;
    return false;
}
bool seedUnlocked(int k) const {
    return k>=0 && k<Garden::species && (k<5 || eco.divisions>=uint32_t(k-4) || care.found>=3);
}
int spaceFor(int k,Scenery p,int except=-1) const {
    if(!p.valid()) return -1;
    int vacancy=-1;
    for(int i=0;i<Garden::capacity;++i) {
        if(i==except) continue;
        if(!planted(i)) {if(vacancy<0) vacancy=i;continue;}
        if(Garden::attached(k)) {if(Garden::attached(species(i))) return -1;continue;}
        if(Garden::attached(species(i)) || Garden::floating(k)!=Garden::floating(species(i))) continue;
        if(std::abs(int(location(i).x)-p.x)<18) return -1;
    }
    return except>=0?except:vacancy;
}
void setRoot(int i,int k,Scenery p) {
    auto& g=lagoon.garden;
    g.kind[i]=k;g.flowers&=~(1u<<i);soil(i)=p;
    auto& r=root(i);r.shade=0;r.kind=Garden::profile(k);
    r.shoots=k==Garden::empty?0:1;growth(i)=r.shoots?15:0;
    // Glass specks live in r.cells for legacy slots. Never move or clear them.
    ++g.revision;
    habitatsChanged();
}
const char* gardenEdit(int op,int id,Scenery p) {
    if(job.action==Action::Trim) return "wait";
    auto& g=lagoon.garden;
    if(op==0) {
        if(!seedUnlocked(id)) return "locked";
        int slot=spaceFor(id,p);
        if(slot<0) return "occupied";
        setRoot(slot,id,p);eco.award(10);signal(Action::Refill);return "ok";
    }
    if(!planted(id)) return "changed";
    if(op==3 || op==4) {
        if(op==4 && (!Garden::cutting(species(id)) || spaceFor(species(id),p)<0)) return "occupied";
        if(growth(id)<=48) return "clear";
        if(!start(Action::Trim,id)) return "wait";
        if(op==4) {transplant=spaceFor(species(id),p);destination=p;}
        ++g.revision;return "ok";
    }
    if(occupiedRoot(id)) return "shelter";
    if(op==2) {setRoot(id,Garden::empty,location(id));signal(Action::Leaves);return "ok";}
    if(op!=1 || Garden::attached(species(id)) || spaceFor(species(id),p,id)<0) return "occupied";
    soil(id)=p;
    if(id==1) care.gardenX=std::clamp<int>(p.x,45,175);
    ++g.revision;eco.award(10);return "ok";
}
bool safeWater() const {
    return care.water10>=180 && care.water10<=310 && care.oxygen>=45 && care.dissolved<60 &&
        care.level>=70 && state.waste<55;
}
void stopHunt(int i,bool escaped=false) {
    if(escaped && hunts[i].active()) Ecosystem::increment(lagoon.shoal.escaped);
    hunts[i]={};
}
void cancelHunts() {
    hunts={};
}
bool fishGroup(int mode) {
    if(mode<0 || mode>3) return false; // off, peaceful, playful, natural
    auto& s=lagoon.shoal;
    if(mode && !s.admitted && !s.occupied()) s.seed(8);
    if(!mode && crumbs.active) {addDirt(crumbs.x,1);crumbs.active=false;}
    if(!mode) visit={};
    s.enabled=mode!=0;s.mode=mode?mode-1:0;s.legacyProtection=0;s.ensureClutch();cancelHunts();++lagoon.garden.revision;
    return true;
}
bool needsParents() const {
    const auto& s=lagoon.shoal;
    return s.enabled && s.parents()<2 && !s.eggs() && s.occupied()+2-s.parents()<=12;
}
bool rescueGroup() {
    auto& s=lagoon.shoal;
    if(job.action!=Action::Idle || !safeWater() || !needsParents()) return false;
    const int before=s.occupied();
    // A player can help an all-fry school without replacing any young fish.
    s.seed(before<2 && s.mode!=2?4-before:2-s.parents());
    record(Action::Rescue,before,s.occupied(),7,true);signal(Action::Rescue);return true;
}
bool canPlaceEggs() const {
    return lagoon.shoal.canRelease() && safeWater() && job.action==Action::Idle && !crumbs.active;
}
bool placeEggs() {
    if(!canPlaceEggs()) return false;
    lagoon.shoal.releaseClutch();signal(Action::Refill);
    ++lagoon.garden.revision;
    return true;
}
bool feedGroup() {
    auto& s=lagoon.shoal;
    if(job.action!=Action::Idle || care.oxygen<28 || !s.enabled || !s.fish() || crumbs.active || s.meal || s.energy>=90) return false;
    crumbs={120,43+water.drop,true,-1};signal(Action::Nursery);cancelHunts();return true;
}
void minuteGarden(const Climate& c) {
    auto& g=lagoon.garden;
    auto& s=lagoon.shoal;
    unsigned removed=0,shadow=0;
    int canopy=0;
    const auto minute=state.seconds/60;
    for(int i=0;i<Garden::capacity;++i) {
        if(!planted(i)) {removed|=1u<<i;continue;}
        // The original three beds supply their saved coordinates to cycle().
        // A mounted root sheds at the current rock, even in a reused bed.
        if(i<3 && Garden::attached(species(i))) soil(i)=eco.places[3];
        if(i>=3) canopy+=growth(i);
        for(int j=0;j<Garden::capacity;++j) if(j!=i && planted(j) && growth(j)>65 &&
            !Garden::floating(species(i)) && std::abs(int(location(i).x)-location(j).x)<19 &&
            (Garden::floating(species(j)) || Garden::height(species(j),growth(j))>Garden::height(species(i),growth(i))+30))
            shadow|=1u<<i;
    }
    eco.cycle(care,minute,lit(c),count(Life::Fish)+(s.enabled && s.fish()?1:0),state.waste,day(c),
              &deposits,removed,shadow,canopy,g.kind.data());
    for(int i=0;i<Garden::capacity;++i) if(planted(i)) {
        const auto p=location(i);
        const bool bright=lit(c) && !(shadow&(1u<<i));
        if(i>=3) eco.grow(care,root(i),growth(i),gardenZone(i),p.x,minute,bright,day(c),&deposits,species(i));
        if(species(i)==9) {
            const bool flower=bright && growth(i)>=60 && (minute/60)%4==1;
            if(!flower && (g.flowers&(1<<i))) {deposits.shed(care,p.x);g.flowers&=~(1u<<i);}
            if(flower) g.flowers|=1u<<i;
        }
        // Spread along free substrate, never into another root's footprint.
        if((species(i)==3 || species(i)==8) && growth(i)>=72 && bright &&
            minute%60==0 && job.action!=Action::Trim && eco.nutrients>=2) {
            for(int dx:{24,-24}) {
                Scenery spot{uint8_t(p.x+dx),p.y};
                int slot=spaceFor(species(i),spot);
                if(slot<0) continue;
                setRoot(slot,species(i),spot);eco.nutrients-=2;growth(i)-=12;
                Ecosystem::increment(eco.divisions);break;
            }
        }
    }
    if(!s.enabled) return;
    if(s.fish() && minute%4==0 && care.oxygen) --care.oxygen;
    if(s.brood) --s.brood;
    if(s.energy && minute%3==0) --s.energy;
    if(lit(c) && eco.nutrients && minute%12==0 && s.plankton<12) {++s.plankton;--eco.nutrients;}
    if(s.fish() && s.energy<68 && s.plankton && minute%10==0) {
        --s.plankton;s.energy+=5;
        if(minute%30==0) addDirt(school[0].x>0?school[0].x:120,1);
    }
    if(!safeWater()) return;
    // Egg development needs clean, oxygenated water, including at night.
    // Young fish need food to grow. Count each birth but sound once per clutch.
    bool hatch=false;
    for(int k=0;k<12;++k) {
        auto& age=s.age[k];
        if(!age || age==Shoal::adult || (age>10 && s.energy<25)) continue;
        if(++age==11) {school[k]={};Ecosystem::increment(s.hatched);hatch=true;}
    }
    if(hatch) {
        if(!s.eggs()) s.nursery.supplied=0;
        signal(Action::Rescue);
    }
    if(s.nursery.wait) --s.nursery.wait;
    s.ensureClutch();
    if(lit(c) && s.parents()>=2 && s.energy>=40 && !s.brood && !s.eggs() && s.occupied()<=10) {
        s.lay(s.energy>=65?4:3);s.brood=Shoal::broodMinutes;s.energy-=6;
    }
}
bool restingForCare(int i) const {
    const auto& resident=care.fish[i];
    return care.rest || resident.settling || resident.stress>40 || state.stock[i].health<45;
}
bool canHunt(int i) const {
    if(i<0 || i>=8 || !safeWater() || startled>0 || restingForCare(i) || job.action!=Action::Idle || crumbs.active)
        return false;
    auto& s=lagoon.shoal;
    auto& a=state.stock[i];auto& r=care.fish[i];auto& g=eco.genes[i];
    if(!s.enabled || !s.mode || a.life!=Life::Fish || a.growth<65 ||
       a.digestion || activity[i]==Activity::Guard) return false;
    for(auto p:food) if(p.active) return false;
    if(guardedEgg(i)>=0) return false;
    if(s.mode==1) return true;
    return g.id && Shoal::huntPerMillion(a.fullness)>0 &&
        (!r.design || (r.design<=album.drawings.size() && album.drawings[r.design-1].size));
}
bool targetValid(int i) const {
    const auto& h=hunts[i];
    return h.active() && h.prey<int(school.size()) && h.id==eco.genes[i].id && canHunt(i) &&
        lagoon.shoal.age[h.prey]>10 && !sheltered(school[h.prey].x,school[h.prey].y);
}
void seekPrey() {
    const auto& s=lagoon.shoal;
    if(!s.enabled || !s.mode) return;
    // Rotate the order when more than one fish gets an opportunity.
    for(int k=0;k<int(hunts.size());++k) {
        const int i=(s.clock+k)%hunts.size();
        const auto id=eco.genes[i].id;
        if(hunts[i].active() || !canHunt(i)) continue;
        const auto nature=response(i);
        if(!s.seeksPrey(id,state.stock[i].fullness,nature.huntingDrive(),
                        Shoal::playOdds(nature,state.stock[i].fullness,care.fish[i].stress))) continue;
        float best=std::numeric_limits<float>::max();
        int target=-1;
        for(int j=0;j<int(school.size());++j) if(s.age[j]>10 && school[j].x && !claimed(j)) {
            const auto& p=school[j];
            const float d=std::abs(p.x-motion[i].x)+std::abs(p.y-motion[i].y);
            if(d<best && !sheltered(p.x,p.y)) {best=d;target=j;}
        }
        if(target<0) continue;
        hunts[i]={int8_t(target),id};
    }
}
// A long swim costs more than stalking. A missed turn or a target
// pulling away consumes stamina faster than closing the gap.
void followPrey(int i,float dt) {
    auto& h=hunts[i];
    if(!targetValid(i)) {stopHunt(i,true);return;}
    h.age+=dt;
    if(h.intake>0) return;
    const auto& m=motion[i];
    const auto& p=school[h.prey];
    const float dx=p.x-m.x,dy=p.y-m.y;
    const float gap=std::sqrt(dx*dx+dy*dy);
    const float opening=((p.vx-m.vx)*dx+(p.vy-m.vy)*dy)/std::max(1.f,gap);
    const float stroke=std::sqrt(m.vx*m.vx+m.vy*m.vy);
    const auto& fish=state.stock[i];
    const float stamina=3.f+.025f*fish.health+.018f*(100-fish.fullness)+.18f*(h.id%5);
    h.spent+=dt*(.47f+.004f*gap+.008f*stroke+.014f*std::max(0.f,opening));
    if(h.spent>=stamina) {stopHunt(i,true);return;}
    if(huntActivity(i)==Activity::Stalk &&
       (h.age>=1.07f-.008f*intent[i].traits.bold+.04f*(h.id%5) || gap<mouthReach(i)+16.f) &&
       m.turn*m.direction>.75f && dx*m.direction>=0) h.sprangAt=h.age;
}
// A visit only steers existing swimmers. Neither the party nor its clock
// belongs in the save, the egg reserve or the resident breeding pair.
struct CaveVisit {
    enum Phase : uint8_t { Approach, Inside, Leave } phase=Approach;
    uint8_t count=0,slots[3]{};
    Scenery rock{};
    float wait=-1,age=0,leg=0;
    uint32_t seed=0;
    uint32_t roll() {return seed=Shoal::mix(seed+0x9e3779b9u);}
    int rank(int slot) const {
        for(int k=0;k<count;++k) if(slots[k]==slot && age>=k*.85f) return k;
        return -1;
    }
    void reset(float delay) {count=0;phase=Approach;leg=0;wait=delay;}
} visit;

float caveDepth(float x,float y) const {
    const auto rock=eco.places[3];
    const float distance=std::max(std::abs(x-rock.x),std::abs(y-rock.y+9.f));
    const float f=std::clamp((26-distance)/16.f,0.f,1.f);
    return f*f*(3-2*f);
}
void visitNursery(float dt) {
    auto& v=visit;
    const auto& s=lagoon.shoal;
    if(v.wait<0) {
        v.seed=s.clock^s.streamId()*0x27d4eb2du^state.seconds*7919u^s.admitted^s.hatched*2654435761u;
        v.wait=28+v.roll()%25;
    }
    if(!v.count && (v.wait-=dt)>0) return;
    const auto rock=eco.places[3];
    // Clear the arch in the final incubation minute. Food, danger and
    // maintenance take priority, including on the way to the entrance.
    if(!safeWater() || care.rest || startled>0 || leadHunter()>=0 || crumbs.active ||
       job.action!=Action::Idle || farewell.scattering() || s.hatchMinutes()==1 ||
       std::any_of(food.begin(),food.end(),[](const auto& p){return p.active;}) ||
       (v.count && (rock.x!=v.rock.x || rock.y!=v.rock.y))) {
        v.reset(9+v.roll()%10);
        return;
    }
    if(!v.count) {
        uint8_t free[12];
        unsigned n=0;
        for(int j=0;j<12;++j) {
            const auto& p=school[j];
            if(s.age[j]>10 && p.x && !p.dodge && !insideCave(p.x,p.y)) free[n++]=j;
        }
        if(!n) {v.wait=10;return;}
        v.rock=rock;v.wait=0;v.age=0;
        v.count=1+v.roll()%std::min(3u,1+n/4);
        for(int k=0;k<v.count;++k) {
            const unsigned pick=v.roll()%n;
            v.slots[k]=free[pick];free[pick]=free[--n];
        }
    }
    for(int k=0;k<v.count;++k) if(s.age[v.slots[k]]<=10 || school[v.slots[k]].dodge>0) {
        v.reset(12);return;
    }
    const auto& leader=school[v.slots[0]];
    v.age+=dt;v.leg+=dt;
    if(v.phase==CaveVisit::Approach) {
        if(std::abs(leader.x-rock.x)<3 && std::abs(leader.y-rock.y+8)<3) {
            v.phase=CaveVisit::Inside;v.leg=0;
        } else if(v.leg>20) v.reset(12);
    } else if(v.phase==CaveVisit::Inside) {
        if(v.leg>=2.f+.1f*(v.seed%21)) {v.phase=CaveVisit::Leave;v.leg=0;}
    } else if((v.leg>=1.15f && !insideCave(leader.x,leader.y)) || v.leg>4) {
        // A companion only takes the lead once the previous fish has left.
        --v.count;
        if(!v.count) v.reset(45+v.roll()%61);
        else {
            for(int k=0;k<v.count;++k) v.slots[k]=v.slots[k+1];
            v.phase=CaveVisit::Approach;v.leg=0;v.roll();
        }
    }
}
void moveSchool(float dt) {
    auto& s=lagoon.shoal;
    if(!s.enabled) return;
    if(crumbs.active) {
        crumbs.y+=8*dt;
        if(crumbs.y>=198) {addDirt(crumbs.x,1);crumbs.active=false;s.meal=90;}
    }
    // A loose shoal moves with the current. Its members have different
    // preferred depths, response times and phases, not rows of fixed slots.
    const float cx=120+55*std::sin(elapsed*.185f)+8*std::sin(elapsed*.41f);
    const float cy=111+24*std::sin(elapsed*.255f)+6*std::sin(elapsed*.43f);
    const float spread=1+.13f*std::sin(elapsed*.36f);
    const float surface=42.f+water.surfaceDrop;
    const float drift=water.drift*5.f;
    struct Point {float x,y;};
    constexpr Point offset[]={{-5,-6},{20,-15},{-27,5},{10,11},{34,2},{-18,-21},
                              {-10,22},{-38,-10},{28,21},{-32,21},{4,-28},{42,-15}};
    Point goal[12]{},avoid[12]{};
    int diner=-1;
    float closest=1e6f;
    for(int j=0;j<12;++j) if(s.age[j]>10) {
        auto& m=school[j];
        const auto lane=offset[j];
        const float phase=j*2.4f;
        goal[j]={cx+lane.x*spread+10*std::sin(elapsed*(.43f+.035f*(j%4))+phase)+drift,
                 cy+lane.y+7*std::sin(elapsed*(.565f+.03f*(j%5))+phase*.8f)};
        if(!m.x) {
            if(s.age[j]==11) {
                // Slots left by predation need not be contiguous. Emerge
                // from the matching egg in this clutch, in display order.
                const int index=std::count(s.age.begin(),s.age.begin()+j,11);
                const int count=std::count(s.age.begin(),s.age.end(),11);
                m.x=eco.places[3].x+4*(index%4)-2*(std::min(4,count)-1);
                m.y=std::min(194,int(eco.places[3].y)-5)-4*(index/4);
            }
            else {m.x=std::clamp(goal[j].x,14.f,226.f);m.y=std::clamp(goal[j].y,surface,194.f);}
            m.phase=phase-6.2831853f*std::floor(phase/6.2831853f);
            m.yaw=m.direction=std::cos(elapsed*.185f)>=0?1.f:-1.f;
        }
        if(crumbs.active) {
            const float d=std::abs(m.x-crumbs.x)+std::abs(m.y-crumbs.y);
            if(d<closest) {diner=j;closest=d;}
        }
        // Apply equal and opposite spacing corrections to the same frame.
        for(int k=0;k<j;++k) if(s.age[k]>10) {
            const auto& p=school[k];
            float dx=m.x-p.x,dy=m.y-p.y;
            if(std::abs(dx)>=23 || std::abs(dy)>=13) continue;
            const float gap=dx*dx/(23*23)+dy*dy/(13*13);
            if(gap>=1) continue;
            if(gap<.01f) dy=offset[j].y<offset[k].y?-2.f:2.f;
            const float push=(1-gap)*1.15f;
            avoid[j].x+=dx*push;avoid[k].x-=dx*push;
            avoid[j].y+=dy*push;avoid[k].y-=dy*push;
        }
    }
    int8_t pursuitBy[12]{};
    bool chasing=false;
    for(int i=0;i<int(hunts.size());++i) if(hunts[i].active()) {
        followPrey(i,dt);
        if(hunts[i].active() && huntActivity(i)!=Activity::Stalk) {
            pursuitBy[hunts[i].prey]=i+1;
            chasing=true;
        }
    }
    visitNursery(dt);
    const bool seekingCover=chasing || std::any_of(school.begin(),school.end(),[](const auto& m){return m.dodge>0;});
    const int cover=seekingCover?thickest():-1;
    const bool scattering=farewell.scattering();
    const bool trimming=job.action==Action::Trim;
    const int cut=trimming?location(job.zone).x:0;
    bool consumed=false;
    for(int j=0;j<12;++j) if(s.age[j]>10) {
        auto& m=school[j];
        float tx=goal[j].x,ty=goal[j].y;
        // Neighbours coast at different times, even on a shared course.
        const float pulse=std::sin(elapsed*(3.10f+.215f*(j%5))+j*2.4f);
        const float age=std::clamp((s.age[j]-11.f)/(Shoal::adult-11),0.f,1.f);
        const float stride=.8f+.2f*age;
        const float gapX=tx-m.x,gapY=ty-m.y;
        const float gap2=gapX*gapX+gapY*gapY;
        // Pause near the shoal, then catch up over a longer stroke if left behind.
        const float catchUp=gap2/(gap2+24*24);
        float pace=15.f+j%6+2.6f*pulse+13.f*catchUp;
        float response=.22f+.045f*(j%5)-.065f*pulse;
        bool burst=false;
        m.dodge=std::max(0.f,m.dodge-dt);
        const int hunter=pursuitBy[j]-1;
        const bool fleeing=hunter>=0 || (m.dodge>0 && !startled && !crumbs.active && care.oxygen>=28);
        if(hunter>=0 && hunts[hunter].intake>0) {
            // Keep the original contact point for interpolation. The tail
            // keeps moving until the lips occlude it.
            m.phase=std::fmod(m.phase+dt*13.f,6.2831853f);
            continue;
        }
        m.z=.36f+.27f*std::sin(.195f*elapsed+.37f*j);
        const auto& flight=flights[8+j];
        const bool alarm=startled>0 && startled<=1.1f-flight.delay && care.oxygen>=28;
        const bool feeding=crumbs.active && !alarm && !fleeing;
        const int visiting=visit.rank(j);
        if(fleeing) {
            const auto& rock=eco.places[3];
            const auto distance=[&](Scenery p){return std::abs(m.x-p.x)+std::abs(m.y-p.y+9);};
            const bool usePlant=cover>=0 && growth(cover)>=35 && !Garden::floating(species(cover)) &&
                                distance(location(cover))<distance(rock);
            const auto p=usePlant?location(cover):eco.places[3];
            tx=p.x;ty=p.y-9;burst=true;response=.08f;
            // One escape stroke, then a sustained run to shelter. A close
            // dodge after slipping free has its own, stronger impulse.
            if(m.dodge>0) pace=42.f+41.f*(m.dodge/.85f);
            else {
                const auto& h=hunts[hunter];
                const float since=s.mode==1?h.age:h.age-h.sprangAt;
                const float kick=std::max(0.f,1.f-since/.52f);
                pace=(s.mode==1?29.f:43.f)+31.f*kick;
                // Break away from the approaching shoulder first. Swimming
                // straight to the cave can send the prey through the hunter.
                if(kick>0) {
                    const auto& danger=motion[hunter];
                    const float dx=m.x-danger.x,dy=m.y-danger.y;
                    const float range=std::max(1.f,std::sqrt(dx*dx+dy*dy));
                    const float route=distance(p);
                    tx+=kick*(m.x+route*dx/range-tx);
                    ty+=kick*(m.y+route*dy/range-ty);
                }
            }
        } else if(alarm) {
            // Burst away from the tap, then ease back onto the group's course.
            tx=flight.x;ty=flight.y;
            const float time=std::clamp(1.1f-flight.delay-startled,0.f,1.f);
            pace=flight.speed*(1-.52f*time*time);response=.065f+.085f*time;burst=true;
        } else if(feeding) {
            tx=crumbs.x;ty=crumbs.y;
            if(j!=diner) {tx+=offset[j].x;ty+=14+.7f*offset[j].y;}
            burst=j==diner;
            pace=burst?46.f+.12f*(90-s.energy):24.f+j%4;response=burst?.11f:.17f;
        } else if(visiting>=0) {
            const auto rock=visit.rock;
            const float side=rock.x<120?1.f:-1.f;
            if(visiting) {
                // Wait to one side of the entrance rather than covering the eggs.
                tx=rock.x+side*(visiting==1?19:35)+3*pulse;
                ty=rock.y-(visiting==1?21:32)+2*std::sin(elapsed*1.6f+j);
                pace=19.f+2*pulse;response=.23f;
            } else if(visit.phase==CaveVisit::Leave) {
                tx=rock.x-side*15;ty=rock.y-36;
                pace=26.f+3*pulse;response=.14f;
            } else {
                const bool inside=visit.phase==CaveVisit::Inside;
                tx=rock.x+(inside?2.5f*std::sin(elapsed*1.4f+j):0);
                ty=rock.y-8+(inside?.8f*pulse:0);
                pace=inside?4.f:23.f+2.5f*pulse;response=.17f;
            }
        } else if(!scattering || care.oxygen<28 || care.rest) {
            // Independently tread water only when close to the group.
            const float pressure=avoid[j].x*avoid[j].x+avoid[j].y*avoid[j].y;
            const float hold=std::max(0.f,1-gap2/256.f)*
                std::max(0.f,3*std::sin(elapsed*(.72f+.025f*(j%5))+j*2.4f)-2)/(1+.16f*pressure);
            pace*=(1-.87f*hold)*(care.rest || !illuminated?.64f:1.f);
            response+=.34f*hold;
        } else {
            // Only nearby fish flinch. Stagger the wave, then let the same
            // steering and separation forces ease them back into formation.
            for(const auto& wave:farewell.waves) {
                if(wave.age>=1.8f) continue;
                const float dx=m.x-wave.x,dy=m.y-wave.y;
                const float distance=std::sqrt(dx*dx+dy*dy);
                const float time=wave.age-distance*.002f-.025f*(j%4);
                if(distance<88 && time>0 && time<1.45f) {
                    const float ease=std::clamp((1.45f-time)/.95f,0.f,1.f);
                    const float weight=ease*ease*(3-2*ease)*std::min(1.f,(88-distance)/35.f);
                    const float scale=42.f/std::max(4.f,distance);
                    tx+=(m.x+(distance>3?dx*scale:(j%2?32.f:-32.f))-tx)*weight;
                    ty+=(m.y+(distance>3?dy*scale:(j%3?20.f:-20.f))-ty)*weight;
                    pace+=41.f*weight;response+=(.095f-response)*weight;burst=weight>.45f;
                    break;
                }
            }
        }
        if(visiting!=0 && !fleeing && !(feeding && j==diner)) {
            tx+=std::clamp(avoid[j].x,-13.f,13.f);
            ty+=std::clamp(avoid[j].y,-9.f,9.f);
        }
        if(trimming && (std::abs(m.x-cut)<24 || std::abs(tx-cut)<24)) {
            tx=cut+(cut<60 || (cut<=180 && m.x>=cut)?34.f:-34.f);
            ty=94+offset[j].y;pace=45.f;response=.12f;burst=true;
        }
        m.swim(std::clamp(tx,14.f,226.f),std::clamp(ty,surface,194.f),
               pace*stride*m.projection(),dt,response,surface,burst);
        // Recede into the darker water just in front of the stone arch.
        m.z+=(.63f-m.z)*caveDepth(m.x,m.y);
        if(crumbs.active && std::abs(m.x-crumbs.x)<6 && std::abs(m.y-crumbs.y)<6) consumed=true;
    }
    if(consumed) {
        crumbs.active=false;record(Action::Nursery,s.energy,std::min(100,s.energy+28),7,true);s.energy=std::min(100,s.energy+28);s.meal=90;
        signal(Action::Feed);addDirt(crumbs.x,1);
    }
}
float intakeGap(int slot,const Swimmer& m) const {
    const int growth=state.stock[slot].growth;
    if(care.fish[slot].design) return 2.6f*m.projection();
    return 3.4f*mouthProfiles[eco.genes[slot].shape].gape*Snout::width(growth,eco.genes[slot].shape)*m.projection()/54.f;
}
void mouthContact(float dt) {
    for(int i=0;i<int(hunts.size());++i) if(hunts[i].active()) bite(i,dt);
}
void bite(int hunter,float dt) {
    if(!targetValid(hunter)) {stopHunt(hunter,true);return;}
    auto& h=hunts[hunter];
    const auto prey=h.prey;
    auto& intake=h.intake;
    const auto& m=motion[hunter];auto p=school[prey];
    auto& s=lagoon.shoal;
    if(!intake) {
        if(m.direction*m.turn<.84f) return;
        const auto lip=lipAt(hunter,m);
        const float ahead=(p.x-m.visualX()-lip.dx)*m.direction;
        // Contact depends on the visible end of the prey, its depth and
        // the mouth. A tail-first approach must not count as a head-on bite.
        const float size=p.scale(s.age[prey]);
        const float range=size*p.extent(m.direction)+1.25f;
        const float halfGap=.5f*intakeGap(hunter,m);
        if(ahead< -std::max(1.5f,4.f*size) || ahead>(s.mode==1?std::min(5.f,range):range) ||
           std::abs(m.visualY()+lip.dy+ahead*m.pitch-p.y)>3.25f*size+halfGap+.5f) return;
        // Solid cover has already excluded the target. At open-water
        // contact, shoal condition and hunter effort only tilt juvenile odds.
        const auto& pounce=intent[hunter].traits;
        int escape=(int(s.energy)-60)/12+(110-pounce.bold-pounce.energy)/20;
        if(s.mode==1 || s.slipsAway(prey,h.id,escape)) {
            school[prey].dodge=.85f;stopHunt(hunter,true);return;
        }
        intake=.001f;
        return;
    }
    if(s.mode!=2 || m.turn*m.direction<.78f) {stopHunt(hunter,true);return;}
    intake+=dt/gulpSeconds;
    if(intake<1) return;
    // Signal the scene only on the same frame that commits the catch.
    const auto lip=lipAt(hunter,m);
    farewell.start(hunter,m.visualX()+lip.dx,m.visualY()+lip.dy,lagoon.farewellMusic());
    s.capture(prey,h.id);school[prey]={};
    auto& f=state.stock[hunter];f.fullness=std::min(100,f.fullness+25);
    mealFor(h.id);
    f.digestion=24;signal(Action::Feed);stopHunt(hunter);
}
int groupStatus() const {
    const auto& s=lagoon.shoal;
    if(!s.enabled) return 0;
    if(!safeWater()) return 1;
    if(needsParents()) return 2;
    const int hunter=leadHunter();
    if(hunter>=0 && s.mode==2) return huntActivity(hunter)==Activity::Stalk?7:8;
    if(s.fish() && s.energy<35) return 3;
    if(s.eggs()) return 4;
    if(visit.count) return 10;
    if(s.mode!=2) return 5;
    bool adult=false;
    for(const auto& fish:state.stock) if(fish.life==Life::Fish && fish.growth>=65) {
        adult=true;
        if(Shoal::huntPerMillion(fish.fullness)) return 5;
    }
    if(adult) return 6;
    return 9;
}
const char* layoutPreset(int id) {
    if(job.action==Action::Trim) return "wait";
    if(caveBusy()) return "shelter";
    for(int i=0;i<Garden::capacity;++i) if(planted(i) && occupiedRoot(i)) return "shelter";
    if(id==2) {
        for(auto& p:eco.places) p.x=240-p.x;
        for(auto& r:lagoon.garden.extra) r.place.x=240-r.place.x;
    } else {
        eco.places=Ecosystem{}.places;
        constexpr uint8_t positions[][5]={{56,118,210,84,174},{28,54,201,80,176}};
        for(int i=0;i<Garden::capacity;++i) soil(i)={positions[id][i],199};
    }
    care.gardenX=std::clamp<int>(eco.places[1].x,45,175);
    ++lagoon.garden.revision;eco.award(10);return "ok";
}


bool plantAvailable(int seed,int zone=-1) {
    for(int x=32;x<=208;x+=22) if((zone<0 || x/80==zone) &&
        gardenEdit(0,seed,{uint8_t(x),199})==std::string_view("ok")) return true;
    return false;
}
bool localCare(int id) {
    if(id<4) return fishGroup(id);
    if(id==4) return feedGroup();
    if(id==5) return rescueGroup();
    if(id==6) return sweep(Action::Wipe);
    if(id==7) return sweep(Action::Leaves);
    if(id==8) {
        int pick=thickest();return pick>=0 && start(Action::Trim,pick);
    }
    if(id==9) return plantAvailable(0);
    constexpr Action service[]={Action::Air,Action::Heat,Action::Cool,Action::Filter,Action::Rinse,Action::Exchange,Action::Refill};
    return id>=10 && id<17 && start(service[id-10]);
}
