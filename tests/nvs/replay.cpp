#include "play.hpp"
#include "screen.hpp"
#include <tuple>
#include "save_schedule.hpp"
#include "nvs_storage.hpp"
#include "spi_flash_mmap.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

namespace {
constexpr size_t page=4096, sectors=6;
class Flash final : public nvs::Partition {
public:
    std::array<uint8_t,page*sectors> bytes;
    std::array<uint64_t,sectors> erases{};
    size_t mutations=0,cut=0;
    uint64_t programmed=0;
    bool stopped=false,trace=false;
    int fraction=0;
    Flash(){bytes.fill(255);}
    const char* get_partition_name() override {return "nvs";}
    uint32_t get_address() override {return 0;}
    uint32_t get_size() override {return bytes.size();}
    bool get_readonly() override {return false;}
    esp_err_t read(size_t offset,void* dst,size_t size) override {
        assert(offset<=bytes.size() && size<=bytes.size()-offset);
        if(stopped)return ESP_ERR_FLASH_OP_FAIL;
        std::memcpy(dst,bytes.data()+offset,size);
        return ESP_OK;
    }
    esp_err_t read_raw(size_t offset,void* dst,size_t size) override {return read(offset,dst,size);}
    esp_err_t write(size_t offset,const void* src,size_t size) override {
        assert(offset<=bytes.size() && size<=bytes.size()-offset);
        if(stopped)return ESP_ERR_FLASH_OP_FAIL;
        const bool interrupt=++mutations==cut;
        if(trace)std::fprintf(stderr,"write %zu address=%zu n=%zu%s\n",mutations,offset,size,interrupt?" CUT":"");
        const auto data=static_cast<const uint8_t*>(src);
        const size_t applied=interrupt?size*fraction/2:size;
        programmed+=applied;
        for(size_t i=0;i<applied;++i) bytes[offset+i]&=data[i];
        // Match the driver's CONFIG_SPI_FLASH_VERIFY_WRITE read-back. A torn
        // bitmap can expose a non-erased slot as writable after a second cut.
        if(!interrupt && std::memcmp(bytes.data()+offset,data,size)) return ESP_FAIL;
        stopped=interrupt;
        return interrupt?ESP_ERR_FLASH_OP_FAIL:ESP_OK;
    }
    esp_err_t write_raw(size_t offset,const void* src,size_t size) override {return write(offset,src,size);}
    esp_err_t erase_range(size_t offset,size_t size) override {
        assert(offset%page==0 && size%page==0 && offset<=bytes.size() && size<=bytes.size()-offset);
        if(stopped)return ESP_ERR_FLASH_OP_FAIL;
        const bool interrupt=++mutations==cut;
        if(trace)std::fprintf(stderr,"erase %zu address=%zu n=%zu%s\n",mutations,offset,size,interrupt?" CUT":"");
        const size_t applied=interrupt?size*fraction/2:size;
        for(size_t i=offset/page;i<(offset+applied)/page;++i)++erases[i];
        std::fill_n(bytes.begin()+offset,applied,255);
        stopped=interrupt;
        return interrupt?ESP_ERR_FLASH_OP_FAIL:ESP_OK;
    }
};

std::unique_ptr<nvs::Storage> mounted;
Flash* flash=nullptr;
void attach(Flash& memory){
    mounted.reset();
    flash=&memory;
}
}
extern "C" {
esp_err_t nvs_flash_deinit() {
    if(!mounted) return ESP_ERR_NVS_NOT_INITIALIZED;
    mounted.reset();
    return ESP_OK;
}
esp_err_t nvs_flash_init() {
    if(mounted)return ESP_OK;
    mounted.reset(new(std::nothrow) nvs::Storage(flash));
    return mounted->init(0,sectors);
}
esp_err_t nvs_open(const char* name,nvs_open_mode_t mode,nvs_handle_t* h) {
    uint8_t ns=0;
    const auto code=mounted->createOrOpenNamespace(name,mode==NVS_READWRITE,ns);
    *h=ns;
    return code;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char* key,const void* data,size_t size) {
    if(flash->trace)std::fprintf(stderr,"blob %s size=%zu\n",key,size);
    return mounted->writeItem(h,nvs::ItemType::BLOB,key,data,size,false);
}
esp_err_t nvs_get_blob(nvs_handle_t h,const char* key,void* data,size_t* size) {
    size_t needed=0;
    const auto code=mounted->getItemDataSize(h,nvs::ItemType::BLOB,key,needed);
    if(code!=ESP_OK)return code;
    if(*size<needed)return ESP_ERR_NVS_INVALID_LENGTH;
    *size=needed;
    return mounted->readItem(h,nvs::ItemType::BLOB,key,data,needed);
}
esp_err_t nvs_set_u8(nvs_handle_t h,const char* key,uint8_t data) {
    return mounted->writeItem(h,nvs::ItemType::U8,key,&data,sizeof(data),false);
}
esp_err_t nvs_get_u8(nvs_handle_t h,const char* key,uint8_t* data) {
    return mounted->readItem(h,nvs::ItemType::U8,key,data,sizeof(*data));
}
void nvs_close(nvs_handle_t) {}
esp_err_t nvs_commit(nvs_handle_t) {return ESP_OK;}
}

namespace band {
#include "progress.inc"
}

