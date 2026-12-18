// SPDX-License-Identifier: MIT
#pragma once
#include "live.hpp"
#include "performers.hpp"
#include "care_scene.hpp"
#include <cstdio>
#include <string_view>

namespace band::play {
// Commands are flat ASCII fields. No remote script, URL, file, or recursive parser.
constexpr size_t requestLimit=1536, replyLimit=16384;
inline int digit(char c) {return c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:-1;}
inline bool decode(std::string_view hex,void* destination,size_t size) {
    if(hex.size()!=2*size) return false;
    auto* out=static_cast<uint8_t*>(destination);
    for(size_t i=0;i<size;++i) {
        int a=digit(hex[2*i]),b=digit(hex[2*i+1]);
        if(a<0 || b<0) return false;
        out[i]=(a<<4)|b;
    }
    return true;
}
inline int occupied(const Tank& t,int id) {
    for(int i=0;i<8;++i) if(t.care.fish[i].design==id+1) return i;
    return -1;
}
inline bool artworkResting(const Tank& tank,int number) {
    return std::any_of(tank.refuge.begin(),tank.refuge.end(),[&](const auto& fish) {
        return fish.fish.life==Life::Fish && fish.resident.design==number+1;
    });
}
inline const char* storeText(Tank& tank,FloatingText word) {
    auto& collection=tank.floatingText;
    for(auto& slot:collection.items) {
        if(slot.id) continue;
        word.id=collection.nextId();
        slot=word;tank.textDirty=true;
        return "ok";
    }
    return "textfull";
}
inline const char* addText(Tank& tank,std::string_view value) {
    const auto end=value.find(',');
    if(end!=9) return "invalid";
    for(char c:value.substr(0,5)) if(c<'0' || c>'9') return "invalid";
    const auto split=value.find(',',end+1);
    if(split==value.npos || split-end-1>textBytes*2 || (split-end-1)%2) return "invalid";
    FloatingText word{};
    word.size=value[0]-'0';word.color=value[1]-'0';word.style=value[2]-'0';
    word.font=value[3]-'0';word.layout=value[4]-'0';
    if(word.font>=2) return "invalid";
    word.length=(split-end-1)/2;
    if(!decode(value.substr(5,2),&word.width,1) ||
       !decode(value.substr(7,2),&word.height,1) || word.bytes()>word.mask.size() ||
       !decode(value.substr(end+1,split-end-1),word.content.data(),word.length) ||
       !decode(value.substr(split+1),word.mask.data(),word.bytes()) || !word.valid()) return "invalid";
    return storeText(tank,word);
}
inline const char* addHandwriting(Tank& tank,std::string_view value) {
    if(value.size()<4 || value[3]!=',') return "invalid";
    const int tier=digit(value[0]);
    const auto points=value.substr(4);
    if(tier<0 || tier>=int(creativeWidths.size()) || points.size()%6 ||
       points.size()/6<2 || points.size()/6>FloatingText::maxHandPoints) return "invalid";
    FloatingText word{};
    word.font=FloatingText::handwriting;word.size=tier;word.width=creativeWidths[tier];
    constexpr std::string_view label="手写字";
    std::copy(label.begin(),label.end(),word.content.begin());
    word.length=label.size();word.mask[0]=points.size()/6;
    if(!decode(value.substr(1,2),&word.height,1) ||
       !decode(points,word.mask.data()+1,points.size()/2) || !word.valid()) return "invalid";
    return storeText(tank,word);
}
inline const char* removeText(Tank& tank,std::string_view value) {
    uint8_t bits[4];
    if(!decode(value,bits,sizeof(bits))) return "invalid";
    uint32_t id=0;
    for(uint8_t byte:bits) id=(id<<8)|byte;
    if(!id) return "invalid";
    for(auto& word:tank.floatingText.items) {
        if(word.id!=id) continue;
        word={};tank.textDirty=true;
        return "ok";
    }
    return "changed";
}
// The confirmation and the actual exchange must identify the same resident.
inline int exchangeSlot(const Tank& t) {
    for(int i=int(t.state.stock.size())-1;i>=0;--i)
        if(t.state.stock[i].life==Life::Fish && !t.care.fish[i].design) return i;
    return -1;
}
inline const char* visit(Tank& t,int id,bool swap) {
    if(artworkResting(t,id)) return "wait";
    int pos=occupied(t,id);
    if(pos>=0) {
        if(!swap) return "busy";
        t.eco.visitors[id]=t.eco.genes[pos];
        t.eco.genes[pos]=t.eco.held[id];t.eco.held[id]={};
        t.journal.guests[id]=t.care.fish[pos];
        t.guests[id]=t.state.stock[pos];
        t.returnedHome(t.eco.genes[pos].id);
        t.state.stock[pos]=t.reserve[id];t.care.fish[pos]=t.reserveInfo[id];
        t.reserve[id]={};t.reserveInfo[id]={};
    } else {
        for(int i=0;i<8;++i) if(t.state.stock[i].life==Life::Empty) {pos=i;break;}
        if(pos<0 && swap) {
            pos=exchangeSlot(t);
            if(pos>=0) {
                t.eco.held[id]=t.eco.genes[pos];t.reserve[id]=t.state.stock[pos];t.reserveInfo[id]=t.care.fish[pos];
            }
        }
        if(pos<0) return "stored";
        auto& visitor=t.eco.visitors[id];
        if(!visitor.id) visitor={t.nextFishId(),0,0,uint8_t(id),uint8_t(id),0,uint8_t(id),1,uint8_t(pos%3)};
        t.eco.genes[pos]=visitor;visitor={};
        t.state.stock[pos]=t.guests[id].life==Life::Fish?t.guests[id]:Tank::fry();t.guests[id]={};
        t.care.fish[pos]=t.journal.guests[id];t.journal.guests[id]={};
        t.care.fish[pos].design=id+1;t.care.fish[pos].settling=120;
        if(t.history(t.eco.genes[pos].id)) t.returnedHome(t.eco.genes[pos].id);
        else t.diary(t.eco.genes[pos].id);
        t.motion[pos]={120,95,1};
        t.signal(Action::Rescue);
    }
    t.vacate(pos);
    return "ok";
}
inline const char* apply(Tank& t,std::string_view input,Live* live=nullptr) {
    auto sep=input.find(',');
    if(sep==input.npos || input.size()>requestLimit) return "invalid";
    auto cmd=input.substr(0,sep),arg=input.substr(sep+1);
    if(cmd=="word") return addText(t,arg);
    if(cmd=="handword") return addHandwriting(t,arg);
    if(cmd=="unword") return removeText(t,arg);
    if(cmd=="draw") {
        auto split=arg.find(',');
        if(split==arg.npos || !split || split>48 || split%2) return "invalid";
        auto points=arg.substr(split+1);
        Sketch sketch;
        static_assert(sizeof(Point)==3);
        if(points.size()>sketch.path.size()*6 || points.size()%6 ||
           !decode(arg.substr(0,split),sketch.name,split/2) || !decode(points,sketch.path.data(),points.size()/2))
            return "invalid";
        sketch.size=points.size()/6;
        if(!sketch.valid() || std::strlen(sketch.name)!=split/2) return "invalid";
        for(int id=0;id<4;++id) if(!t.album.drawings[id].size) {
            t.album.drawings[id]=sketch;t.albumDirty=true;t.eco.award(1);
            return visit(t,id,false);
        }
        return "full";
    }
    // Optimistic versioning keeps two gardeners from operating on a new occupant.
    if(cmd=="eco") {
        uint32_t q[5]={};
        for(int i=0;i<5;++i) {
            auto stop=arg.find(',');
            if((stop==arg.npos)!=(i==4)) return "invalid";
            auto word=arg.substr(0,stop);
            if(word.empty() || word.size()>10) return "invalid";
            for(char c:word) {
                if(c<'0'||c>'9' || q[i]>(UINT32_MAX-unsigned(c-'0'))/10) return "invalid";
                q[i]=10*q[i]+unsigned(c-'0');
            }
            if(i!=4) arg.remove_prefix(stop+1);
        }
        if(q[0]!=t.lagoon.garden.revision) return "changed";
        if(q[1]>12 || q[2]>11 || q[3]>216 || q[4]>202) return "invalid";
        int op=q[1],id=q[2];
        Scenery p{uint8_t(q[3]),uint8_t(q[4])};
        if(op<=4) {
            if(!p.valid()) return "invalid";
            return t.gardenEdit(op,id,p);
        }
        if(op==5) return t.fishGroup(id)?"ok":"invalid";
        if(op==12 && !id) return t.placeEggs()?"ok":"clear";
        if(op==6 || op==7) {
            if(!(op==6?t.feedGroup():t.rescueGroup())) return "clear";
        } else if(op==11 && id<2) {t.journal.replant=id;t.patrol=1;}
        else if(op==8 && id<3) t.lagoon.diet=id;
        else if(op==9 && id>=3 && id<6 && p.valid()) {
            if(t.job.action==Action::Trim) return "wait";
            if(id==3 && t.caveBusy()) return "shelter";
            if(id==3) for(int i=0;i<Garden::capacity;++i)
                if(Garden::attached(t.species(i)) && t.occupiedRoot(i)) return "shelter";
            t.eco.places[id]=p;t.eco.award(10);
        } else if(op==10 && id<3) {
            return t.layoutPreset(id);
        } else return "invalid";
        ++t.lagoon.garden.revision;return "ok";
    }
    if(cmd=="move") {
        // Fixed-width decimal fields: object, x, y. Reject clipped or partial updates.
        if(arg.size()!=7) return "invalid";
        for(char c:arg) if(c<'0' || c>'9') return "invalid";
        auto number=[&](unsigned i){return (arg[i]-'0')*100+(arg[i+1]-'0')*10+arg[i+2]-'0';};
        int id=arg[0]-'0',x=number(1),y=number(4);
        if(id>=6 || x<24 || x>216 || y<162 || y>202) return "invalid";
        if(t.job.action==Action::Trim) return "wait";
        if(id<3) return std::string_view(t.gardenEdit(1,id,{uint8_t(x),uint8_t(y)}))=="ok"?"ok":"wait";
        if(id==3 && t.caveBusy()) return "wait";
        if(id==3) for(int i=0;i<Garden::capacity;++i)
            if(Garden::attached(t.species(i)) && (t.job.action==Action::Trim || t.occupiedRoot(i))) return "wait";
        ++t.lagoon.garden.revision;t.eco.places[id]={uint8_t(x),uint8_t(y)};
        t.eco.award(10);return "ok";
    }
    if(live && cmd=="prism") {
        // Saved view followed by replacement. Never clobber an in-progress local
        // calibration or a more recent change from a different browser.
        if(arg.size()!=14 && arg.size()!=16) return "invalid";
        if(arg.size()==16 && (arg[14]>'1' || arg[15]>'1')) return "invalid";
        for(char c:arg) if(c<'0' || c>'9') return "invalid";
        auto pair=[&](int i){return (arg[i]-'0')*10+arg[i+1]-'0';};
        auto unpack=[&](int i){return PrismView{uint8_t(arg[i]-'0'),uint8_t(pair(i+1)),
                                                int8_t(pair(i+3)-20),int8_t(pair(i+5)-20)};};
        const auto previous=unpack(0),next=unpack(7);
        auto& ui=live->ui;
        if(ui.controls.round || !previous.valid() || !next.valid()) return "invalid";
        if(ui.page==Page::Prism || std::memcmp(&previous,&ui.prismView,sizeof(previous))) return "changed";
        if(arg.size()==16) {
            if(t.journal.profile!=arg[14]-'0') return "changed";
            t.journal.profile=arg[15]-'0';
        }
        ui.prismView=next;t.rememberView(next);
        return "ok";
    }
    int tapY=45;
    if(cmd=="knock") {
        const auto split=arg.find(',');
        if(split!=arg.npos) {
            const auto y=arg.substr(split+1);
            if(y.empty() || y.size()>3) return "invalid";
            tapY=0;
            for(char ch:y) {if(ch<'0' || ch>'9') return "invalid";tapY=tapY*10+ch-'0';}
            if(tapY>=240) return "invalid";
            arg=arg.substr(0,split);
        }
    }
    int n=0;
    if(arg.empty() || arg.size()>3) return "invalid";
    for(char c:arg) {if(c<'0' || c>'9') return "invalid";n=n*10+c-'0';}
    if(live) {
        auto& ui=live->ui;
        if(cmd=="autoDance" && n<=1) {t.setAutoDance(n!=0);return "ok";}
        if(cmd=="farewell" && n<=1) {t.setFarewell(n!=0);return "ok";}
        if(cmd=="volume" && n<=maxVolume) {ui.volume=n;ui.soundOn=n>0;return "ok";}
        if(cmd=="sound" && n<=1) {
            ui.soundOn=n;
            if(n && !ui.volume) ui.volume=defaultVolume;
            return "ok";
        }
        if(cmd=="lamp" && n<=2) {t.state.lamp=n;return "ok";}
        if(cmd=="city" && n<cityCount+int(live->net.custom) && live->selectCity) {
            if(!live->selectCity(n)) return "save";
            t.state.city=n;
            return "ok";
        }
    }
    if(cmd=="feed" && n<240) return t.feed(n)?"ok":"wait";
    if(cmd=="knock" && n<240) {
        if(t.care.rest || t.startled>0) return "wait";
        t.splash(n,tapY);t.tapped=true;
    } else if(cmd=="toys" && n<2) t.setToyEnabled(n!=0);
    else if(cmd=="toy" && n<3) {
        if(!t.toyEnabled()) return "changed";
        t.chooseToy(n);
    }
    else if(cmd=="auto" && n<2) t.setAuto(n);
    else if(cmd=="garden" && n>=45 && n<=175) {
        auto p=t.location(1);p.x=n;
        return std::string_view(t.gardenEdit(1,1,p))=="ok"?"ok":"wait";}
    else if(cmd=="reset" && n==0) {
        if(t.job.action==Action::Trim) return "wait";
        return std::string_view(t.layoutPreset(0))=="ok"?"ok":"wait";}
    else if(cmd=="skin" && n<2) t.eco.setNeon(n);
    else if(cmd=="admit" && (n==mantaKind || n==jellyKind)) return t.admit(n)?"ok":"occupied";
    else if(cmd=="theme" && n<4) {
        if(!t.eco.unlocked(n)) return "locked";
        t.eco.theme=(t.eco.neon()?Ecosystem::neonBit:0)|n;
    } else if(cmd=="spot" && n<36) {
        int z=n/12,cell=n%12;
        if(!t.eco.plants[z].cells[cell]) return "clear";
        if(!t.start(Action::Wipe,z,-1,cell)) return "wait";
    } else if(cmd=="sweep" && (n==int(Action::Wipe) || n==int(Action::Vacuum) || n==int(Action::Leaves))) {
        if(t.job.action!=Action::Idle) return "wait";
        if(!t.sweep(Action(n))) return "clear";
    } else if((cmd=="refuge" && n<8) || cmd=="welcome") {
        // The tens digit names the newcomer, the units digit the chosen
        // resident. Validate everything before moving either fish. A single
        // guarded dispatch publishes both changes with one roster revision.
        const int kind=cmd=="welcome"?n/10:0;
        if(cmd=="welcome") {
            n%=10;
            if((kind!=mantaKind && kind!=jellyKind) || n>=8) return "invalid";
            if(t.count(Life::Empty)) return "changed";
        }
        if(t.state.stock[n].life!=Life::Fish || t.count(Life::Fish)<=2) return "wait";
        auto it=std::find_if(t.refuge.begin(),t.refuge.end(),[](const auto& r){return r.fish.life==Life::Empty;});
        if(it==t.refuge.end()) return "occupied";
        t.restFor(t.eco.genes[n].id);
        *it={t.state.stock[n],t.care.fish[n],t.eco.genes[n]};
        t.state.stock[n]={};t.care.fish[n]={};t.eco.genes[n]={};
        t.vacate(n);
        // With a previously full roster, the seat just vacated is the
        // only possible destination and the species is already checked.
        if(kind) t.admit(kind);
    } else if(cmd=="return" && n<int(t.refuge.size()) && t.refuge[n].fish.life==Life::Fish) {
        int slot=-1;
        for(int i=0;i<8;++i) if(t.state.stock[i].life==Life::Empty) {slot=i;break;}
        if(slot<0) slot=exchangeSlot(t);
        if(slot<0) return "occupied";
        auto& v=t.refuge[n];std::swap(t.state.stock[slot],v.fish);
        std::swap(t.care.fish[slot],v.resident);std::swap(t.eco.genes[slot],v.gene);
        if(v.fish.life==Life::Fish) t.restFor(v.gene.id);
        t.returnedHome(t.eco.genes[slot].id);
        t.care.fish[slot].settling=60;
        t.vacate(slot);
    }
    else if(cmd=="decor" && n<3 && (n<2 || t.care.found>=3)) t.care.decor=n;
    else if(cmd=="song" && n<3) {
        if(!t.enqueue(n)) return "wait";
    } else if(cmd=="shell" && n<3) {
        if(n!=t.care.shell) return "miss";
        t.shells=t.foundShells();
        Ecosystem::increment(t.shells);
        t.care.found=std::min<uint32_t>(255,t.shells);
        t.care.shell=(n+1+(t.state.seconds%2))%3;
        if(t.care.found>=3) t.eco.award(0);
        if(!(t.journal.task&Tank::plantTask)) t.eco.mission(2);
    } else if(cmd=="visit" && n<4 && t.album.drawings[n].size) return visit(t,n,true);
    else if(cmd=="erase" && n<4 && t.album.drawings[n].size && occupied(t,n)<0) {
        if(artworkResting(t,n)) return "wait";
        t.album.drawings[n]={};t.guests[n]={};t.journal.guests[n]={};t.eco.visitors[n]={};t.albumDirty=true;
    } else if((cmd=="wipe" || cmd=="trim" || cmd=="leaves" || cmd=="vacuum") && n<3) {
        Action a=cmd=="wipe"?Action::Wipe:cmd=="trim"?Action::Trim:cmd=="leaves"?Action::Leaves:Action::Vacuum;
        if(!t.metric(a,n) || (a==Action::Trim && t.metric(a,n)<=48)) return "clear";
        if(!t.start(a,n)) return "wait";
    } else if(cmd=="service" && n>=int(Action::Heat) && n<=int(Action::Refill) && n!=int(Action::Vacuum)) {
        if(t.job.action!=Action::Idle) return "wait";
        if(!t.start(Action(n))) return "clear";
    } else return "invalid";
    return "ok";
}
// Only numbers, hex and fixed firmware strings reach the JSON response.
// The HTTP boundary accepts no anonymous slot operations. The inner apply()
  // also serves synchronous, local game actions which have no stale client.
 inline const char* dispatch(Tank& t,std::string_view input,Live* live=nullptr) {
     if(input.size()>requestLimit) return "invalid";
     const auto name=input.substr(0,input.find(','));
     // Old clients send a bare track number. A retry from a new client
     // carries the same nonce even if the original reply never arrived.
     if(name=="song" && input.find('@')!=input.npos) {
         const bool guarded=input.size()==40 && input[23]==':';
         if(!live || (!guarded && input.size()!=23) || input[6]!='@' || input[5]<'0' || input[5]>'2') return "invalid";
         auto hex64=[](std::string_view bytes,uint64_t& value) {
             for(char ch:bytes) {
                 const int nibble=digit(ch);
                 if(nibble<0) return false;
                 value=(value<<4)|uint64_t(nibble);
             }
             return true;
         };
         uint64_t token=0,ticket=0;
         if(!hex64(input.substr(7,16),token) || !token) return "invalid";
         auto& ui=live->ui;
         if(guarded) {
             if(!hex64(input.substr(24),ticket)) return "invalid";
             if(uint32_t(ticket>>32)!=live->net.play.session) return "changed";
         }
         const auto song=uint8_t(input[5]-'0');
         for(const auto& item:ui.receipts)
             if(item.id==token) return item.song==song?"ok":"changed";
         // A receipt can be safely replayed while it is cached. Beyond
         // that window an old request must never become a new queue entry.
         if(guarded && uint32_t(ui.nextReceipt-uint32_t(ticket))>=ui.receipts.size()) return "changed";
         if(!t.enqueue(song)) return "wait";
         ui.receipts[ui.nextReceipt++%ui.receipts.size()]={token,song};
         return "ok";
     }
     if(name=="trim") return "changed"; // Trim follows the garden revision via eco.
     if(name=="move" || name=="garden" || name=="reset") return "changed";
     if(name!="welcome" && name!="admit" && name!="refuge" && name!="return" && name!="visit" && name!="erase" &&
        name!="draw" && name!="word" && name!="handword")
         return apply(t,input,live);
     const auto split=input.rfind('@');
     if(split==input.npos || input.size()-split!=9) return "changed";
     uint32_t expected=0;
     for(char ch:input.substr(split+1)) {
         int n=digit(ch);
         if(n<0) return "invalid";
         expected=(expected<<4)|uint32_t(n);
     }
     if(expected!=t.roster) return "changed";
     const char* result=apply(t,input.substr(0,split),live);
     if(std::string_view(result)=="ok" || std::string_view(result)=="stored") {
         ++t.roster;
         t.habitatsChanged();
     }
     return result;
 }
 inline bool needsSave(std::string_view packet,std::string_view result) {
    const auto name=packet.substr(0,packet.find(','));
    return (result=="ok" || result=="stored") && name!="song" && name!="knock";
}
struct Writer {
    char* data;
    size_t room;
    template<class... Args> void put(const char* fmt,Args... args) {
        if(!room) return;
        int written=std::snprintf(data,room,fmt,args...);
        if(written<0 || size_t(written)>=room) {room=0;return;}
        data+=written;room-=written;
    }
    void put(const char* text) {
        const auto n=std::strlen(text);
        if(n>=room) {room=0;return;}
        std::memcpy(data,text,n+1);data+=n;room-=n;
    }
    void hex(const void* src,size_t length) {
        if(room<=length*2) {room=0;return;}
        constexpr char digits[]="0123456789abcdef";
        auto p=static_cast<const uint8_t*>(src);
        while(length--) {*data++=digits[*p>>4];*data++=digits[*p++&15];room-=2;}
    }
};
// The LCD and the web canvas use the same drawing routines. Each record
// contains an opcode, RGB565, and two x/y pairs (plus one for triangles).
// Signed y allows equipment to enter from above the waterline.
struct WebArt {
    struct Pen {
        Writer& w;
        int dx=0,dy=0;
        void point(int x,int y) {
            const uint8_t xy[]={uint8_t(x),uint8_t(uint16_t(y)>>8),uint8_t(y)};
            w.hex(xy,sizeof(xy));
        }
        void start(int op,Color color,int x,int y) {
            const uint8_t bytes[]={uint8_t(op),uint8_t(color>>8),uint8_t(color)};
            w.hex(bytes,sizeof(bytes));point(x+dx,y+dy);
        }
        void drawCircle(int x,int y,int r,Color color) {start(2,color,x,y);point(r,r);}
    } pen;
    WebArt translated(int x,int y) const {return {{pen.w,pen.dx+x,pen.dy+y}};}
    void rect(int x,int y,int w,int h,Color color) {pen.start(0,color,x,y);pen.point(w,h);}
    void oval(int x,int y,int rx,int ry,Color color) {pen.start(1,color,x,y);pen.point(rx,ry);}
    void tri(int x,int y,int u,int v,int a,int b,Color color) {
        pen.start(3,color,x,y);pen.point(u+pen.dx,v+pen.dy);pen.point(a+pen.dx,b+pen.dy);
    }
    void line(float x,float y,float u,float v,Color color,float width=1) {
        pen.start(4+int(std::round(width*4)),color,std::lround(x),std::lround(y));
        pen.point(std::lround(u)+pen.dx,std::lround(v)+pen.dy);
    }
};
// The band stays inside a 240 px frame. Pack a palette index and a
// brush in one byte, followed by two points or a centre and two radii.
// Half-pixel radii preserve small features. Tool vectors keep signed Y.
inline void bandStroke(void* context,concert::Ink color,concert::Brush brush,
                       float x,float y,float a,float b) {
    const auto px=[](float v){return uint8_t(v+.5f);};
    const int scale=brush==concert::Oval?2:1;
    const uint8_t record[]={uint8_t((color<<3)|brush),px(x),px(y),px(a*scale),px(b*scale)};
    static_cast<Writer*>(context)->hex(record,sizeof(record));
}
inline void bandScene(Writer& w,int pose,bool outline=false) {
    for(const auto ink:concert::palette) {
        const uint8_t pair[]={uint8_t(ink>>8),uint8_t(ink)};
        w.hex(pair,sizeof(pair));
    }
    concert::perform({&w,bandStroke},pose,0,outline);
}
inline void describeLive(Writer& w,const Tank& t,const Live& live) {
    const auto& ui=live.ui;
    const auto& net=live.net;
    const auto& weather=live.climate.weather;
    const auto& wind=weather.wind;
    const auto& sensor=live.climate.sensors;
    const auto prism=ui.prismView;
    w.put(R"(,"device":{"ms":%llu,"sceneMs":%lu,"volume":%d,"sound":%d,"gain":%d,"mic":%d,"autoDance":%d,"external":%d,)",
          static_cast<unsigned long long>(live.now),static_cast<unsigned long>(t.elapsed*1000.f),
          ui.volume,ui.soundOn,live.gain(t),ui.micReady,t.autoDanceEnabled(),live.followingMusic(t));
    w.put(R"("prism":[%d,%d,%d,%d],"round":%d,"editing":%d,"lamp":%d,"city":%d,"cities":[)",
          prism.mode,prism.inset,prism.dx,prism.dy,ui.controls.round,ui.page==Page::Prism,t.state.lamp,net.city);
    for(int i=0;i<cityCount+int(net.custom);++i) {
        auto name=i==customCity?net.customName:cities[i].name;
        w.put(i?",\"":"\"");w.hex(name,strnlen(name,sizeof(net.customName)));w.put("\"");
    }
    w.put(R"(],"weather":[%d,%d,%d,%d,%d,%d],"sensors":[%d,%d,%d,%d],"water":[%d,%d,%d,%d],)",
          int(weather.sky),weather.temperature10,weather.day,int(wind.speed*10),int(wind.gust*10),wind.from,
          sensor.lux,sensor.temperature10,sensor.cameraLevel,sensor.lightBias,int(t.water.strength*100),
          int(t.water.drift*100),int(t.water.surface(132)),int(t.toyY));
    w.put(R"("farewellMusic":%d,"farewell":%d,"marchMs":%d,)",t.lagoon.farewellMusic(),t.farewell.active(),farewellPosition(t));
    const int pose=live.pose(t);
    w.put(R"("wave":[%d,%d,%d],"lit":%d,"beam":%d,"status":"%s","pose":%d,"scene":")",
          int(t.water.phase*1000),int(t.water.heave*1000),int(t.water.surfaceDrop*10),t.lit(live.climate),int(t.beamBias),
          tankStatus(t,live.climate,pose),pose);
    WebArt art{{w}};
    const auto sceneRoom=w.room;
    if(pose>=0) bandScene(w,pose,t.eco.neon());
    const unsigned bandBytes=(sceneRoom-w.room)/2;
    if(t.job.action!=Action::Idle && !CleaningPass::handles(t.job.action)) careTools(art,t,0,0);
    const auto& log=live.audio;
    w.put(R"(","bandBytes":%u,"seq":%lu,"cues":[)",bandBytes,static_cast<unsigned long>(log.sequence));
    bool first=true;
    for(unsigned i=log.events.size();i>0;--i) {
        auto e=log.events[(log.sequence-i)%log.events.size()];
        if(e.sound==Sound::Silent || live.now-e.at>1500) continue;
        w.put("%s[%lu,%d,%d]",first?"":",",static_cast<unsigned long>(log.sequence-i+1),int(live.now-e.at),int(e.sound));
        first=false;
    }
    w.put("]}");
}
// A viewer supplies its own opaque tag. Scan only the inputs of the slow
// block, before formatting it. No shared cursor, cached JSON or heap buffer.
// Other fields (motion, audio, current conditions) are sent on every poll.
inline void detailTag(const Tank& t,const Live* live,char (&tag)[17]) {
    uint32_t a=2166136261u,b=live?live->net.play.session:0;
    const auto add=[&](const auto& value) {
        const auto* bytes=reinterpret_cast<const unsigned char*>(&value);
        for(size_t i=0;i<sizeof(value);++i) {
            a=(a^bytes[i])*16777619u;
            b=b*33u+bytes[i];
        }
    };
    add(t.journal);add(t.eco);
    for(const auto& r:t.refuge) add(r.gene.id);
    add(t.guests);add(t.reserve);
    add(t.care.bed);add(t.care.cursor);add(t.care.log);
    add(t.queued);add(t.waitingCount);add(t.waiting);
    add(t.deposits);add(t.album);add(t.lagoon.garden);add(t.lagoon.diet);
    add(t.carrying(t.transplant)?int(t.transplant):-1);
    std::snprintf(tag,sizeof(tag),"%08lx%08lx",static_cast<unsigned long>(a),static_cast<unsigned long>(b));
}
inline bool describe(const Tank& t,char* out,size_t capacity,const Live* live=nullptr,
                     const char* basis=nullptr) {
    Writer w{out,capacity};
    auto& h=t.care;const auto& e=t.eco;
    w.put(R"({"revision":%lu,"save":[%d,%lu],)",static_cast<unsigned long>(t.roster),
           t.saveStatus,static_cast<unsigned long>(t.savedAt));
    if(live) w.put(R"("ticket":"%08lx%08lx",)",static_cast<unsigned long>(live->net.play.session),
                   static_cast<unsigned long>(live->ui.nextReceipt));
    w.put(R"("tap":[%d,%d,%d,%d],)",int(t.knockAt),int(t.knockY),int(t.startled*1000),int(h.rest));
    w.put(R"("time":%lu,"auto":%d,"lamp":%d,"temp":%d,"oxygen":%d,"level":%d,"clog":%d,"waste":%d,"load":%d,)",
          static_cast<unsigned long>(t.state.seconds),h.automatic,t.lamp,h.water10,h.oxygen,h.level,h.clog,t.state.waste,h.dissolved);
    w.put(R"("wait":%d,"doing":"%s","toy":%d,"toyOn":%d,"ball":%d,"garden":%d,"decor":%d,"shell":%d,"found":%lu,"song":%d,"queue":%d,"fish":[)",
          h.mealWait,actionName(t.job.action),t.state.toy,t.toyEnabled(),int(t.toyX),h.gardenX,h.decor,h.shell,static_cast<unsigned long>(t.foundShells()),t.showTicks?t.song+1:0,t.queued);
    for(int i=0;i<8;++i) {
        auto& f=t.state.stock[i];auto& r=h.fish[i];auto m=t.motion[i];
        w.put("%s[%d,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%d,%d]",i?",":"",int(f.life),
              m.visualX(),m.visualY(),int(m.direction),f.fullness,f.growth,f.health,r.design,r.stress,r.lineage,r.settling,
              int(std::round(m.turn*100)),int(std::round(m.pitch*100)),int(std::round(m.finPhase*100)),
              m.visualVX,m.visualVY,m.finRate,int(t.bitePhase(i)*1000),int(std::round(m.z*1000)));
    }
    w.put("],\"food\":[");
    bool first=true;
    for(unsigned i=0;i<t.food.size();++i) {
        const auto& p=t.food[i];
        if(!p.active) continue;
        w.put("%s[%.2f,%.2f,%d,%d,%d]",first?"":",",p.x,p.y,p.eater<0?0:t.eco.genes[p.eater].id,
              int(p.pull*1000),int(i));first=false;
    }
    w.put(R"(],"tools":[%d,%d,%d,%d],"careClock":[%lu,%u])",
          int(t.job.action),t.job.action==Action::Trim?t.gardenZone(t.job.zone):t.job.zone,t.job.age,t.job.tile,static_cast<unsigned long>(t.startedJobs),
          unsigned(t.jobAge()*1000.f+.5f));
    const auto& pass=t.pass;
    w.put(R"(,"pass":[%d,%d,%d,%d,%d,%d],"strokes":[)",pass.tick,pass.duration(),pass.lastPickup,pass.pickupX,pass.pickupY,pass.removed);
    for(int i=0;i<pass.length;++i) {
        auto s=pass.strokes[i];w.put("%s[%d,%d,%d,%d,%d]",i?",":"",s.x,s.y,s.endX,s.endY,s.cell);
    }
    w.put(R"(],"pickups":")");
    const unsigned count=std::min<unsigned>(pass.pickupCount,pass.pickups.size());
    for(unsigned i=pass.pickupCount-count;i<pass.pickupCount;++i) {
        const auto& hit=pass.pickups[i%pass.pickups.size()];
        if(hit.tick+CleaningPass::rate<pass.tick) continue;
        const uint8_t bytes[]={uint8_t(hit.tick>>8),uint8_t(hit.tick),hit.target,hit.remaining};
        w.hex(bytes,sizeof(bytes));
    }
    w.put(R"(","falling":[)");first=true;
    for(auto p:t.droppings) if(p.active) {w.put("%s[%d,%d]",first?"":",",int(p.x),int(p.y));first=false;}
    w.put(R"(],"traits":[)");
    for(int i=0;i<8;++i) {
        auto g=e.genes[i];const auto nature=t.response(i);
        w.put("%s[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%u]",i?",":"",g.id,g.shape,g.pigment,g.mark,g.temper,
              g.generation,g.mother,g.father,int(t.activity[i]),g.home,nature.ratings(),nature.huntingDrive());
    }
    w.put(R"(],"refuge":[)");
    for(size_t i=0;i<t.refuge.size();++i) {auto r=t.refuge[i];w.put("%s[%d,%d,%d,%d,%d,%d,%d]",i?",":"",int(r.fish.life),r.gene.shape,r.gene.id,r.resident.design,
            r.fish.health,r.resident.stress,std::max(100-r.fish.health,int(r.resident.stress))*30);}
    w.put(R"(],"words":[)");
    first=true;
    for(size_t slot=0;slot<t.floatingText.items.size();++slot) {
        const auto& word=t.floatingText.items[slot];
        if(!word.id) continue;
        const auto pos=t.wordPose(slot);
        w.put(R"(%s[%lu,")",first?"":",",static_cast<unsigned long>(word.id));
        w.hex(word.content.data(),word.length);
        w.put(R"(",%d,%d,%d,%d,%d,%d,%d,%d,%d)",word.size,word.color,word.style,word.font,word.layout,
              word.width,word.height,int(pos.x*10),int(pos.y*10));
        if(word.handwritten()) {
            w.put(",\"");w.hex(word.mask.data()+1,word.pointCount()*3);w.put("\"");
        }
        w.put("]");
        first=false;
    }
    w.put("]");
    const auto& group=t.lagoon.shoal;
    const int lead=t.leadHunter();
    int unlocked=0;while(t.seedUnlocked(unlocked)) ++unlocked;
    w.put(R"(,"seeds":%d,"canPlaceEggs":%d,"nursery":[%d,%d],"shoal":[%d,%d,%d,%d,%d,%d,%d,%lu,%lu,%lu,%lu,%d,%d,%d,%d],"fry":[)",
          unlocked,t.canPlaceEggs(),group.nursery.wait,group.nursery.supplied,group.enabled?group.mode+1:0,group.fish(),group.occupied()-group.fish(),group.parents(),
          group.energy,group.plankton,group.hatchMinutes(),static_cast<unsigned long>(group.caught),
          static_cast<unsigned long>(group.escaped),static_cast<unsigned long>(group.hatched),
          static_cast<unsigned long>(group.admitted),group.meal,lead,lead<0?-1:int(t.hunts[lead].prey),t.groupStatus());
    if(group.enabled) for(int i=0;i<12;++i) {
        const auto& p=t.school[i];
        // Append the exit heading. At zero yaw it still tells the page
        // which way the tail trails, even on a newly connected client.
        w.put("%s[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]",i?",":"",group.age[i],int(p.x*10),int(p.y*10),
              p.yaw>=0?1:-1,int(p.turn()*100),int(p.vx*10),int(p.vy*10),int(p.phase*100),int(p.beat()*100),int(p.direction),int(std::round(p.z*1000)));
    }
    w.put(R"(],"crumb":%d)",t.crumbs.active?int(t.crumbs.y):0);
    // Retain the lead pair for old clients and send every active pair to
    // the current viewer. The hunter index resolves to the ID in traits.
    if(lead>=0) {
        if(t.hunts[lead].intake>0) w.put(R"(,"intake":%d)",int(t.hunts[lead].intake*1000));
        w.put(R"(,"hunts":[)");
        bool comma=false;
        for(int i=0;i<int(t.hunts.size());++i) if(t.hunts[i].active()) {
            const auto& h=t.hunts[i];
            w.put("%s[%d,%d,%d]",comma?",":"",i,int(h.prey),int(h.intake*1000));
            comma=true;
        }
        w.put("]");
    }
    w.put(R"(,"light":%d,"day":%d)",int(t.lightLevel*100),t.daylight);
    if(live) describeLive(w,t,*live);
    char key[17];
    if(basis) {
        detailTag(t,live,key);
        if(!std::strcmp(key,basis)) {
            w.put(R"(,"basis":"%s"})",key);
            return w.room!=0;
        }
    }
    w.put(basis ? ",\"details\":{" : ",");
    w.put(R"("task":%u,"habitatTasks":%u,"profile":%d,"replant":%d,"profiles":[)",
          t.careTask(),unsigned(t.journal.task>>2),t.journal.profile,t.journal.replant);
    for(int k=0;k<2;++k) {
        const auto& v=t.journal.views[k];
        w.put("%s[%d,%d,%d,%d]",k?",":"",v.mode,v.inset,v.dx,v.dy);
    }
    w.put(R"(],"diary":[)");
    const auto writeDiary=[&](int i,auto id) {
        auto entry=t.history(id);
        if(i) w.put(",");
        if(!entry) {w.put("null");return;}
        const auto& d=t.journal.dates(*entry);
        w.put("[%d,%d,%lu,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]",entry->firstDay,entry->adultDay,
              static_cast<unsigned long>(entry->meals),entry->lastMeal,entry->lastRest,entry->offspring,
              d.firstMeal,d.growth25,d.growth50,d.growth75,d.fullSize,d.firstChild,d.firstRest,d.returned,d.visits,d.rests);
    };
    for(int i=0;i<8;++i) writeDiary(i,t.eco.genes[i].id);
    w.put(R"(],"restDiary":[)");
    for(size_t i=0;i<t.refuge.size();++i) writeDiary(i,t.refuge[i].gene.id);
    // A picture slot owns either the visiting fish or the temporarily
    // displaced resident. Keep their diaries available away from the tank.
    w.put(R"(],"away":[)");
    for(int i=0;i<4;++i) {
        const bool visitor=t.eco.visitors[i].id!=0;
        const auto& gene=visitor?t.eco.visitors[i]:t.eco.held[i];
        const auto& fish=visitor?t.guests[i]:t.reserve[i];
        if(i) w.put(",");
        if(!gene.id) {w.put("null");continue;}
        w.put("[%d,%d,%d,%d,%d,%d,%d,%d,%d,",gene.id,int(visitor),gene.shape,gene.mother,
              gene.father,gene.generation,fish.health,fish.growth,fish.fullness);
        writeDiary(0,gene.id);
        w.put("]");
    }
    w.put("],\"beds\":[");
    for(int i=0;i<3;++i) {auto b=h.bed[i];w.put("%s[%d,%d,%d,%d]",i?",":"",b.plant,b.film,b.dirt,b.leaves);}
    w.put("],\"log\":[");first=true;
    for(int i=0;i<8;++i) {
        const int pos=(h.cursor+7-i)%8;auto e=h.log[pos];if(e.action==Action::Idle) continue;
        w.put("%s[%lu,\"%s\",%d,%d,%d,%d,%d,%d]",first?"":",",static_cast<unsigned long>(e.at),actionName(e.action),e.before,e.after,e.zone,int(e.action),int((t.journal.groupLog>>pos)&1),int(t.journal.subjects[pos]));first=false;
    }
    w.put(R"(],"skin":%d,"theme":%u,"bio":%d,"nutrients":%d,"seen":%d,"badges":%d,"missions":%d,"days":%lu,)",
          e.neon(),e.palette(),e.biofilm,e.nutrients,int(e.discovered()),e.badges,e.missions,static_cast<unsigned long>(e.completedDays));
    w.put(R"("totals":[%lu,%lu,%lu,%lu,%lu,%lu,%lu],"playlist":[)",
          static_cast<unsigned long>(e.hatched),static_cast<unsigned long>(e.trimmed),static_cast<unsigned long>(e.divisions),
          static_cast<unsigned long>(e.meals),static_cast<unsigned long>(e.concerts),
          static_cast<unsigned long>(e.stableMinutes),static_cast<unsigned long>(e.spawned));
    if(t.queued) w.put("%d",t.queued);
    for(int i=0;i<t.waitingCount;++i) w.put(",%d",t.waiting[i]);
    w.put(R"(],"bedMap":")");
    const auto& map=t.deposits;
    w.hex(map.bottom.data(),map.bottom.size());w.hex(map.leaves.data(),map.leaves.size());
    w.put(R"(","glass":[)");
    for(int i=0;i<36;++i) w.put("%s%d",i?",":"",map.glass[i]);
    w.put(R"(],"places":[)");
    for(int i=0;i<6;++i) w.put("%s[%d,%d]",i?",":"",e.places[i].x,e.places[i].y);
    w.put(R"(],"plants":[)");
    for(int i=0;i<3;++i) {
        const auto& p=e.plants[i];w.put("%s[%d,%d,%d",i?",":"",p.kind,p.shoots,p.shade);
        for(auto v:p.cells) w.put(",%d",v);
        w.put("]");
    }
    w.put(R"(],"helpers":[)");
    for(int i=0;i<2;++i) {auto pet=e.cleaners[i];w.put("%s[%d,%d,%d,%lu]",i?",":"",pet.zone,pet.energy,pet.rest,static_cast<unsigned long>(pet.meals));}
    w.put(R"(],"art":[)");
    for(int i=0;i<4;++i) {
        auto& a=t.album.drawings[i];w.put("%s[\"",i?",":"");
        w.hex(a.name,a.size?std::strlen(a.name):0);w.put("\",\"");w.hex(a.path.data(),a.size*3);w.put("\"]");
    }
    w.put("]");
    w.put(R"(,"carrying":%d,"version":%lu,"diet":%d,"grove":[)",t.carrying(t.transplant)?t.transplant:-1,static_cast<unsigned long>(t.lagoon.garden.revision),t.lagoon.diet);
    for(int i=0;i<Garden::capacity;++i) {
        const auto p=t.location(i);const auto& r=t.root(i);
        w.put("%s[%d,%d,%d,%d,%d,%d,%d]",i?",":"",t.species(i),p.x,p.y,t.growth(i),r.shoots,
              r.shade,int((t.lagoon.garden.flowers>>i)&1));
    }
    w.put("]");
    if(!w.room) return false;
    if(basis) w.put(R"(},"basis":"%s")",key);
    w.put("}");return w.room!=0;
}
}