namespace {
using namespace band;
void action(Tank& t,const std::string& cmd) {
    const std::string_view result=play::apply(t,cmd);
    assert(result=="ok" || result=="stored");
}
void decorate(Tank& t) {
    std::string points="808080";
    for(int i=1;i<96;++i)points+="01ff01";
    for(int i=0;i<3;++i)action(t,"draw,"+std::string(48,char('4'))+","+points);
    for(int i=0;i<3;++i)action(t,"word,012006c1a,414243444546,"+std::string(textMaskLimit*2,'f'));
}
void seedHistoricKeys() {
    nvs_handle_t h=0,network=0;
    assert(nvs_open("reefband",NVS_READWRITE,&h)==ESP_OK);
    assert(nvs_open("network",NVS_READWRITE,&network)==ESP_OK);
    const std::array<uint8_t,300> values{};
    assert(nvs_set_blob(network,"wifi_local",values.data(),values.size())==ESP_OK);
    assert(nvs_set_blob(network,"place",values.data(),80)==ESP_OK);
    const Save p1;const SnapshotV2 p2;const SnapshotV3 p3;const SnapshotV4 p4;
    assert(nvs_set_blob(h,"tank1",&p1,sizeof(p1))==ESP_OK);
    assert(nvs_set_blob(h,"tank2",&p2,sizeof(p2))==ESP_OK);
    assert(nvs_set_blob(h,"tank3",&p3,sizeof(p3))==ESP_OK);
    assert(nvs_set_blob(h,"tank4",&p4,sizeof(p4))==ESP_OK);
}
void configure(Flash& mem,Tank& tank,UI& ui,Progress& storage,bool legacy=true) {
    attach(mem);
    assert(storage.open(tank,ui));
    decorate(tank);
    tank.addDirt(109,7);
    ui.volume=4;ui.prismView={1,12,2,-2};
    assert(storage.write(tank,ui));
    // Exercise both artwork slots so the stress fixture models a used tank.
    action(tank,"draw,454647,80808001ff01");
    assert(storage.write(tank,ui));
    if(legacy) seedHistoricKeys();
}
void seedLegacyAquarium(const Tank& tank,const UI& ui,bool historical) {
    assert(nvs_flash_init()==ESP_OK);
    if(historical) seedHistoricKeys();
    nvs_handle_t h=0;
    assert(nvs_open("reefband",NVS_READWRITE,&h)==ESP_OK);
    SnapshotV5 old;tank.storePrefix(old);
    old.care.hasAlbum=1;old.care.bank=1;
    auto put=[&](const char* key,const auto& value) {
        assert(nvs_set_blob(h,key,&value,sizeof(value))==ESP_OK);
    };
    put("tank5",old);
    put("draw0",tank.album);
    put("draw1",tank.album);
    put("words1",tank.floatingText);
    put("prism1",ui.prismView);
    assert(nvs_set_u8(h,"sound",ui.soundOn)==ESP_OK);
    assert(nvs_set_u8(h,"volume",ui.volume)==ESP_OK);
}

void replaceHandwriting(Tank& tank,unsigned revision) {
    for(unsigned slot:{1u,2u}) {
        auto& word=tank.floatingText.items[slot];
        if(word.id) {
            char cmd[16];
            std::snprintf(cmd,sizeof(cmd),"unword,%08x",unsigned(word.id));
            action(tank,cmd);
        }
        const auto tier=(revision*2+slot-1)%creativeWidths.size();
        const auto points=slot==1?"018080debe01":"048081f70386";
        action(tank,"handword,"+std::to_string(tier)+"3c,"+points);
        assert(word.handwritten() && word.width==creativeWidths[tier]);
    }
    auto& drawing=tank.album.drawings[0];
    drawing.path[0].ink=(drawing.path[0].ink&0x87)|((3+revision%creativeWidths.size())<<3);
    tank.albumDirty=true;
    assert(drawing.valid());
}

void persistence(uint32_t minutes,bool legacy,bool creative) {
    Flash mem;
    Tank tank;UI ui;Progress storage;
    if(legacy) {
        attach(mem);
        decorate(tank);
        action(tank,"draw,454647,80808001ff01");
        tank.addDirt(109,7);
        ui.volume=4;ui.prismView={1,12,2,-2};
        seedLegacyAquarium(tank,ui,true);
        attach(mem);
        assert(storage.open(tank,ui) && storage.write(tank,ui));
    } else configure(mem,tank,ui,storage,false);
    assert(!tank.lagoon.shoal.streamId());
    tank.lagoon.shoal.seedOnce(0x37fbe92du);
    const auto originalSeed=tank.lagoon.shoal.streamId();
    assert(originalSeed);
    if(creative) replaceHandwriting(tank,0);
    SaveSchedule saves{0};
    uint32_t restarts=0,writes=0;
    for(uint32_t minute=1;minute<=minutes;++minute) {
        tank.state.seconds=minute*60;
        tank.eco.meals=minute/10;
        tank.eco.completedDays=minute/1440;
        constexpr uint32_t month=30*1440;
        if(minute%month==0) {
            tank.setAutoDance((minute/month)%2==1);
            tank.eco.setNeon((minute/month)%3==1);
            if(creative) replaceHandwriting(tank,minute/month);
        }
        const uint64_t now=uint64_t(minute)*60000;
        if(!saves.due(now,false,false)) continue;
        assert(storage.write(tank,ui));
        saves.completed(now,true);
        ++writes;
        if(minute%10080 && minute!=minutes)continue;
        attach(mem);
        Tank load;UI settings;Progress restart;
        assert(restart.open(load,settings));
        assert(load.lagoon.shoal.streamId()==originalSeed);
        assert(load.eco.neon()==tank.eco.neon() && load.eco.palette()==tank.eco.palette());
        assert(load.autoDanceEnabled()==tank.autoDanceEnabled());
        assert(load.lagoon.farewellMusic()==tank.lagoon.farewellMusic());
        load.lagoon.shoal.seedOnce(minute);
        assert(load.lagoon.shoal.streamId()==originalSeed);
        assert(load.state.seconds==tank.state.seconds && load.eco.meals==tank.eco.meals &&
               load.eco.completedDays==tank.eco.completedDays && load.deposits.bottom[109]==7 &&
               load.album.drawings[3].size==2 && load.floatingText.items[0].text()=="ABCDEF");
        assert(settings.volume==4 && settings.view().dx==2);
        if(creative) {
            assert(load.album.drawings[0].valid() &&
                   load.album.drawings[0].scaleIndex()==3+minute/month%creativeWidths.size());
            assert(load.floatingText.valid() && load.floatingText.sequence==tank.floatingText.sequence);
            for(unsigned slot:{1u,2u}) {
                const auto& word=load.floatingText.items[slot];
                const auto& saved=tank.floatingText.items[slot];
                assert(word.handwritten() && word.id==saved.id && word.size==saved.size &&
                       word.width==saved.width && word.height==saved.height && word.mask==saved.mask);
            }
        }
        if(minute%10080==0)++restarts;
        if(minute%525600==0 || minute==minutes) {
            std::printf("MINUTES %u with NVS pages, erase counts",minute);
            for(auto n:mem.erases)std::printf(" %llu",(unsigned long long)n);
            std::printf("\n");std::fflush(stdout);
        }
    }
    assert(writes==uint64_t(minutes)*60000/SaveSchedule::normalInterval);
    std::printf("PASS NVS persistence minutes=%u saves=%u weekly-restores=%u pages=%zu\n",minutes,writes,restarts,sectors);
    if(creative) std::puts("PASS NVS creative artwork and hand lettering preserve all six supplied sizes");
    mounted.reset();
}

enum class Change {Everything,Checkpoint,ClearText,Handwriting,Exchange};
enum class StartingPoint {Fresh,Existing,Legacy,Migrated,Ninth};
void edit(Tank& tank,UI& ui,Change change) {
    if(change==Change::Exchange) {
        action(tank,"welcome,82");action(tank,"welcome,93");
        assert(tank.refuge[3].fish.life==Life::Fish);
    }
    if(change==Change::Everything) {
        assert(tank.fishGroup(3));
        tank.lagoon.shoal.capture(2,7);
        tank.setFarewell(false);tank.setAutoDance(false);
        tank.lagoon.diet=2;
        assert(std::string_view(tank.gardenEdit(0,3,{148,199}))=="ok");
        if(!tank.album.drawings[0].size) decorate(tank);
        tank.album.drawings[0].name[0]='X';tank.albumDirty=true;
        tank.floatingText.items[0].content[0]='Z';tank.textDirty=true;
    }
    if(change==Change::Handwriting) replaceHandwriting(tank,2);
    if(change==Change::ClearText) {
        for(auto& item:tank.floatingText.items) item={};
        tank.textDirty=true;
    }
    tank.state.seconds+=60;
    tank.addDirt(151,3);
    ui.volume=5;ui.soundOn=false;ui.prismView={2,11,-1,1};
}
bool sameState(const Tank& tank,const UI& ui,const Tank& expected,const UI& settings) {
    for(size_t i=0;i<tank.refuge.size();++i) {
        const auto& r=tank.refuge[i];const auto& saved=expected.refuge[i];
        if(r.fish.life!=saved.fish.life || r.gene.id!=saved.gene.id || r.resident.design!=saved.resident.design) return false;
        if(r.fish.life==Life::Fish) {
            const auto* entry=tank.history(r.gene.id);
            const auto* previous=expected.history(r.gene.id);
            if(!entry || !previous || tank.journal.dates(*entry).rests!=expected.journal.dates(*previous).rests) return false;
        }
    }
    const auto& a=tank.lagoon.shoal;
    const auto& b=expected.lagoon.shoal;
    if(a.streamId()!=b.streamId() || a.age!=b.age || a.mode!=b.mode || a.enabled!=b.enabled || a.clock!=b.clock ||
       a.caught!=b.caught || a.hatched!=b.hatched || a.admitted!=b.admitted ||
       a.energy!=b.energy || a.legacyProtection!=b.legacyProtection || a.plankton!=b.plankton ||
       a.meal!=b.meal || a.brood!=b.brood || a.escaped!=b.escaped ||
       tank.lagoon.diet!=expected.lagoon.diet || tank.lagoon.farewellMusic()!=expected.lagoon.farewellMusic() ||
       tank.autoDanceEnabled()!=expected.autoDanceEnabled() ||
       tank.lagoon.garden.revision!=expected.lagoon.garden.revision ||
       tank.lagoon.garden.kind!=expected.lagoon.garden.kind ||
       tank.lagoon.garden.flowers!=expected.lagoon.garden.flowers) return false;
    if(a.lastCatch.until!=b.lastCatch.until || a.lastCatch.hunter!=b.lastCatch.hunter ||
       !a.nursery.current() || a.nursery.wait!=b.nursery.wait || a.nursery.supplied!=b.nursery.supplied) return false;
    for(int i=0;i<Garden::capacity;++i)
        if(tank.growth(i)!=expected.growth(i) || tank.location(i).x!=expected.location(i).x ||
           tank.location(i).y!=expected.location(i).y || tank.root(i).shoots!=expected.root(i).shoots) return false;
    if(tank.state.seconds!=expected.state.seconds || tank.deposits.bottom!=expected.deposits.bottom ||
       tank.floatingText.sequence!=expected.floatingText.sequence ||
       ui.volume!=settings.volume || ui.soundOn!=settings.soundOn ||
       ui.prismView.mode!=settings.prismView.mode || ui.prismView.inset!=settings.prismView.inset ||
       ui.prismView.dx!=settings.prismView.dx || ui.prismView.dy!=settings.prismView.dy) return false;
    for(size_t i=0;i<tank.album.drawings.size();++i) {
        const auto& a=tank.album.drawings[i];
        const auto& b=expected.album.drawings[i];
        if(std::memcmp(a.name,b.name,sizeof(a.name))!=0 || a.size!=b.size || a.scaleIndex()!=b.scaleIndex()) return false;
    }
    for(size_t i=0;i<tank.floatingText.items.size();++i) {
        const auto& a=tank.floatingText.items[i];
        const auto& b=expected.floatingText.items[i];
        if(a.id!=b.id || a.text()!=b.text() || a.mask!=b.mask || a.font!=b.font ||
           a.size!=b.size || a.width!=b.width || a.height!=b.height) return false;
    }
    return true;
}
enum class Interaction { Feed, Vacuum, Wipe, Draw, Text, Total };

struct Workload {
    bool continuous;
    const char* name() const { return continuous?"continuous":"daily"; }
    bool present(uint32_t hour) const { return continuous || (hour%24>=8 && hour%24<20); }
    unsigned visitEvery() const { return continuous?10:15; }
    unsigned studioEvery() const { return continuous?1:2; }
};

struct ActivityWrites {
    unsigned attempts=0,accepted=0,started=0,finished=0,saves=0;
};

void interactiveWear(uint32_t days,Workload profile) {
    constexpr uint32_t secondsPerDay=86400;
    constexpr size_t families=size_t(Interaction::Total);
    constexpr size_t artwork=3;
    constexpr size_t lettering=2;
    constexpr const char* names[]={"feed","vacuum","wipe","draw","text"};
    static_assert(std::size(names)==families);
    static_assert(SaveSchedule::normalInterval==15*60*1000);

    Flash memory;
    Tank tank;UI ui;Progress storage;
    configure(memory,tank,ui,storage,false);
    if(std::getenv("REEF_ECOLOGY")) {
        tank.lagoon.shoal.seedOnce(0x37fbe92du);
        assert(tank.fishGroup(3));
        assert(std::string_view(tank.gardenEdit(0,3,{148,199}))=="ok");
        assert(std::string_view(tank.gardenEdit(0,4,{92,184}))=="ok");
        assert(storage.write(tank,ui));
        std::puts("PROFILE five plants and active shoal");
    }
    Tank committed=tank;
    SaveSchedule schedule{0};
    Climate climate;
    std::array<ActivityWrites,families> activity{};
    uint32_t periodic=0,writes=0,restarts=0;
    Interaction reason=Interaction::Total,manualCare=Interaction::Total;
    bool dirty=false;
    auto command=[&](Interaction source,const std::string& input) {
        auto& counts=activity[size_t(source)];
        ++counts.attempts;
        const bool idle=tank.job.action==Action::Idle;
        const std::string_view result=play::apply(tank,input);
        if(result=="ok" || result=="stored") {
            ++counts.accepted;
            if(idle && tank.job.action!=Action::Idle) {
                manualCare=source;
                ++counts.started;
            } else {dirty=true;reason=source;}
        } else assert(result=="wait" || result=="clear");
    };
    const auto save=[&](uint64_t now) {
        const bool creative=tank.albumDirty || tank.textDirty;
        if(!schedule.due(now,dirty,creative)) return;
        if(storage.write(tank,ui)) {
            schedule.completed(now,true);
            if(dirty)++activity[size_t(reason)].saves;
            else ++periodic;
            ++writes;
            committed=tank;committed.care.mealWait=tank.checkpointMealWait();
            dirty=false;
        } else {
            std::fprintf(stderr,"Failed to save %s at wall ms %llu after %u saves\n",
                         profile.name(),static_cast<unsigned long long>(now),writes);
            schedule.completed(now,false);
            std::abort();
        }
    };
    const auto reload=[&](uint64_t now) {
        attach(memory);
        Tank loaded;UI settings;Progress opened;
        assert(opened.open(loaded,settings) && sameState(loaded,settings,committed,ui));
        for(unsigned index=0;index<tank.album.drawings.size();++index) {
            const auto& path=loaded.album.drawings[index].path;
            assert(!std::memcmp(path.data(),committed.album.drawings[index].path.data(),sizeof(path)));
        }
        assert(loaded.sane(cityCount+1,loaded.album) && loaded.floatingText.valid());
        assert(loaded.care.mealWait==committed.care.mealWait && loaded.eco.meals==committed.eco.meals);
        tank=loaded;ui=settings;storage=opened;
        tank.water.drop=tank.water.surfaceDrop=(100-tank.care.level)*.5f;
        schedule=SaveSchedule{now};
        dirty=false;manualCare=Interaction::Total;
        ++restarts;
    };

    const uint32_t total=days*secondsPerDay;
    for(uint32_t second=0;second<total;++second) {
        const uint64_t now=uint64_t(second)*1000;
        if(second && second%(7*secondsPerDay)==0) reload(now);

        if(second%60==0) {
            const auto minutes=second/60, hour=minutes/60, minute=minutes%60;
            if(profile.present(hour)) {
                if(minute%profile.visitEvery()==0) command(Interaction::Feed,"feed,120");
                if(minute==2) command(Interaction::Vacuum,"sweep,9");
                if(minute==4) command(Interaction::Wipe,"sweep,12");
                if(hour%profile.studioEvery()==0) {
                    const auto creation=hour/profile.studioEvery();
                    if(minute==5 && play::occupied(tank,artwork)>=0)
                        command(Interaction::Draw,"visit,3");
                    if(minute==6) {
                        assert(tank.album.drawings[artwork].size);
                        command(Interaction::Draw,"erase,3");
                    }
                    if(minute==7) {
                        char first[20];
                        const unsigned ink=128+((3+creation%creativeWidths.size())<<3)+creation%8;
                        std::snprintf(first,sizeof(first),"draw,%02x,8080%02x",65+creation%26,ink);
                        std::string drawing=first;
                        for(unsigned i=1;i<96;++i) drawing+=i%2?"01ff01":"dd1002";
                        command(Interaction::Draw,drawing);
                    }
                    if(minute==8) {
                        char remove[16];
                        const auto id=tank.floatingText.items[lettering].id;
                        assert(id);
                        std::snprintf(remove,sizeof(remove),"unword,%08x",unsigned(id));
                        command(Interaction::Text,remove);
                    }
                    if(minute==9) {
                        if(creation%2) command(Interaction::Text,"word,012006c1a,414243444546,"+
                                                  std::string(textMaskLimit*2,'f'));
                        else {
                            std::string handwritten="handword,"+std::to_string(creation/2%creativeWidths.size())+"3c,018080";
                            for(unsigned i=1;i<96;++i) handwritten+=i%2?"debe01":"519b06";
                            command(Interaction::Text,handwritten);
                        }
                    }
                }
            }
        }
        // Quarter-second steps during active jobs and falling material match
        // the existing accelerated ecology replay. Keep every game second.
        const bool active=tank.job.action!=Action::Idle ||
            std::any_of(tank.food.begin(),tank.food.end(),[](auto p){return p.active;}) ||
            std::any_of(tank.droppings.begin(),tank.droppings.end(),[](auto p){return p.active;});
        const unsigned steps=active?4:1;
        for(unsigned frame=0;frame<steps;++frame) {
            const auto finished=tank.completedJobs;
            tank.advance(1.f/steps,climate);
            if(manualCare!=Interaction::Total && tank.completedJobs!=finished) {
                ++activity[size_t(manualCare)].finished;
                dirty=true;reason=manualCare;manualCare=Interaction::Total;
            }
            save(now+(frame+1)*(1000/steps));
        }
        if((second+1)%(365*secondsPerDay)==0) {
            std::printf("YEAR %u %s saves=%u fish=%d erases", (second+1)/(365*secondsPerDay),
                        profile.name(),writes,tank.count(Life::Fish));
            for(auto count:memory.erases)std::printf(" %llu",static_cast<unsigned long long>(count));
            std::putchar('\n');std::fflush(stdout);
        }
    }
    reload(uint64_t(total)*1000);
    unsigned counted=periodic;
    assert(activity[size_t(Interaction::Draw)].accepted>=days*2);
    assert(activity[size_t(Interaction::Text)].accepted>=days*2);
    for(unsigned i=0;i<families;++i) {
        const auto& c=activity[i];
        assert(c.saves && c.accepted && c.finished==c.started);
        counted+=c.saves;
        std::printf("ACTION %s attempts=%u accepted=%u jobs-started=%u jobs-finished=%u saves=%u\n",
                    names[i],c.attempts,c.accepted,c.started,c.finished,c.saves);
    }
    assert(counted==writes);
    std::printf("NVS program-bytes=%llu including setup; partition=%zu bytes\n",
                static_cast<unsigned long long>(memory.programmed),memory.bytes.size());
    const auto highest=std::max_element(memory.erases.begin(),memory.erases.end());
    std::printf("PASS interactive-wear profile=%s days=%u saves=%u periodic=%u restarts=%u"
                " peak-sector=%zu peak-erases=%llu all-erases=",profile.name(),days,writes,periodic,restarts-1,
                size_t(highest-memory.erases.begin()),static_cast<unsigned long long>(*highest));
    for(auto count:memory.erases)std::printf(" %llu",static_cast<unsigned long long>(count));
    std::putchar('\n');
    mounted.reset();
}

void transitions() {
    Flash mem;attach(mem);
    Tank t;UI ui;Progress store;
    assert(store.open(t,ui));t.setAuto(false);
    auto check=[&]() {
        assert(store.write(t,ui));
        attach(mem);
        Tank back;UI config;Progress reader;
        assert(reader.open(back,config) && sameState(back,config,t,ui));
        assert(back.job.action==Action::Idle && back.leadHunter()==-1);
        assert(back.lagoon.farewellMusic()==t.lagoon.farewellMusic());
        assert(!back.farewell.active() && !back.farewell.pending);
        assert(back.journal.valid() && back.journal.profile==t.journal.profile);
        for(size_t k=0;k<Journal::count;++k) {
            const auto& entry=t.journal.entry(k);
            if(!entry.id) continue;
            auto current=back.history(entry.id);
            assert(current && current->meals==entry.meals && current->lastMeal==entry.lastMeal &&
                   current->firstDay==entry.firstDay && current->offspring==entry.offspring);
            const auto& a=t.journal.dates(entry);
            const auto& b=back.journal.dates(*current);
            assert(a.rests==b.rests && a.firstRest==b.firstRest && current->lastRest==entry.lastRest);
        }
        assert(!back.crumbs.active && back.sane(cityCount+1,back.album));
        assert(back.care.mealWait==t.checkpointMealWait());
        assert(back.deposits.leaves==t.deposits.leaves && back.deposits.glass==t.deposits.glass);
        assert(back.eco.divisions==t.eco.divisions && back.eco.trimmed==t.eco.trimmed);
        for(int i=0;i<8;++i) {
            assert(back.state.stock[i].fullness==t.state.stock[i].fullness);
            assert(back.state.stock[i].digestion==t.state.stock[i].digestion);
        }
        store=reader;
    };
    auto advance=[&](int n){for(int j=0;j<4*n;++j)t.advance(.25f,{});};
    assert(t.fishGroup(3));
    t.state.stock[0].growth=100;t.state.stock[0].fullness=25;
    t.hunts[0]={1,t.eco.genes[0].id};
    t.motion[0].x=75;t.motion[0].y=118;t.school[1]={97,118,1};
    check();t.mouthContact(0);t.mouthContact(.32f);
    assert(t.hunts[0].intake>0 && t.lagoon.shoal.caught==0);check();
    t.mouthContact(.32f);assert(t.lagoon.shoal.caught==1 && !t.hunts[0].intake);check();
    t.state.seconds=59;advance(1);
    assert(t.lagoon.shoal.eggs()==4 && t.lagoon.shoal.fish()==7);check();
    assert(t.farewell.active());
    t.setFarewell(false);assert(!t.farewell.active());check();
    t.setFarewell(true);assert(!t.farewell.active());check();
    t.setFarewell(false);check();
    t.setAutoDance(false);check();t.setAutoDance(true);check();
    t.setAuto(false);t.care.water10=250;t.care.oxygen=98;t.care.dissolved=0;
    advance(4*60);assert(t.lagoon.shoal.hatchMinutes()==6);check();
    advance(6*60);assert(t.lagoon.shoal.hatched==4);check();
    t.lagoon.shoal.age.fill(0);t.lagoon.shoal.age[0]=Shoal::adult;
    check();assert(t.rescueGroup());check();
    assert(t.placeEggs() && t.lagoon.shoal.nursery.wait==Shoal::broodMinutes);check();
    advance(120);assert(t.lagoon.shoal.nursery.wait==Shoal::broodMinutes-2 && t.lagoon.shoal.hatchMinutes()==8);check();
    assert(t.feedGroup());check();advance(26);check();
    assert(t.fishGroup(0));
    t.growth(2)=90;
    assert(t.gardenEdit(4,0,{148,199})==std::string_view("clear"));
    t.growth(0)=90;
    assert(t.gardenEdit(4,0,{148,199})==std::string_view("ok"));
    advance(4);assert(!t.planted(3));check();
    advance(1);assert(t.planted(3) && t.growth(0)==48);check();
    advance(4);check();assert(t.gardenEdit(2,3,{148,199})==std::string_view("ok"));check();
    assert(t.feed() && !t.servedPortion && !t.checkpointMealWait());check();
    advance(20);check();
    t.care.fish[0].stress=78;
    const auto fish=t.eco.genes[0].id;
    const auto count=t.journal.dates(t.diary(fish)).rests;
    assert(t.start(Action::Settle,0));
    advance(7);assert(t.journal.dates(t.diary(fish)).rests==count);check();
    advance(1);assert(t.journal.dates(t.diary(fish)).rests==count+1);check();
    std::puts("PASS rest diary NVS before completion and after a single increment");
    std::puts("PASS G04 staged recovery at hunt, egg, rescue, feeding, cut and removal");
    mounted.reset();
}
void partitionPressure(bool withNetwork) {
    Flash mem;
    Tank old;UI settings;Progress store;
    configure(mem,old,settings,store,false);
    nvs_handle_t ns=0;
    if(withNetwork){
        nvs_handle_t net=0;
        assert(nvs_open("network",NVS_READWRITE,&net)==ESP_OK);
        assert(nvs_set_u8(net,"probe",173)==ESP_OK);
    }
    assert(nvs_open("storage_test",NVS_READWRITE,&ns)==ESP_OK);
    const std::array<uint8_t,480> large{};
    const std::array<uint8_t,64> small{};
    std::array<std::string,128> names;
    size_t count=0;
    for(const auto& fill:{std::string_view(reinterpret_cast<const char*>(large.data()),large.size()),
                         std::string_view(reinterpret_cast<const char*>(small.data()),small.size())}) {
        while(count<names.size()) {
            names[count]="fill"+std::to_string(count);
            const auto status=nvs_set_blob(ns,names[count].c_str(),fill.data(),fill.size());
            if(status==ESP_ERR_NVS_NOT_ENOUGH_SPACE) break;
            assert(status==ESP_OK);
            ++count;
        }
    }
    assert(count>0 && count<names.size());
    Tank pending=old;UI next=settings;
    edit(pending,next,Change::Everything);
    assert(!store.write(pending,next));
    attach(mem);
    Tank recovered;UI view;Progress retry;
    assert(retry.open(recovered,view) && sameState(recovered,view,old,settings));
    assert(nvs_open("storage_test",NVS_READWRITE,&ns)==ESP_OK);
    for(size_t i=0;i<count;++i) {
        assert(mounted->eraseItem(ns,names[i].c_str(),false)==ESP_OK);
    }
    const auto baseline=mem.bytes;
    const auto unsaved=pending; // A successful write clears both pending asset flags.
    const auto offset=mem.mutations;
    assert(retry.write(pending,next));
    const auto operations=mem.mutations-offset;
    assert(operations>0);
    unsigned repeated=0,rejected=0,recuts=0;
    // Interrupt a retry on the exact image that was full, including GC state.
    for(size_t n=1;n<=operations;++n) for(int part:{0,1,2}) {
        Flash fault;fault.bytes=baseline;
        attach(fault);
        Tank temp;UI input;Progress attempt;
        assert(attempt.open(temp,input) && sameState(temp,input,old,settings));
        fault.fraction=part;fault.cut=fault.mutations+n;
        Tank candidate=unsaved;
        assert(!attempt.write(candidate,next) && fault.stopped);
        attach(fault);
        fault.stopped=false;fault.cut=0;
        const auto beforeBoot=fault.bytes;
        const auto start=fault.mutations;
        Tank after;UI restart;Progress finalWrite;
        assert(finalWrite.open(after,restart));
        const auto bootWrites=fault.mutations-start;
        assert(sameState(after,restart,old,settings) || sameState(after,restart,pending,next));
        assert(finalWrite.write(candidate,next));
        attach(fault);
        Progress check;
        Tank done;UI result;
        assert(check.open(done,result) && sameState(done,result,pending,next));
        for(size_t again=1;again<=bootWrites;++again) for(int phase:{0,1,2}) {
            Flash fl;fl.bytes=beforeBoot;fl.cut=again;fl.fraction=phase;attach(fl);
            Tank interrupted;UI panel;Progress recovery;recovery.open(interrupted,panel);
            assert(fl.stopped);
            fl.cut=0;fl.stopped=false;attach(fl);
            Tank rescued;UI view2;Progress reopen;assert(reopen.open(rescued,view2));
            assert(sameState(rescued,view2,old,settings) || sameState(rescued,view2,pending,next));
            Tank requested=unsaved;
            bool accepted=reopen.write(requested,next);
            if(!accepted) {
                ++rejected;
                assert(requested.albumDirty && requested.textDirty);
                const auto beforeRetry=fl.bytes;
                const auto progress=reopen;
                const auto baselineWrites=fl.mutations;
                accepted=reopen.write(requested,next);
                assert(accepted);
                const auto retryWrites=fl.mutations-baselineWrites;
                for(size_t index=1;index<=retryWrites;++index) for(int part:{0,1,2}){
                    // Power can also fail during the remount or the retried write.
                    Flash torn;torn.bytes=beforeRetry;torn.fraction=part;torn.cut=index;
                    attach(torn);
                    auto failing=progress;
                    auto editAgain=unsaved;
                    const bool reported=failing.write(editAgain,next);
                    assert(torn.stopped);
                    torn.stopped=false;torn.cut=0;attach(torn);
                    Progress reader;UI screen;Tank loaded;
                    assert(reader.open(loaded,screen));
                    bool fresh=sameState(loaded,screen,pending,next);
                    assert(fresh || (!reported && sameState(loaded,screen,old,settings)));
                    auto outstanding=unsaved;
                    if(!reader.write(outstanding,next)){
                        assert(outstanding.albumDirty && outstanding.textDirty);
                        assert(reader.write(outstanding,next));
                    }
                    attach(torn);Progress lastBoot;
                    Tank lastTank;UI lastUi;
                    assert(lastBoot.open(lastTank,lastUi) && sameState(lastTank,lastUi,pending,next));
                    if(withNetwork){
                        nvs_handle_t net=0;uint8_t tag=0;
                        assert(nvs_open("network",NVS_READONLY,&net)==ESP_OK);
                        assert(nvs_get_u8(net,"probe",&tag)==ESP_OK && tag==173);
                    }
                    ++recuts;
                }
            }
            attach(fl);Tank last;UI view3;Progress verify;
            assert(verify.open(last,view3));
            assert(accepted && sameState(last,view3,pending,next));
            ++repeated;
        }
    }
    assert(repeated && rejected && recuts);
    std::printf("PASS remount-and-write cuts=%u network=%d false-success=0 lost-commits=0\n",recuts,int(withNetwork));
    std::printf("PASS second recovery cuts=%u write-rejected=%u retry-after-reopen=0 false-success=0\n",
                repeated,rejected);
    std::printf("PASS full -> failed -> freed -> interrupted retry -> restore -> retry cuts=%zu\n",operations*3);
    attach(mem);
    Progress reopened;
    assert(reopened.open(recovered,view) && sameState(recovered,view,pending,next));
    std::puts("PASS NVS full partition preserves the last save and accepts retry after freeing space");
}
void interruptions(const char* name,StartingPoint starting,Change change) {
    const bool legacy=starting==StartingPoint::Legacy || starting==StartingPoint::Migrated;
    const bool firstCommit=starting==StartingPoint::Fresh || starting==StartingPoint::Legacy || starting==StartingPoint::Ninth;
    unsigned cases=0,oldCount=0,newCount=0,badCount=0,bootCuts=0;
    Flash mem;
    {
        Tank tank;UI ui;Progress store;
        if(legacy) {
            attach(mem);
            decorate(tank);
            action(tank,"draw,454647,80808001ff01");
            tank.addDirt(109,7);
            ui.volume=4;ui.prismView={1,12,2,-2};
            seedLegacyAquarium(tank,ui,true);
            attach(mem);
            Tank restored;UI settings;
            assert(store.open(restored,settings) && sameState(restored,settings,tank,ui));
            if(!firstCommit) assert(store.write(restored,settings));
        } else if(starting==StartingPoint::Ninth) {
            attach(mem);
            assert(store.open(tank,ui) && tank.admit(mantaKind) && tank.admit(jellyKind));
            action(tank,"welcome,80");action(tank,"welcome,91");
            struct V6 {
                SnapshotV5 snapshot{};
                uint64_t sequence=1,albumSequence=0,textSequence=0;
                PrismView prism{};
                uint8_t volume=2,sound=1,albumBank=0,textBank=0;
            };
            struct V7:V6 { Lagoon lagoon{}; };
            struct V9:V7 { JournalV9 journal{}; } old;
            tank.storePrefix(old.snapshot);old.lagoon=tank.lagoon;old.journal=tank.journal;
            nvs_handle_t h=0;
            assert(nvs_open("reefband",NVS_READWRITE,&h)==ESP_OK);
            assert(nvs_set_blob(h,"tank6b",&old,sizeof(old))==ESP_OK);
            nvs_close(h);
        } else if(firstCommit) {
            attach(mem);
            assert(store.open(tank,ui));
        } else configure(mem,tank,ui,store,false);
    }
    for(unsigned offset=0;offset<(firstCommit?12u:24u);++offset) {
        attach(mem);
        Tank prior;UI old;Progress previous;
        assert(previous.open(prior,old));
        if(firstCommit) {
            nvs_handle_t network=0;
            assert(nvs_open("network",NVS_READWRITE,&network)==ESP_OK);
            assert(nvs_set_u8(network,"test_position",offset)==ESP_OK);
        } else {
            prior.state.seconds+=120;
            assert(previous.write(prior,old));
        }
        const auto baseline=mem.bytes;
        Flash probe;probe.bytes=baseline;
        attach(probe);
        Tank committed;UI next;Progress store;
        assert(store.open(committed,next) && sameState(committed,next,prior,old));
        edit(committed,next,change);
        // A legacy slot can contain arbitrary padding. Identical game state
        // must have the same compressed length and flash write boundaries.
        auto& garden=committed.lagoon.garden;
        auto& eco=committed.eco;
        if(committed.autoDanceEnabled()) garden.externalDanceSetting=0xadad;
        std::memset(reinterpret_cast<uint8_t*>(&eco)+offsetof(Ecosystem,badges)+2,0xad,2);
        const size_t before=probe.mutations;
        assert(store.write(committed,next));
        const size_t ops=probe.mutations-before;
        assert(ops>6);
        for(size_t step=1;step<=ops;++step) for(int fraction:{0,1,2}) {
            Flash test;test.bytes=baseline;test.fraction=fraction;
            attach(test);
            Tank candidate;UI view;Progress write;
            assert(write.open(candidate,view));
            edit(candidate,view,change);
            test.cut=test.mutations+step;
            assert(!write.write(candidate,view) && test.stopped);
            attach(test);
            test.cut=0;test.stopped=false;
            const auto beforeBoot=test.bytes;
            const auto beforeRepair=test.mutations;
            Tank restored;UI settings;Progress read;
            const bool opened=read.open(restored,settings);
            const auto repairs=test.mutations-beforeRepair;
            if(repairs && fraction==1 && step%13==0) {
                for(size_t repair=1;repair<=repairs;++repair) for(int part:{0,1,2}) {
                    Flash twin;twin.bytes=beforeBoot;twin.cut=repair;twin.fraction=part;
                    attach(twin);
                    Tank interrupted;UI interruptedSettings;Progress reboot;
                    reboot.open(interrupted,interruptedSettings);
                    assert(twin.stopped);
                    attach(twin);
                    twin.stopped=false;twin.cut=0;
                    Tank recovered;UI recoveredSettings;Progress secondBoot;
                    assert(secondBoot.open(recovered,recoveredSettings));
                    assert(sameState(recovered,recoveredSettings,prior,old) ||
                           sameState(recovered,recoveredSettings,committed,next));
                    ++bootCuts;
                }
                attach(test);
                assert(nvs_flash_init()==ESP_OK);
            }
            const bool newState=opened && sameState(restored,settings,committed,next);
            const bool oldState=opened && sameState(restored,settings,prior,old);
            if(!oldState && !newState) {
                std::printf("FAIL NVS %s offset=%u op=%zu/%zu fraction=%d opened=%d seconds=%u\n",
                            name,offset,step,ops,fraction,opened,restored.state.seconds);
                ++badCount;
            } else {
                (newState?newCount:oldCount)++;
                assert(read.write(restored,settings));
                if(legacy) {
                    nvs_handle_t network=0;
                    std::array<uint8_t,300> values{};
                    size_t count=values.size();
                    assert(nvs_open("network",NVS_READONLY,&network)==ESP_OK);
                    assert(nvs_get_blob(network,"wifi_local",values.data(),&count)==ESP_OK && count==values.size());
                    assert(std::all_of(values.begin(),values.end(),[](auto byte){return byte==0;}));
                }
            }
            mounted.reset();
            ++cases;
        }
    }
    std::printf("NVS interruptions fixture=%s cuts=%u recovered-previous=%u recovered-new=%u failed=%u boot-cuts=%u\n",
                name,cases,oldCount,newCount,badCount,bootCuts);
    mounted.reset();
    assert(!badCount && oldCount && newCount);
}
}
static unsigned countText(const Tank& t){
    unsigned n=0;for(const auto& w:t.floatingText.items)n+=w.id!=0;return n;
}
static void bootCheck() {
    Flash memory;attach(memory);
    assert(nvs_flash_init()==ESP_OK);
    nvs_handle_t h=0;assert(nvs_open("reefband",NVS_READWRITE,&h)==ESP_OK);
    Save original;
    original.seconds=7892;original.stock[0]=Tank::fry();original.stock[1]=Tank::fry();
    original.breedingWait=2000;
    assert(nvs_set_blob(h,"tank1",&original,sizeof(original))==ESP_OK);
    assert(nvs_commit(h)==ESP_OK);
    auto reboot=[&](int words,int fish,unsigned minimum){
        attach(memory);Tank t;UI u;Progress s;
        assert(s.open(t,u));assert(t.count(Life::Fish)==fish && countText(t)==unsigned(words));
        assert(t.state.seconds>=minimum && t.sane(cityCount+1,t.album));
        assert(t.care.automatic);
        if(!minimum)u.prismView={1,12,0,0};
        assert(u.prismView.reflected() && u.prismView.size()==216);
        Climate c;NetworkView net;SoundLog log;
        Live live{u,net,c,log,0,-1,nullptr};
        for(unsigned i=0;i<375;i++){
            t.advance(.04f,c);live.now+=40;
            if(i%5==0){
                char one[play::replyLimit],two[play::replyLimit];
                assert(play::describe(t,one,sizeof(one),&live));
                assert(play::describe(t,two,sizeof(two),&live));
                assert(!std::strcmp(one,two));
            }
        }
        assert(t.count(Life::Fish)==fish && countText(t)==unsigned(words));
        std::vector<uint16_t> a(240*240),b(240*240);
        frame(a.data(),t,c,net,u,-1);
        for(int y=0;y<240;y+=12)frame(b.data()+240*y,t,c,net,u,-1,y,12);
        assert(a==b);
        return std::tuple<Tank,UI,Progress>(t,u,s);
    };
    unsigned at=0;
    for(int i=0;i<32;i++) {
        auto [t,u,s]=reboot(0,2,at);
        assert(t.state.seconds>=7892);
        at=t.state.seconds;
        assert(s.write(t,u));
    }
    auto [modified,ui,save]=reboot(0,2,at);
    action(modified,"draw,41,80808001ff01");
    action(modified,"handword,13c,000080ffff02");
    assert(save.write(modified,ui));
    auto [again,u,s]=reboot(1,3,at);
    assert(again.album.drawings[0].size);
    action(again,"unword,00000001");
    assert(s.write(again,u));reboot(0,3,at);
    mounted.reset();
    std::puts("PASS boot-proxy legacy=2/0 no-input-reloads=32 paired-read-comparisons=2625 direct-add=3/1 after-remove=3/0");
}

// At each visit replay a busy minute from that day's actual saved tank.
// Cut a write in a private six-page image and verify the retry. The normal
// three-client continuity test resumes from the original committed image.
static void interruptedVisit(Flash& original,unsigned day) {
    Flash copy;
    copy.bytes=original.bytes;
    attach(copy);
    Tank t;UI ui;Progress store;assert(store.open(t,ui));
    const Tank checkpoint=t;
    const auto id=t.eco.genes[play::occupied(t,0)].id;
    const auto before=t.history(id)->meals;
    t.setAuto(false);
    for(int i=0;i<Garden::capacity;++i)if(t.planted(i))
        assert(std::string_view(t.gardenEdit(2,i,{}))=="ok");
    assert(t.thickest(0)<0 && t.thickest(1)<0 && t.thickest(2)<0);
    for(int i=0;i<3;++i) {
        assert(std::string_view(t.gardenEdit(0,i,{uint8_t(35+80*i),199}))=="ok");
        t.care.bed[i].film=48;
        for(int n=0;n<6;++n) {
            t.addDirt(24+i*80+n*4,2);t.deposits.shed(t.care,24+i*80+n*4);
        }
    }
    t.restorePositions();
    t.care.dissolved=30;
    t.patrol=180;
    constexpr const char* jobs[]={"sweep,12","sweep,9","sweep,14","service,7"};
    action(t,jobs[day%4]);
    t.advance(.25f,{});
    assert(t.job.action!=Action::Idle);
    action(t,"visit,0");action(t,"visit,0");
    assert(t.eco.genes[play::occupied(t,0)].id==id);
    NetworkView net;SoundLog sounds;Climate climate;
    Live live{ui,net,climate,sounds,0,-1,nullptr};
    // Retry a lost receipt while the song is already playing.
    const char* request="song,1@ab00000000000001";
    assert(std::string_view(play::dispatch(t,request,&live))=="ok");
    assert(std::string_view(play::dispatch(t,request,&live))=="ok");
    assert(!t.queued);action(t,"song,2");
    t.care.oxygen=12;
    action(t,"auto,1");
    bool rescued=false;
    for(int n=0;n<240;++n) {
        t.advance(.25f,climate);
        rescued|=t.job.action==Action::Air;
        if(n==120) action(t,"auto,0");
        if(n==124) action(t,"auto,1");
    }
    assert(rescued && t.care.oxygen>=60 && t.history(id)->meals==before);
    assert(t.sane(cityCount+1,t.album) && t.floatingText.valid());
    // The first few writes precede commit of the new snapshot.
    copy.cut=copy.mutations+1+day%3;
    copy.fraction=day%3;
    assert(!store.write(t,ui) && copy.stopped);
    copy.cut=0;copy.stopped=false;attach(copy);
    Tank previous;UI view;Progress restart;
    assert(restart.open(previous,view) && previous.state.seconds==checkpoint.state.seconds);
    assert(previous.eco.genes[play::occupied(previous,0)].id==id && previous.history(id)->meals==before);
    assert(restart.write(t,ui));
    attach(copy);Tank recovered;UI display;Progress retry;
    assert(retry.open(recovered,display) && sameState(recovered,display,t,ui));
    assert(recovered.history(id)->meals==before && recovered.care.automatic);
    attach(original);
}

// Clock-indexed visits supplement the continuous ten-year runs. We re-open
// each committed snapshot and check the identity of the work being replaced.
static void refugeRotation() {
    Flash mem;attach(mem);Tank t;UI u;Progress storage;
    assert(storage.open(t,u));
    assert(t.admit(mantaKind) && t.admit(jellyKind));
    for(int i=0;i<4;++i) action(t,"welcome,"+std::to_string(80+i+10*(i%2)));
    for(unsigned day=0;day<3650;++day) {
        t.state.seconds=day*86400u;
        const auto i=day%4;
        const auto id=t.refuge[i].gene.id,away=t.eco.genes[7].id;
        action(t,"return,"+std::to_string(i));
        assert(t.eco.genes[7].id==id && t.refuge[i].gene.id==away);
        t.mealFor(id);assert(storage.write(t,u));
        Tank restored;UI view;Progress reader;
        assert(reader.open(restored,view) && restored.count(Life::Fish)==8);
        for(size_t j=0;j<t.refuge.size();++j) {
            const auto fish=t.refuge[j].gene.id;
            assert(fish && fish==restored.refuge[j].gene.id && restored.history(fish));
            assert(restored.journal.dates(*restored.history(fish)).rests==t.journal.dates(*t.history(fish)).rests);
        }
        assert(restored.history(id)->meals==t.history(id)->meals);
    }
    std::puts("PASS refuge rotation days=3650 full tank, four slots, identities and diaries");
}
static void dailyVisits() {
    Flash memory;attach(memory);
    Tank t;UI u;Progress writer;assert(writer.open(t,u));
    unsigned replacements=0,blocked=0,conflicts=0;
    unsigned winners[3]{};
    bool mixed[6][6][3]{};
    uint32_t seed=0x43a189c7u;
    for(unsigned day=0;day<3650;++day) {
        t.state.seconds=day*86400u+3600;
        u.prismView={uint8_t(1+day%2),uint8_t(day%21),0,0};
        const int tier=day%6,hand=(day/6)%6,typed=(day/36)%3;
        mixed[tier][hand][typed]=true;
        if(day) {
            char id[20];std::snprintf(id,sizeof(id),"unword,%08x",t.floatingText.items[0].id);
            action(t,id);action(t,"visit,0");action(t,"erase,0");
            char prior[20];std::snprintf(prior,sizeof(prior),"unword,%08x",t.floatingText.items[1].id);
            action(t,prior);
            action(t,"handword,"+std::to_string(hand)+"3c,000080ffff02");
            assert(std::string_view(play::apply(t,id))=="changed");++blocked;++replacements;
        } else action(t,"handword,03c,000080ffff02");
        // Independent raster sizes exercise the three typed masks on flash.
        const unsigned width=8+2*typed,height=11+3*typed;
        char head[32];std::snprintf(head,sizeof(head),"word,%d1200%02x%02x,42,",typed,width,height);
        action(t,std::string(head)+std::string(width*height/2,'f'));
        const auto handId=t.floatingText.items[0].id,typedId=t.floatingText.items[1].id;
        char draw[52];std::snprintf(draw,sizeof(draw),"draw,41,1000%02xf0ff01",128+((3+tier)<<3));
        action(t,draw);
        t.setAuto(day%2==0);
        t.journal.profile=day%2;
        t.rememberView(u.prismView);
        const auto id=t.eco.genes[play::occupied(t,0)].id;
        // Three LAN clients read the same roster. The device serializes
        // their packets, but the first arrival and the selected fish vary.
        auto packet=[&](const std::string& cmd) {
            char tag[10];std::snprintf(tag,sizeof(tag),"@%08x",unsigned(t.roster));
            return cmd+tag;
        };
        auto success=[&](const std::string& message) {
            assert(std::string_view(play::dispatch(t,message))=="ok");
            assert(std::string_view(play::dispatch(t,message))=="changed");
            ++conflicts;
        };
        for(int race=0;race<4;++race) {
            seed=1664525u*seed+1013904223u;
            const auto first=(seed>>8)%3;
            const auto slot=play::occupied(t,0);
            assert(slot==6 && t.eco.genes[slot].id==id);
            const std::string requests[]={packet("visit,0"),packet("refuge,6"),
                                          packet("refuge,"+std::to_string((seed>>16)%6))};
            ++winners[first];success(requests[first]);
            for(unsigned other=0;other<3;++other) if(other!=first) {
                assert(std::string_view(play::dispatch(t,requests[other]))=="changed");
                ++conflicts;
            }
            if(first==1) {
                assert(t.refuge[0].gene.id==id);
                assert(std::string_view(play::dispatch(t,packet("erase,0")))=="wait");
            }
            success(packet(first?"return,0":"visit,0"));
            assert(t.eco.genes[slot].id==id && play::occupied(t,0)==slot);
        }
        t.mealFor(id);
        assert(t.history(id) && t.history(id)->meals==1);
        assert(writer.write(t,u));
        interruptedVisit(memory,day);
        attach(memory);
        Tank restored;UI ui;Progress read;assert(read.open(restored,ui));
        assert(restored.journal.profile==day%2 && restored.history(id) && restored.history(id)->meals==1 && restored.history(id)->lastMeal==day+1);
        for(int i=0;i<2;++i) assert(!std::memcmp(&restored.journal.views[i],&t.journal.views[i],sizeof(PrismView)));
        assert(restored.state.seconds==t.state.seconds && ui.prismView.size()==u.prismView.size());
        assert(ui.prismView.reflected()==u.prismView.reflected());
        assert(restored.care.automatic==t.care.automatic && restored.floatingText.items[0].id==handId);
        assert(restored.floatingText.items[0].width==creativeWidths[hand]);
        const auto& word=restored.floatingText.items[1];
        assert(word.id==typedId && word.text()=="B" && word.size==typed && !word.handwritten());
        assert(word.width==width && word.height==height && word.coverage(width-1,height-1)==3);
        for(int i=0;i<7;i++) {
            const auto& a=t.eco.genes[i];
            const auto& b=restored.eco.genes[i];
            assert(a.id && b.id==a.id && b.mother==a.mother && b.father==a.father && b.generation==a.generation);
            assert(t.state.stock[i].health==restored.state.stock[i].health &&
                   t.state.stock[i].fullness==restored.state.stock[i].fullness &&
                   t.care.fish[i].settling==restored.care.fish[i].settling);
        }
        assert(restored.album.drawings[0].scaleIndex()==unsigned(tier+3) && play::occupied(restored,0)>=0);
        assert(restored.sane(cityCount+1,restored.album) && restored.floatingText.valid());
        t=restored;u=ui;writer=read;
    }
    mounted.reset();
    for(auto& sizes:mixed) for(auto& text:sizes) for(bool seen:text) assert(seen);
    assert(winners[0] && winners[1] && winners[2] && conflicts==3650*4*4);
    std::puts("PASS 3650 interrupted visits, bare beds, replant, swap during cleaning, music retry, low oxygen, mode changes, NVS cuts and retries");
    std::printf("PASS shared visits days=3650 clients=3 sizes=108 conflicts=%u first=%u/%u/%u\n",
                conflicts,winners[0],winners[1],winners[2]);
    std::printf("PASS daily-visits points=3650 hand-and-fish-sizes=6 prism-sizes=21 replacements=%u stale-word-blocked=%u\n",replacements,blocked);
}
int main(int argc,char** argv) {
    assert(argc==2 || argc==3);
    if(std::strcmp(argv[1],"visits")==0) {bootCheck(); dailyVisits(); refugeRotation();}
    else if(std::strcmp(argv[1],"transitions")==0) transitions();
    else if(std::strcmp(argv[1],"cuts")==0) {
        interruptions("two-to-four",StartingPoint::Ninth,Change::Exchange);
        interruptions("first-save",StartingPoint::Fresh,Change::Everything);
        interruptions("fresh-creative",StartingPoint::Existing,Change::Everything);
        interruptions("first-v5-migration",StartingPoint::Legacy,Change::Everything);
        interruptions("migrated-creative",StartingPoint::Migrated,Change::Everything);
        interruptions("checkpoint-only",StartingPoint::Migrated,Change::Checkpoint);
        interruptions("remove-all-words",StartingPoint::Migrated,Change::ClearText);
        interruptions("hand-lettering-and-size",StartingPoint::Existing,Change::Handwriting);
        std::puts("PASS NVS interruptions in all storage journeys");
    } else if(std::strcmp(argv[1],"space")==0) {partitionPressure(false);partitionPressure(true);}
    else if(std::strcmp(argv[1],"active")==0 || std::strcmp(argv[1],"continuous")==0)
        interactiveWear(argc==3?std::stoul(argv[2]):3650,{std::strcmp(argv[1],"continuous")==0});
    else persistence(std::stoul(argv[1]),argc==3 && std::strcmp(argv[2],"legacy")==0,
                     argc==3 && std::strcmp(argv[2],"creative")==0);
}
