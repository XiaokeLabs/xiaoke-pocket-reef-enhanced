// SPDX-License-Identifier: MIT
// Run firmware business logic against local substitutes for NVS, HTTP and radio.
#include "play.hpp"
#include "frame_scene.hpp"
#include <future>
#include "place_rows.hpp"
#include "setup_dns.hpp"
#include "save_schedule.hpp"
#include "cJSON.h"
#include <atomic>
#include <cassert>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

using esp_err_t=int;
struct nvs_handle_t : std::string {
    nvs_handle_t(int=0) {}
    nvs_handle_t(const char* name):std::string(name) {}
    using std::string::operator=;
    nvs_handle_t& operator=(int empty) {assert(!empty);clear();return *this;}
};
constexpr int ESP_ERR_NO_MEM=0x101,ESP_OK=0,ESP_FAIL=-1,ESP_ERR_NVS_NOT_FOUND=-2,ESP_ERR_NVS_INVALID_LENGTH=-3,ReadFault=-4,NVS_READWRITE=1,NVS_READONLY=2;
std::map<std::pair<std::string,std::string>,std::vector<char>> storage;
std::string failedKey,unacknowledgedKey,unreadableKey;
constexpr int ESP_ERR_NVS_INVALID_STATE=-5,ESP_ERR_NVS_REMOVE_FAILED=-6,ESP_ERR_NVS_NOT_INITIALIZED=-7;
int mountFailures=0,remountCount=0,closedHandles=0;
int nvs_flash_deinit() {++remountCount;return ESP_OK;}
int nvs_flash_init() {if(mountFailures){--mountFailures;return ESP_FAIL;}return ESP_OK;}
int nvs_open(const char* ns,int,nvs_handle_t* key) {*key=ns;return ESP_OK;}
void nvs_close(const nvs_handle_t&) {++closedHandles;}
int nvs_commit(const nvs_handle_t&) {return ESP_OK;}
int nvs_set_blob(const nvs_handle_t& ns,const char* key,const void* source,size_t count) {
    if(failedKey==key)return ESP_FAIL;
    auto data=static_cast<const char*>(source);
    storage[{ns,key}]={data,data+count};
    return unacknowledgedKey==key?ESP_FAIL:ESP_OK;
}
int nvs_get_blob(const nvs_handle_t& ns,const char* key,void* dest,size_t* capacity) {
    if(unreadableKey==key) return ReadFault;
    const auto at=storage.find({ns,key});
    if(at==storage.end())return ESP_ERR_NVS_NOT_FOUND;
    if(*capacity<at->second.size())return ESP_FAIL;
    *capacity=at->second.size();
    std::memcpy(dest,at->second.data(),*capacity);
    return ESP_OK;
}
int nvs_get_str(const nvs_handle_t& ns,const char* key,char* dest,size_t* count) {
    return nvs_get_blob(ns,key,dest,count);
}
int nvs_set_u8(const nvs_handle_t& ns,const char* key,uint8_t value) {
    return nvs_set_blob(ns,key,&value,sizeof(value));
}
int nvs_get_u8(const nvs_handle_t& ns,const char* key,uint8_t* dest) {
    size_t size=1;return nvs_get_blob(ns,key,dest,&size);
}

constexpr int HTTPD_400_BAD_REQUEST=400,HTTPD_500_INTERNAL_SERVER_ERROR=500;
constexpr int HTTP_GET=1,HTTP_POST=2,HTTPD_403_FORBIDDEN=403;
struct httpd_req_t {
    std::string body,response,host,target;
    int method=HTTP_GET;
    size_t content_len=0,received=0;
    int status=200;
    explicit httpd_req_t(std::string input):body(std::move(input)),content_len(body.size()) {}
};
int httpd_resp_send_err(httpd_req_t* req,int status,const char* message) {
    req->status=status;req->response=message;return ESP_OK;
}
int httpd_resp_set_type(httpd_req_t*,const char*) {return ESP_OK;}
int httpd_resp_set_status(httpd_req_t* req,const char* value) {req->status=std::atoi(value);return ESP_OK;}
int httpd_resp_set_hdr(httpd_req_t* req,const char* key,const char* value) {
    if(!strcmp(key,"Location"))req->target=value;
    return ESP_OK;
}
int httpd_resp_sendstr(httpd_req_t* req,const char* value) {req->response=value;return ESP_OK;}
int httpd_req_get_hdr_value_str(httpd_req_t* req,const char* name,char* output,size_t cap) {
    return strlcpy(output,!strcmp(name,"Host")?req->host.c_str():"application/json",cap)<cap?ESP_OK:ESP_FAIL;
}
int httpd_req_recv(httpd_req_t* req,char* output,size_t cap) {
    const size_t size=std::min<size_t>(cap,1+req->received%19);
    std::memcpy(output,req->body.data()+req->received,size);
    req->received+=size;
    return size;
}

namespace band {
std::string catalog;
const char* placeTable=nullptr;
const char* placeTableEnd=nullptr;
std::mutex guard;
int modem=0;
int* cellular=nullptr;
std::atomic<bool> hasIP{false};
bool setupWanted=false;
std::atomic<bool> reload{false};
std::atomic<int> location{0};
std::atomic<unsigned> revision{0};
int requests=0;
bool upstream=true;
struct FetchGate {std::promise<void> entered,resume;};
FetchGate* slowRequest=nullptr;
bool fetch(double,double,Weather& out) {
    ++requests;
    if(slowRequest) {
        slowRequest->entered.set_value();
        assert(slowRequest->resume.get_future().wait_for(std::chrono::seconds(20))==std::future_status::ready);
    }
    if(!upstream)return false;
    out={Sky::Rain,190,true};
    return true;
}
void requestSetup(bool active) {setupWanted=active;}

struct Address {unsigned addr=0;};
struct esp_netif_ip_info_t {Address ip,netmask;};
using esp_netif_t=esp_netif_ip_info_t;
using httpd_handle_t=int*;
int serverToken=0;
bool networkReady=true;
int esp_netif_get_ip_info(esp_netif_t* current,esp_netif_ip_info_t* next) {
    *next=*current;return networkReady?ESP_OK:ESP_FAIL;
}
struct PlayServer {
    httpd_handle_t handle=nullptr;
    esp_netif_ip_info_t ip{};
    Invitation invitation{};
    unsigned starts=0;
    bool start(esp_netif_t*,esp_netif_ip_info_t next) {
        ip=next;handle=&serverToken;++starts;
        std::strcpy(invitation.address,"192.168.1.50:8080");
        std::strcpy(invitation.pin,"123456");
        return true;
    }
    void stop(){handle=nullptr;}
};
extern NetworkView status;
bool openSetup(httpd_handle_t& server,int) {
    server=&serverToken;status.setup=true;std::strcpy(status.password,"1234512345");return true;
}
int dnsFailures=0,httpFailures=0,dnsStops=0,httpStops=0;
int configureSetupDns(void*) {++dnsStops;return ESP_OK;}
int esp_netif_tcpip_exec(int (*callback)(void*),void* value) {
    assert(!value);
    if(dnsFailures){--dnsFailures;return ESP_FAIL;}
    return callback(value);
}
int httpd_stop(httpd_handle_t handle) {
    assert(handle==&serverToken);
    if(httpFailures){--httpFailures;return ESP_FAIL;}
    ++httpStops;return ESP_OK;
}
void esp_wifi_set_mode(int) {}
void esp_wifi_disconnect() {}

int reboots=0;
void esp_restart() {++reboots;}
template<class... T> void ESP_LOGW(T...) {}
#include "business_firmware.inc"
}

namespace {
using namespace band;
void assertBootRecovery() {
    Tank source;UI ui;Progress seed;
    assert(seed.open(source,ui));
    source.state.seconds=12345;ui.volume=4;
    assert(play::apply(source,"word,012000101,41,c0")==std::string_view("ok"));
    assert(seed.write(source,ui));
    const auto old=storage;
    Tank current;UI view;Progress startup;
    mountFailures=1;unreadableKey="tank6a";int attempts=0;
    const auto closed=closedHandles;
    startup.awaitStorage(current,view,[&](unsigned seconds){
        constexpr unsigned waits[]={1,2,4,8,16,30,30};
        assert(attempts<7 && seconds==waits[attempts]);
        assert(!startup.write(current,view) && storage==old);
        if(++attempts==7) unreadableKey.clear();
    });
    assert(attempts==7 && closedHandles-closed==6);
    assert(view.volume==4 && current.state.seconds==12345 && current.floatingText.items[0].text()=="A");
    assert(play::dispatch(current,"word,012000101,42,c0@00000001")==std::string_view("ok"));
    assert(startup.write(current,view));
    Tank restored;Progress reboot;
    assert(reboot.open(restored,ui) && restored.floatingText.items[1].text()=="B");
    storage.clear();
    for(const auto key:{"sound","volume","prism1","words1"}) {
        storage.clear();
        Tank original;
        assert(play::apply(original,"word,012000101,41,c0")==std::string_view("ok"));
        original.state.seconds=4900;
        const PrismView prism{1,12,2,-3};
        SnapshotV5 snapshot;original.storePrefix(snapshot);
        nvs_set_blob("reefband","tank5",&snapshot,sizeof(snapshot));
        nvs_set_blob("reefband","words1",&original.floatingText,sizeof(original.floatingText));
        nvs_set_blob("reefband","prism1",&prism,sizeof(prism));
        nvs_set_u8("reefband","volume",4);
        nvs_set_u8("reefband","sound",0);
        const auto before=storage;
        Tank loaded;UI panel;Progress first;
        unreadableKey=key;int retries=0;
        first.awaitStorage(loaded,panel,[&](unsigned seconds) {
            assert(++retries==1 && seconds==1 && !first.write(loaded,panel) && storage==before);
            unreadableKey.clear();
        });
        assert(retries==1 && storage==before && loaded.state.seconds==4900);
        assert(panel.volume==4 && !panel.soundOn && panel.prismView.left()==prism.left());
        assert(loaded.floatingText.items[0].text()=="A" && first.write(loaded,panel));
        Tank migrated;Progress next;UI view;
        assert(next.open(migrated,view) && migrated.floatingText.items[0].text()=="A");
        assert(view.volume==4 && !view.soundOn && view.prismView.left()==prism.left());
    }
    std::puts("PASS legacy sound, volume, prism and text faults defer migration until retry");
    storage.clear();
    std::puts("PASS boot-time mount and read failures block edits, close handles and preserve old and new ink");
}
void assertAppearance() {
    storage.clear();
    Tank t;UI ui;Progress save;
    assert(save.open(t,ui));
    auto apply=[&](const char* arg){return std::string_view(play::apply(t,arg));};
    assert(t.count(Life::Fish)==6 && t.count(Life::Empty)==2 && t.eco.discovered()==0x30f);
    assert(t.eco.genes[4].shape==mantaKind && t.eco.genes[5].shape==jellyKind);
    assert(!t.eco.neon() && apply("theme,1")=="ok");
    assert(apply("skin,2")=="invalid" && apply("admit,7")=="invalid");
    assert(apply("skin,1")=="ok" && t.eco.neon() && t.eco.palette()==1);
    assert(apply("theme,0")=="ok" && t.eco.neon() && !t.eco.palette());
    assert(apply("theme,1")=="ok" && apply("admit,8")=="ok");
    assert(apply("admit,9")=="ok" && apply("admit,9")=="occupied");
    assert((t.eco.discovered()&768)==768 && !(t.eco.badges&(1<<9)));
    auto ray=t.eco.genes[6].id,jelly=t.eco.genes[7].id;
    assert(ray!=jelly && t.history(ray) && t.history(jelly));
    assert(apply("refuge,6")=="ok" && t.refuge[0].gene.shape==mantaKind);
    assert(save.write(t,ui));
    Tank other;Progress resume;UI next;
    assert(resume.open(other,next) && other.eco.neon() && other.eco.palette()==1);
    assert(other.refuge[0].gene.id==ray && other.eco.genes[7].shape==jellyKind);
    assert(other.eco.genes[7].id==jelly && other.history(jelly) && other.history(ray));
    assert(std::string_view(play::apply(other,"return,0"))=="ok");
    assert(std::string_view(play::apply(other,"skin,0"))=="ok");
    assert(other.eco.genes[6].id==ray && !other.eco.neon() && other.eco.palette()==1);
    assert(other.eco.discovered()==t.eco.discovered() && other.eco.valid());
    other.eco.theme=0x84;assert(!other.eco.valid());
    storage.clear();
    std::puts("PASS skin, independent backdrop, discovery, refuge and journal recovery");
}
void assertProgress() {
    Tank original;UI ui;Progress save;
    assert(save.open(original,ui));
    assert(play::apply(original,"draw,41,80808001ff01")==std::string_view("ok"));
    original.setAuto(false);
    original.chooseToy(2);original.setToyEnabled(false);
    original.addDirt(157,5);original.state.seconds=1450;
    assert(original.lagoon.farewellMusic());
    original.lagoon.setFarewellMusic(false);
    assert(original.autoDanceEnabled());
    original.setAutoDance(false);
    original.farewell.age=.35f;
    ui.soundOn=false;ui.volume=4;ui.prismView={1,12,2,-3};
    assert(play::apply(original,"word,012000101,41,c0")==std::string_view("ok"));
    assert(save.write(original,ui) && !original.textDirty);
    Tank restored;UI loaded;
    Progress reopen;
    assert(reopen.open(restored,loaded));
    assert(restored.album.drawings[0].size==2 && restored.state.seconds==1450 &&
           restored.deposits.bottom[157]==5 && restored.count(Life::Fish)==7 && !restored.care.automatic);
    assert(!restored.lagoon.farewellMusic() && !restored.farewell.active());
    assert(!restored.autoDanceEnabled());
    restored.setAutoDance(true);
    assert(restored.autoDanceEnabled() && !restored.lagoon.farewellMusic());
    assert(!restored.toyEnabled() && restored.state.toy==2);
    original.setToyEnabled(true);original.setAutoDance(true);
    assert(!loaded.soundOn && loaded.volume==4 && loaded.view().reflected() && loaded.view().dy==-3);
    assert(restored.floatingText.valid() && restored.floatingText.items[0].text()=="A");
    assert(play::apply(original,"word,012000101,42,c0")==std::string_view("ok"));
    failedKey="text6a";assert(!save.write(original,ui) && original.textDirty);failedKey.clear();
    const auto beforeRetry=storage;
    mountFailures=1;
    assert(!save.write(original,ui) && original.textDirty && storage==beforeRetry);
    assert(save.write(original,ui) && !original.textDirty && remountCount==2);
    {Tank check;UI panel;Progress reader;
     assert(reader.open(check,panel) && check.toyEnabled() && check.state.toy==2);
     assert(check.autoDanceEnabled() && !check.lagoon.farewellMusic());}
    std::puts("PASS external dance opt-out, re-enable and retry independent of farewell");
    std::cout<<"PASS toy switch, selection, restore and retry\n";
    std::cout<<"PASS delayed remount failure retains pending ink and committed slots\n";
    assert(play::apply(original,"draw,42,80808001ff01")==std::string_view("ok"));
    failedKey="tank6b";assert(!save.write(original,ui));failedKey.clear();
    Tank previous;UI oldSettings;Progress old;
    assert(old.open(previous,oldSettings) && !previous.album.drawings[1].size);
    assert(save.write(original,ui));
    Tank retried;UI again;Progress retry;
    assert(retry.open(retried,again) && retried.album.drawings[1].size==2);

    // The new checkpoint is durable, even though the storage API sent an error.
    assert(play::apply(original,"word,012000101,43,c0")==std::string_view("ok"));
    unacknowledgedKey="tank6a";
    assert(!save.write(original,ui) && original.textDirty);
    unacknowledgedKey.clear();
    original.state.seconds+=60;
    unreadableKey="tank6a";
    assert(!save.write(original,ui) && original.textDirty);
    unreadableKey.clear();
    assert(save.write(original,ui) && !original.textDirty);
    assert(retry.open(retried,again) && retried.state.seconds==1510 &&
           retried.floatingText.items[2].text()=="C");
    storage[{"reefband","text6a"}].resize(5);
    assert(retry.open(retried,again) && retried.state.seconds==1450 &&
           retried.floatingText.items[2].text()=="C");
    std::cout<<"PASS checkpoint-retry post-commit error, transient reads and previous generation fallback\n";

    {
        struct OldPrefix {
            SnapshotV5 snapshot{};
            uint64_t sequence=1,albumSequence=0,textSequence=0;
            PrismView prism{1,12,2,-3};
            uint8_t volume=2,sound=1,albumBank=0,textBank=0;
        };
        struct Old:OldPrefix { Lagoon lagoon{}; } legacy;
        Tank previous;previous.state.seconds=7200;previous.fishGroup(2);
        previous.state.stock[0].health=83;
        previous.storePrefix(legacy.snapshot);legacy.lagoon=previous.lagoon;
        // Legacy catch expiry, hunter and arbitrary tail padding.
        legacy.lagoon.shoal.nursery={93600,7,255,255};
        std::vector<uint8_t> packed(4+(sizeof(Old)+7)/8);
        std::memcpy(packed.data(),"RFZ7",4);
        const uint8_t* data=reinterpret_cast<const uint8_t*>(&legacy);
        for(size_t i=0;i<sizeof(Old);++i) if(data[i]) {
            packed[4+i/8]|=1u<<(i%8);packed.push_back(data[i]);
        }
        for(bool compressed:{false,true}) {
            storage.clear();
            nvs_set_blob("reefband","tank6b",compressed?packed.data():data,compressed?packed.size():sizeof(Old));
            Tank upgraded;UI u;Progress p;
            assert(p.open(upgraded,u) && upgraded.toyEnabled() && upgraded.lagoon.shoal.fish()==8 &&
                   upgraded.lagoon.shoal.nursery.current() && !upgraded.lagoon.shoal.nursery.wait &&
                   upgraded.state.seconds==7200 && upgraded.state.stock[0].health==83 && u.prismView.dy==-3);
            upgraded.journal.profile=1;u.prismView={1,1,1,0};upgraded.rememberView(u.prismView);
            upgraded.diary(upgraded.eco.genes[0].id).meals=17000;
            assert(p.write(upgraded,u));
            Tank check;UI ui;Progress reader;
            assert(reader.open(check,ui) && check.journal.valid() && check.journal.profile==1 &&
                   check.journal.views[0].dy==-3 && check.journal.views[1].dx==1 &&
                   check.history(check.eco.genes[0].id)->meals==17000);
        }
        struct Eighth:Old {JournalV8 journal{};} v8;
        static_cast<Old&>(v8)=legacy;v8.journal=previous.journal;
        v8.journal.lives[0].meals=302;
        const auto id=v8.journal.lives[0].id;
        const auto* raw=reinterpret_cast<const uint8_t*>(&v8);
        packed.assign(4+(sizeof(v8)+7)/8,0);
        std::memcpy(packed.data(),"RFZ8",4);
        for(size_t i=0;i<sizeof(v8);++i) if(raw[i]) {
            packed[4+i/8]|=1u<<(i%8);packed.push_back(raw[i]);
        }
        for(bool compressed:{false,true}) {
            storage.clear();
            nvs_set_blob("reefband","tank6b",compressed?packed.data():raw,compressed?packed.size():sizeof(v8));
            Tank imported;UI u;Progress p;assert(p.open(imported,u));
            auto entry=imported.history(id);
            assert(entry && entry->meals==302 && !imported.journal.dates(*entry).firstMeal);
            imported.state.seconds=86400;
            imported.mealFor(id);imported.restFor(id);imported.returnedHome(id);
            assert(p.write(imported,u));
            Tank back;UI view;Progress next;assert(next.open(back,view));
            entry=back.history(id);
            assert(entry && entry->meals==303);
            auto dates=back.journal.dates(*entry);
            assert(!dates.firstMeal && dates.firstRest==2 && dates.rests==1 && dates.returned==2);
        }
        // Recreate a full, pre-upgrade tank with no ray or jellyfish.
        struct Ninth:Old {JournalV9 journal{};} v9;
        Tank full;
        full.eco.badges=0;full.eco.seen=255;
        for(int i=0;i<8;++i) {
            full.state.stock[i]=Tank::fry();full.eco.genes[i].shape=i;
            full.mealFor(full.eco.genes[i].id);
        }
        for(int i=0;i<2;++i) {
            full.refuge[i]={Tank::fry(),{},Gene{uint16_t(21+i)}};
            full.restFor(21+i);
        }
        full.storePrefix(v9.snapshot);v9.journal=full.journal;
        packed.assign(4+(sizeof(v9)+7)/8,0);
        std::memcpy(packed.data(),"RFZ9",4);
        raw=reinterpret_cast<const uint8_t*>(&v9);
        for(size_t i=0;i<sizeof(v9);++i) if(raw[i]) {
            packed[4+i/8]|=1u<<(i%8);packed.push_back(raw[i]);
        }
        for(bool compressed:{false,true}) {
            storage.clear();
            nvs_set_blob("reefband","tank6b",compressed?packed.data():raw,compressed?packed.size():sizeof(v9));
            Tank a;UI ui;Progress p;assert(p.open(a,ui));
            assert(a.eco.discovered()==255 && a.count(Life::Fish)==8);
            for(int i=0;i<8;++i) assert(a.eco.genes[i].shape==i && a.history(i+1)->meals==1);
            assert(a.refuge[1].gene.id==22 && a.refuge[2].fish.life==Life::Empty && !a.refuge[3].gene.id);
            assert(a.journal.dates(*a.history(21)).rests==1);
            auto packet=[&](const char* cmd){return std::string_view(play::dispatch(a,cmd));};
            assert(packet("welcome,87")=="changed" && packet("welcome,88@00000001")=="invalid");
            assert(packet("welcome,84@00000001")=="ok" && packet("welcome,95@00000001")=="changed");
            assert(packet("welcome,95@00000002")=="ok" && packet("welcome,90@00000003")=="occupied");
            assert(a.eco.genes[4].shape==8 && a.eco.genes[5].shape==9 && a.refuge[2].gene.id==5 && a.refuge[3].gene.id==6);
            for(int i=0;i<4;++i) {
                a.eco.visitors[i].id=100+i;a.guests[i]=Tank::fry();
                a.mealFor(100+i);a.restFor(100+i);
            }
            assert(p.write(a,ui));
            Tank b;UI view;Progress reopen;assert(reopen.open(b,view));
            for(size_t i=0;i<Journal::count;++i) {
                const auto& e=a.journal.entry(i);auto h=b.history(e.id);
                assert(e.id && h && h->meals==e.meals && a.journal.dates(e).rests==b.journal.dates(*h).rests);
            }
            assert(b.refuge[2].gene.id==5 && b.refuge[3].gene.id==6 && b.history(103)->meals==1);
            storage[{"reefband","tank6a"}].resize(3);
            Tank fallback;Progress recover;assert(recover.open(fallback,view));
            assert(fallback.eco.discovered()==255 && fallback.eco.genes[5].id==6 && !fallback.refuge[2].gene.id);
        }
        std::puts("PASS four resting slots, raw and RFZ9 upgrade, 16 identities and rollback");
        std::puts("PASS raw and RFZ8 diary migration, no invented milestones, reload after upgrade");
        std::puts("PASS legacy raw and RFZ7 compressed records, diary and dual prism profiles");
    }
    {
        // Real previous-generation layout, without the lagoon extension or packing.
        struct Legacy {
            SnapshotV5 snapshot{};
            uint64_t sequence=1,albumSequence=0,textSequence=0;
            PrismView prism{1,12,2,-3};
            uint8_t volume=2,sound=1,albumBank=0,textBank=0;
        } v6;
        storage.clear();
        Tank source;
        source.state.seconds=91123;source.addDirt(156,8);
        source.storePrefix(v6.snapshot);
        nvs_set_blob("reefband","tank6b",&v6,sizeof(v6));
        Tank upgraded;UI config;Progress writer;
        assert(writer.open(upgraded,config) && upgraded.state.seconds==91123 &&
               upgraded.deposits.bottom[156]==8 && !upgraded.lagoon.shoal.enabled &&
               config.view().dy==-3 && config.volume==2);
        assert(upgraded.fishGroup(3));
        upgraded.lagoon.shoal.capture(2,7);
        assert(upgraded.gardenEdit(0,3,{148,199})==std::string_view("ok"));
        assert(writer.write(upgraded,config));
        Tank back;UI current;Progress reader;
        assert(reader.open(back,current) && back.species(3)==3 && back.lagoon.shoal.caught==1 &&
               back.lagoon.shoal.lastCatch.hunter==7 && back.lagoon.shoal.mode==2);
        storage[{"reefband","tank6a"}].resize(4);
        Tank older;Progress fallback;
        assert(fallback.open(older,current) && older.state.seconds==91123 && !older.lagoon.shoal.enabled);
        std::cout<<"PASS ecology-v6 raw checkpoint, settings, upgrade, catch history and damaged slot fallback\n";
    }
    Tank clean;
    for(unsigned era=1;era<=4;++era) {
        storage.clear();
        clean.state.seconds=1200+era;
        auto key="tank"+std::to_string(era);
        if(era==1) nvs_set_blob("reefband",key.c_str(),&clean.state,sizeof(Save));
        if(era==2) nvs_set_blob("reefband",key.c_str(),static_cast<const SnapshotV2*>(&clean),sizeof(SnapshotV2));
        if(era==3) {
            SnapshotV3 legacy;
            legacy.adoptLegacy(static_cast<const SnapshotV2&>(clean));
            nvs_set_blob("reefband",key.c_str(),&legacy,sizeof(legacy));
        }
        if(era==4) {
            SnapshotV4 legacy;
            legacy.adoptLegacy(static_cast<const SnapshotV2&>(clean));
            legacy.eco.completedDays=255;legacy.eco.meals=65535;
            legacy.care.found=255;legacy.care.bed[1].dirt=8;
            legacy.restorePositions();
            legacy.deposits.bottom[106]-=2;legacy.deposits.bottom[109]+=2;
            assert(legacy.sane(cityCount+1,{}));
            nvs_set_blob("reefband",key.c_str(),&legacy,sizeof(legacy));
        }
        Tank migrated;UI view;Progress store;
        assert(store.open(migrated,view) && migrated.state.seconds==1200+era &&
               migrated.count(Life::Fish)==6 && migrated.sane(cityCount+1,migrated.album));
        if(era==4) {
            assert(migrated.eco.completedDays==255 && migrated.eco.meals==65535 && migrated.foundShells()==255);
            assert(migrated.deposits.bottom[109]==2);
            migrated.state.seconds=31536000;
            migrated.eco.completedDays=365;
            migrated.eco.meals=145816;
            migrated.eco.cleaners[1].meals=70270;
            migrated.shells=365;
        }
        assert(store.write(migrated,view));
    }
    storage[{"reefband","words1"}].assign(25,'a');
    Tank corruptText;UI validSettings;Progress validTank;
    assert(validTank.open(corruptText,validSettings) && !corruptText.floatingText.items[0].id &&
           corruptText.state.seconds==31536000);
    assert(corruptText.eco.completedDays==365 && corruptText.eco.meals==145816 &&
           corruptText.eco.cleaners[1].meals==70270 && corruptText.foundShells()==365 &&
           corruptText.deposits.bottom[109]==2);
    corruptText.state.seconds=315360000;
    corruptText.eco.completedDays=3650;
    corruptText.eco.meals=539130;
    corruptText.eco.cleaners[1].meals=703650;
    corruptText.shells=3650;
    assert(validTank.write(corruptText,validSettings));
    Tank decade;UI decadeSettings;Progress decadeSave;
    assert(decadeSave.open(decade,decadeSettings) && decade.state.seconds==315360000 &&
           decade.eco.completedDays==3650 && decade.eco.meals==539130 &&
           decade.eco.cleaners[1].meals==703650 && decade.foundShells()==3650);
    std::cout<<"PASS decade-storage time, care counters, challenges and shells persisted\n";
    storage[{"reefband","tank6a"}].resize(5);
    storage[{"reefband","tank6b"}].resize(5);
    Tank untouched;UI defaults;Progress corrupted;
    assert(!corrupted.open(untouched,defaults) && !corrupted.write(untouched,defaults));
    storage.clear();
    Tank exiting;UI settings;Progress exitStore;
    assert(exitStore.open(exiting,settings));
    exiting.state.seconds=800;
    assert(exitStore.write(exiting,settings));
    const auto saved=storage;
    exiting.state.seconds=843;
    replayRestart({Control::Primary});
    assert(reboots==0);
    replayRestart({Control::Restart});
    assert(reboots==1 && storage==saved);
    Tank resumed;Progress afterExit;
    assert(afterExit.open(resumed,settings) && resumed.state.seconds==800);
    std::cout<<"PASS BOOT restart once, previous snapshot intact without a forced write\n";

    storage.clear();
    TextCollection empty;
    empty.sequence=37;
    nvs_set_blob("reefband","words1",&empty,sizeof(empty));
    Progress import;
    Tank imported;
    assert(import.open(imported,settings) && imported.floatingText.sequence==37);
    assert(import.write(imported,settings));
    Progress replay;
    assert(replay.open(resumed,settings));
    assert(play::apply(resumed,"word,012000101,41,c0")==std::string_view("ok"));
    assert(resumed.floatingText.items[0].id==38);
    assert(play::apply(resumed,"unword,00000025")==std::string_view("changed"));
    assert(resumed.floatingText.items[0].id==38);
    std::cout<<"PASS text-id empty legacy collection preserves the next decoration ID\n";
}
void assertSaveSchedule() {
    SaveSchedule saves{100};
    assert(!saves.due(101,false,false));
    assert(!saves.due(5099,true,false) && saves.due(5100,true,false));
    assert(saves.due(101,true,true));
    saves.completed(200,false);
    assert(!saves.due(30199,true,true) && saves.due(30200,false,false));
    saves.completed(30200,true);
    const auto next=30200+SaveSchedule::normalInterval;
    assert(!saves.due(next-1,false,false) && saves.due(next,false,false));
    Tank cleaning;Climate climate;
    cleaning.setAuto(false);
    cleaning.addDirt(5,9);cleaning.addDirt(90,9);cleaning.addDirt(200,9);
    assert(cleaning.sweep(Action::Vacuum));
    uint8_t zones=0;
    for(int t=0;t<60 && !cleaning.completedJobs;++t) {
        zones|=1<<cleaning.job.zone;
        cleaning.advance(.25f,climate);cleaning.advance(.25f,climate);
        cleaning.advance(.25f,climate);cleaning.advance(.25f,climate);
    }
    assert(zones==7 && cleaning.job.action==Action::Idle && cleaning.completedJobs==1);
    assert(!cleaning.deposits.bottom[5] && !cleaning.deposits.bottom[90] && !cleaning.deposits.bottom[200]);
    assert(saves.due(40000,true,false));
    std::cout<<"PASS save-schedule periodic, explicit, creative, multi-zone completion and retry throttling\n";
}

void assertDecadeSaveCadence() {
    constexpr uint32_t weekMinutes=7*24*60,decadeMinutes=3650*24*60;
    Tank tank;UI ui;Progress storageHandle;
    assert(storageHandle.open(tank,ui));
    assert(play::apply(tank,"draw,41,808080018801")==std::string_view("ok"));
    assert(play::apply(tank,"word,012000101,42,c0")==std::string_view("ok"));
    ui.prismView={1,12,2,-2};
    assert(tank.admit(mantaKind));
    assert(std::string_view(play::apply(tank,"refuge,7"))=="ok");
    assert(tank.admit(jellyKind));
    const auto ray=tank.refuge[0].gene.id,jelly=tank.eco.genes[7].id;
    assert(ray && jelly && ray!=jelly);
    tank.eco.theme=1;
    SaveSchedule saves{0};
    unsigned restarts=0,writes=0;
    for(uint32_t minute=1;minute<=decadeMinutes;++minute) {
        tank.eco.setNeon((minute/weekMinutes)%2);
        tank.state.seconds=minute*60;
        tank.eco.completedDays=minute/1440;
        tank.shells=minute/1440;
        tank.eco.meals=minute/10;
        const uint64_t now=uint64_t(minute)*60000;
        if(!saves.due(now,false,false)) continue;
        assert(storageHandle.write(tank,ui));
        saves.completed(now,true);
        ++writes;
        if(minute%weekMinutes && minute!=decadeMinutes) continue;
        Tank restored;UI view;Progress readBack;
        assert(readBack.open(restored,view));
        assert(restored.eco.neon()==tank.eco.neon() && restored.eco.palette()==1);
        assert(restored.refuge[0].gene.id==ray && restored.refuge[0].gene.shape==mantaKind);
        assert(restored.eco.genes[7].id==jelly && restored.eco.genes[7].shape==jellyKind);
        assert(restored.history(ray) && restored.history(jelly) && (restored.eco.discovered()&768)==768);
        assert(restored.state.seconds==tank.state.seconds && restored.foundShells()==tank.shells &&
               restored.eco.completedDays==tank.eco.completedDays && restored.eco.meals==tank.eco.meals);
        assert(restored.album.drawings[0].size==2 && restored.floatingText.items[0].text()=="B");
        assert(view.prismView.mode==1 && view.prismView.dx==2 && view.prismView.dy==-2);
        if(minute%weekMinutes==0)++restarts;
    }
    assert(storage.size()==4 && restarts==521 && writes==350400);
    std::cout<<"PASS decade-save-cadence minutes="<<decadeMinutes<<" weekly-restores="<<restarts
             <<" saves="<<writes<<" logical-keys="<<storage.size()<<'\n';
}

void assertSetup() {
    storage.clear();
    std::ifstream input("main/weather_places.tsv");
    std::ifstream packed(PLACE_FIXTURE,std::ios::binary);
    catalog.assign(std::istreambuf_iterator<char>(packed),{});
    assert(!catalog.empty());
    placeTable=catalog.data();placeTableEnd=placeTable+catalog.size();
    PlaceRows rows(placeTable,catalog.size());
    std::string restored;
    assert(rows.stream([&](const char* p,size_t n){restored.append(p,n);return true;}));
    assert(restored==std::string(std::istreambuf_iterator<char>(input),{}));
    assert(catalog.size()<restored.size()/2);
    PlaceRows aborted(placeTable,catalog.size()),cut(placeTable,catalog.size()-1);
    assert(!aborted.stream([](const char*,size_t){return false;}));
    assert(!cut.stream([](const char*,size_t){return true;}));
    auto save=[](const std::string& body,int expected) {
        httpd_req_t request(body);
        assert(saveNetwork(&request)==ESP_OK && request.status==expected);
        return request.response;
    };
    const char ssid[]="Launcher fixture",pass[]="test-only-secret";
    nvs_set_blob("network","ssid",ssid,sizeof(ssid));nvs_set_blob("network","pass",pass,sizeof(pass));
    readConfig(0);assert(inheritedWifi && std::string(profile.ssid)==ssid);
    httpd_req_t view("");
    assert(settings(&view)==ESP_OK && view.response.find(ssid)!=std::string::npos &&
           view.response.find(pass)==std::string::npos);
    save(R"({"ssid":"Shop fixture","password":""})",200);
    assert(reload && !inheritedWifi && !profile.password[0]);
    readConfig(0);assert(!inheritedWifi && std::string(profile.ssid)=="Shop fixture");
    save(R"({"ssid":"","password":"test"})",400);
    failedKey="wifi_local";save(R"({"ssid":"Retry fixture","password":"local-pass"})",500);failedKey.clear();
    assert(std::string(profile.ssid)=="Shop fixture");
    save(R"({"ssid":"Retry fixture","password":"local-pass"})",200);
    cellular=&modem;save(R"({"ssid":"Hidden","password":""})",400);cellular=nullptr;
    save(R"({"place":"Unavailable"})",400);

    input.clear();input.seekg(0);
    std::string row;
    int positions=0;
    for(unsigned index=0;std::getline(input,row);++index) if(index) {
        size_t tab=0;
        for(int i=0;i<3;++i) {tab=row.find('\t',tab);assert(tab!=std::string::npos);++tab;}
        const std::string key=row.substr(0,tab-1);
        if(key.size()>=sizeof(place.key))continue;
        double lat=0,lon=0;
        assert(lookupPlace(key,lat,lon));
        const auto comma=row.find(',',tab);
        assert(comma!=row.npos && lon==std::stod(row.substr(tab,comma-tab)) &&
               lat==std::stod(row.substr(comma+1)));
        if(index%59)continue;
        auto keyJson=std::unique_ptr<cJSON,decltype(&cJSON_Delete)>(cJSON_CreateString(key.c_str()),cJSON_Delete);
        char buffer[256];
        assert(cJSON_PrintPreallocated(keyJson.get(),buffer,sizeof(buffer),false));
        save(std::string("{\"place\":")+buffer+"}",200);
        readConfig(0);assert(status.custom && status.city==customCity && profile.lat==lat && profile.lon==lon);
        ++positions;
    }
    assert(positions>30);
    assert(chooseCity(0) && !chooseCity(customCity+1));
    Forecast forecast;
    hasIP=true;
    forecast.poll(0);assert(status.online && status.weather.sky==Sky::Rain && requests==1);
    forecast.poll(1799);assert(requests==1);
    upstream=false;
    forecast.poll(1800);forecast.poll(1889);assert(requests==2);
    forecast.poll(1890);assert(requests==3);
    hasIP=false;forecast.poll(5401);assert(!status.online && status.weather.sky==Sky::Unknown);
    upstream=true;hasIP=true;
    assert(chooseCity(customCity));
    forecast.poll(5402);assert(requests==4 && status.weather.sky==Sky::Rain);
    // Keep the actual forecast handler suspended in the transport, including
    // at its 30-minute boundary. The main loop must retain access to status.
    Forecast delayed;
    Tank tank;UI ui;
    assert(tank.admit(mantaKind) && tank.admit(jellyKind) && tank.fishGroup(1));
    tank.restorePositions();
    std::vector<uint16_t> pixels(reef::W*reef::H);
    for(int second:{0,1800}) {
        tank.eco.setNeon(second!=0);
        FetchGate gate;
        slowRequest=&gate;
        auto worker=std::async(std::launch::async,[&]{delayed.poll(second);});
        assert(gate.entered.get_future().wait_for(std::chrono::seconds(20))==std::future_status::ready);
        const auto before=tank.state.seconds;
        for(int i=0;i<50;++i) {
            const auto view=networkView();
            assert(view.online && view.weather.sky==Sky::Rain);
            Climate environment{view.weather,{},tank.state.lamp};
            tank.advanceFrame(60,environment);
            FrameScene frame{pixels.data(),tank,environment,view,ui,-1};
            frame.prepare();
            frame.draw(0,reef::H);
        }
        assert(tank.state.seconds==before+3);
        if(second) assert(chooseCity(0));
        gate.resume.set_value();
        worker.get();
        slowRequest=nullptr;
    }
    assert(requests==6 && networkView().weather.sky==Sky::Unknown);
    delayed.poll(1801);
    assert(requests==7 && networkView().weather.sky==Sky::Rain);
    std::cout<<"PASS 100 frames during blocked startup and 30-minute weather requests, stale response ignored\n";
    std::cout<<"PASS settings 2 transports, "<<positions<<" catalog locations and forecast lifecycle\n";
}

void assertSetupPortal() {
    uint8_t msg[setup::dnsCapacity]{};
    const uint8_t ip[]={192,168,4,1};
    uint32_t address;
    std::memcpy(&address,ip,sizeof(address));
    // A query with an EDNS OPT record. Do not copy the extra section.
    const uint8_t query[]={0x9a,0x42,1,0,0,1,0,0,0,0,0,1, 4,'t','e','s','t',0,0,1,0,1,
                           0,0,41,4,0,0,0,0,0,0,0};
    std::memcpy(msg,query,sizeof(query));
    assert(setup::dnsReply(msg,sizeof(query),address)==38);
    assert(msg[0]==0x9a && msg[1]==0x42 && (msg[2]&128) && msg[7]==1 && msg[11]==0);
    assert(msg[22]==0xc0 && msg[23]==12 && !std::memcmp(msg+34,ip,4));
    assert(setup::dnsReply(msg,38,address)==0);
    for (int type:{28,65}) {
        std::memcpy(msg,query,sizeof(query));
        msg[19]=type;
        assert(setup::dnsReply(msg,sizeof(query),address)==22 && !msg[7] && !msg[11]);
    }
    std::memcpy(msg,query,sizeof(query));
    for (size_t length=0;length<22;++length) assert(!setup::dnsReply(msg,length,address));
    msg[12]=0xc0;assert(!setup::dnsReply(msg,sizeof(query),address));

    httpd_req_t probe("");
    probe.host="check.example";
    assert(localSetup<settings>(&probe)==ESP_OK && probe.status==302 && probe.target=="http://192.168.4.1/");
    probe.method=HTTP_POST;
    assert(localSetup<saveNetwork>(&probe)==ESP_OK && probe.status==403 && !probe.received);
    for (auto host:{"192.168.4.1","192.168.4.1:80"}) {
        httpd_req_t page("");
        page.host=host;
        assert(localSetup<settings>(&page)==ESP_OK && page.status==200 && page.target.empty());
    }
    std::cout<<"PASS setup DNS, captive redirect, private settings and manual access\n";
}

void assertNetworkCycle() {
    esp_netif_t lan{{123},{255}};
    PlayServer play;
    httpd_handle_t portal=nullptr;
    int64_t ends=0,nextPlay=0,nextConnect=0;
    auto tick=[&](int64_t now){replayNetworkCycle(&lan,play,portal,now,ends,nextPlay,nextConnect);};
    setupWanted=false;reload=false;hasIP=false;
    tick(0);assert(!play.handle && !portal);
    hasIP=true;
    tick(1);assert(play.handle && status.play.address[0] && play.starts==1);
    lan.ip.addr=124;
    tick(2);assert(play.handle && play.starts==2);
    setupWanted=true;
    tick(3);assert(!play.handle && portal && status.setup && ends==303 && !status.play.address[0]);
    tick(302);assert(portal && status.setup);
    tick(303);assert(!portal && !status.setup && !status.password[0]);
    tick(304);assert(play.handle && play.starts==3);
    setupWanted=true;
    tick(310);assert(portal && !play.handle);
    reload=true;
    tick(311);assert(!hasIP && ends==323);
    tick(323);assert(!portal && !play.handle && !status.password[0]);
    cellular=&modem;hasIP=true;
    tick(400);assert(!play.handle);
    setupWanted=true;
    tick(401);assert(portal && !play.handle);
    setupWanted=false;tick(402);cellular=nullptr;
    networkReady=false;
    tick(403);assert(!portal && !play.handle);
    networkReady=true;hasIP=true;
    for(int i=0;i<100;++i) {
        int t=410+i*5;
        setupWanted=true;tick(t);
        assert(portal && !play.handle && status.setup);
        const auto closed=httpStops,removed=dnsStops;
        setupWanted=false;dnsFailures=1;httpFailures=1;
        tick(t+1);assert(portal && !play.handle && httpStops==closed && dnsStops==removed);
        tick(t+2);assert(portal && !play.handle && httpStops==closed && dnsStops==removed+1);
        tick(t+3);assert(!portal && !status.setup && !status.password[0] && httpStops==closed+1);
        tick(t+4);assert(play.handle && !portal);
    }
    std::puts("PASS 100 setup cycles with DNS and HTTP shutdown retries, no duplicate servers");
}
// Walk the screens with the same debounced events that are dispatched in app_main.
void assertButtonPaths() {
    for(bool round:{false,true}) {
        Tank tank;UI ui;ui.controls.round=round;
        NetworkView net;Page back=Page::Menu;ReefControls keys;
        uint32_t now=UINT32_MAX-300;
        auto tick=[&](bool down,unsigned dt) {
            auto ev=keys.buttons(ui.page,ui.controls,down,false,false,false,down,now+=dt);
            if(ev.action!=Control::None) replayDeviceControl(tank,ui,back,net,ev);
            return ev.action;
        };
        auto click=[&]{
            assert(tick(true,50)==Control::None && tick(true,33)==Control::None);
            assert(tick(false,50)==Control::None);
            return tick(false,33);
        };
        auto pair=[&] {
            assert(click()==Control::None);
            if(ui.page==Page::Tank || ui.page==Page::Setup) {
                assert(click()!=Control::None && tick(false,350)==Control::None);
            } else {
                assert(click()==Control::None && tick(false,350)==Control::Primary);
            }
        };
        auto next=[&] {
            assert(click()==Control::None && tick(false,350)==Control::Next);
        };
        pair();
        assert(ui.page==Page::Menu && ui.row==0 && !tank.care.mealWait);
        for(int i=0;i<4;++i) next();
        pair();
        assert(ui.page==Page::Setup && !setupWanted);
        assert(click()==Control::None && tick(false,350)==Control::Primary && setupWanted);
        pair();
        assert(ui.page==Page::Menu && !setupWanted);
        if(!round) {
            for(int i=0;i<4;++i) next();
            pair();
            assert(ui.page==Page::Prism);
            for(int i=0;i<5;++i) pair();
            assert(ui.page==Page::Tank && ui.view().reflected());
            pair();
        }
        for(int i=0;menuAction(ui.row,ui.controls)!=11;++i) {
            assert(i<menuCount(ui.controls));next();
        }
        pair();
        assert(ui.page==Page::Habitat && !ui.row);
        for(int i=0;i<3;++i) next();
        pair();
        assert(ui.confirmHunt && !tank.lagoon.shoal.enabled);
        pair();
        assert(ui.page==Page::Tank && tank.lagoon.shoal.mode==2);
    }
    // A direction shared with BOOT never starts volume adjustment, even when
    // there is no touch input. The independent confirm button opens Care.
    for(bool touch:{false,true}) {
        ControlMode mode=controlMode(UpKey|DownKey|TouchPanel,touch);
        mode.boot=BootRole::Down;
        ReefControls keys;
        for(unsigned t=0;t<900;t+=10) {
            const bool primary=t<100 || (t>=190 && t<290);
            auto ev=keys.buttons(Page::Tank,mode,primary,false,false,false,false,t);
            assert(ev.action==(t==300?Control::Menu:Control::None));
        }
    }
    std::cout<<"PASS button paths single, round, setup, prism, two-stage predation and shared Down\n";
}
void assertBootReturn() {
    for(int pin:{1,2}) {
        Tank tank;UI ui;ui.controls=controlMode(UpKey|DownKey);
        NetworkView net;Page parent=Page::Menu;ReefControls keys;
        unsigned now=0;
        const auto dispatch=[&](Control a){return replayDeviceControl(tank,ui,parent,net,{a});};
        auto boot=[&](int clicks,Control wanted) {
            int events=0;
            for(unsigned t=0;t<650;t+=2) {
                bool down=t<34 || (clicks==2 && t>=120 && t<154);
                auto event=keys.buttons(ui.page,ui.controls,down,false,false,false,down,now+=2,down?pin:0);
                if(event.action==Control::None)continue;
                assert(++events==1 && event.action==wanted);
                if(clicks==2)assert(t==164);
                else assert(t==394);
                assert(!dispatch(wanted));
            }
            assert(events==1);
        };
        // Try Back on every menu item including a live vacuum target.
        tank.addDirt(10,8);
        for(int row=0;row<menuCount(ui.controls);++row) {
            ui.page=Page::Menu;ui.row=row;
            boot(2,Control::Back);
            assert(ui.page==Page::Tank && tank.job.action==Action::Idle);
            dispatch(Control::Menu);assert(ui.row==row && ui.page==Page::Menu);
        }
        ui.row=11;
        boot(1,Control::Primary);assert(ui.page==Page::Habitat && !ui.row);
        ui.row=3;
        boot(1,Control::Primary);assert(ui.confirmHunt);
        boot(2,Control::Back);
        assert(ui.page==Page::Menu && ui.row==11 && !ui.confirmHunt && !tank.lagoon.shoal.enabled);
        for(int row:{3,4,8,10}) {
            ui.row=row;
            boot(1,Control::Primary);
            if(row==8) {
                assert(ui.page==Page::Prism);
                dispatch(Control::Next);
                assert(ui.calibration.profile!=tank.journal.profile);
                ui.calibration.field=Calibration::Vertical;
            }
            if(row==4) {assert(!setupWanted);boot(1,Control::Primary);assert(setupWanted);}
            boot(2,Control::Back);
            assert(ui.page==Page::Menu && ui.row==row && !setupWanted);
            assert(ui.prismView.mode==PrismView::Off && !tank.journal.profile);
        }
        boot(2,Control::Back);assert(ui.page==Page::Tank);
        dispatch(Control::Previous);assert(ui.page==Page::Climate);
        boot(2,Control::Back);assert(ui.page==Page::Tank);
    }
    std::cout<<"PASS double BOOT both sources, every menu row, cancel calibration/hunt, hotspot and climate parents\n";
}
void assertMenus() {
    for(auto flags:{0,UpKey|DownKey,UpKey|DownKey|BackKey,int(TouchPanel),TouchPanel|RoundPanel}) {
        Tank tank;UI ui;ui.controls=controlMode(flags);
        Page back=Page::Menu;
        NetworkView net;net.city=status.city;
        auto dispatch=[&](Control action){return replayDeviceControl(tank,ui,back,net,{action});};
        dispatch(Control::Menu);assert(ui.page==Page::Menu);
        dispatch(Control::Previous);assert(ui.row==menuCount(ui.controls)-1);
        dispatch(Control::Next);assert(!ui.row);
        for(int row=0;row<menuCount(ui.controls);++row) {
            ui.page=Page::Menu;ui.row=row;
            const int action=menuAction(row,ui.controls);
            if(!action)tank.addDirt(10,8);
            const bool autoBefore=tank.care.automatic;
            const auto toyBefore=tank.state.toy;
            const int oldVolume=ui.volume;
            dispatch(Control::Primary);
            switch(action) {
            case 0:assert(tank.job.action==Action::Vacuum);break;
            case 1:assert(status.city==(net.city+1)%cityCount);break;
            case 2:assert(tank.state.lamp==1);break;
            case 3:assert(ui.page==Page::Climate);dispatch(Control::Back);assert(ui.page==Page::Menu);break;
            case 4:
                assert(ui.page==Page::Setup);
                dispatch(Control::Primary);assert(setupWanted);
                dispatch(Control::Back);assert(!setupWanted && ui.page==Page::Menu);break;
            case 5:assert(!ui.soundOn || oldVolume!=ui.volume);break;
            case 6:assert(tank.state.toy==(toyBefore+1)%3);break;
            case skinAction:
                assert(tank.eco.neon());dispatch(Control::Primary);assert(!tank.eco.neon());break;
            case autoDanceAction:
                assert(!tank.autoDanceEnabled() && ui.page==Page::Menu);
                dispatch(Control::Primary);assert(tank.autoDanceEnabled());
                break;
            case toySwitchAction:
                assert(!tank.toyEnabled() && tank.state.toy==toyBefore && ui.page==Page::Menu);
                dispatch(Control::Back);dispatch(Control::Next);
                assert(!tank.toyEnabled() && tank.state.toy==toyBefore);
                dispatch(Control::Menu);assert(ui.row==row);
                dispatch(Control::Primary);
                assert(tank.toyEnabled() && tank.state.toy==toyBefore);
                break;
            case 7:
                assert(ui.page==Page::Prism && ui.calibration.draft.reflected());
                for(int i=0;i<5;++i)dispatch(Control::Primary);
                assert(ui.page==Page::Tank && ui.view().reflected());break;
            case 8:assert(tank.care.automatic!=autoBefore);break;
            case 9:assert(ui.page==Page::Play);dispatch(Control::Back);assert(ui.page==Page::Menu);break;
            case 10:assert(ui.page==Page::Tank);break;
            case 11:
                assert(ui.page==Page::Habitat);
                ui.row=3;dispatch(Control::Primary);
                assert(ui.confirmHunt && !tank.lagoon.shoal.enabled);
                dispatch(Control::Primary);
                assert(ui.page==Page::Tank && tank.lagoon.shoal.mode==2);
                break;
            }
        }
        tank=Tank{};ui.page=Page::Tank;
        dispatch(Control::Primary);assert(tank.care.mealWait==90);
        dispatch(Control::Previous);assert(ui.page==Page::Climate);
        dispatch(Control::Back);assert(ui.page==Page::Tank);
        for(int i=0;i<9;++i)dispatch(Control::Louder);
        assert(ui.volume==5 && ui.soundOn);
        for(int i=0;i<9;++i)dispatch(Control::Quieter);
        assert(ui.volume==0 && !ui.soundOn);

        // Drive the same menu handler as the board, including stale choices
        // left on the display while a browser edits the shared tank.
        auto choose=[&](int row) {
            ui.page=Page::Habitat;
            ui.row=row;
            dispatch(Control::Primary);
        };
        tank=Tank{};
        const auto old=tank.roster;
        choose(mantaRow);assert(ui.page==Page::Tank && tank.eco.genes[6].shape==mantaKind);
        choose(jellyRow);assert(ui.page==Page::Tank && tank.eco.genes[7].shape==jellyKind);
        choose(mantaRow);assert(tank.roster==old+2 && tank.eco.genes[7].shape==jellyKind);
        // A full-tank admission moves only the confirmed fish. Back, moving
        // focus and a competing roster edit all invalidate the confirmation.
        const auto firstId=tank.eco.genes[0].id,lastId=tank.eco.genes[7].id;
        choose(27);choose(mantaRow);
        assert(ui.confirmRow==mantaRow && ui.outgoingId==firstId && tank.roster==old+2);
        dispatch(Control::Back);
        assert(ui.confirmRow<0 && ui.seat<0 && ui.picture<0 && ui.page==Page::Menu);
        choose(mantaRow);assert(tank.eco.genes[0].id==firstId);
        choose(27);choose(mantaRow);dispatch(Control::Next);assert(ui.confirmRow<0);
        choose(jellyRow);assert(ui.outgoingId==firstId && tank.eco.genes[0].id==firstId);
        ++tank.roster;choose(jellyRow);
        assert(ui.seat<0 && !tank.refuge[0].gene.id && tank.eco.genes[0].id==firstId);
        choose(27);choose(jellyRow);choose(jellyRow);
        assert(tank.roster==old+4 && tank.refuge[0].gene.id==firstId && tank.eco.genes[0].shape==jellyKind);
        for(int n=0;n<12 && ui.seat!=8;n++) choose(27);
        choose(28);assert(ui.outgoingId==lastId && ui.confirmRow==28 && tank.refuge[0].gene.id==firstId);
        choose(28);assert(tank.refuge[0].gene.id==lastId && tank.eco.genes[7].id==firstId);
        assert(play::apply(tank,"draw,41,80808001ff01")==std::string_view("stored"));
        choose(29);choose(30);
        assert(ui.confirmRow==30 && ui.outgoingId==firstId && play::occupied(tank,0)<0);
        choose(30);assert(play::occupied(tank,0)==7 && tank.eco.held[0].id==firstId);
        choose(29);choose(30);assert(tank.eco.genes[7].id==firstId);
        choose(27);choose(29);assert(ui.seat<0 && ui.picture==0);
        dispatch(Control::Back);assert(ui.picture<0);
        tank.state.stock[7].life=Life::Egg;
        assert(play::exchangeSlot(tank)==6);
        for(auto& resident:tank.state.stock) resident.life=Life::Egg;
        choose(27);assert(ui.seat==8 && play::exchangeSlot(tank)<0);
        choose(28);assert(tank.refuge[0].gene.id==lastId && tank.count(Life::Egg)==8);
        tank.refuge[0]={};choose(27);assert(ui.seat<0);
        tank=Tank{};
        assert(tank.lagoon.farewellMusic());
        tank.farewell.start(0,90,100,true);
        tank.farewell.start(1,120,100,true);
        assert(tank.farewell.active() && tank.farewell.pending==1);
        choose(4);assert(!tank.lagoon.farewellMusic() && !tank.lagoon.shoal.enabled && ui.page==Page::Habitat);
        assert(!tank.farewell.active() && !tank.farewell.pending && tank.farewell.scattering());
        choose(4);assert(tank.lagoon.farewellMusic() && !tank.farewell.active());
        choose(clutchRow);assert(!tank.lagoon.shoal.enabled);
        choose(1);choose(clutchRow);
        assert(tank.lagoon.shoal.eggs()==4 && tank.lagoon.shoal.nursery.wait==Shoal::broodMinutes);
        choose(clutchRow);assert(tank.lagoon.shoal.eggs()==4);
        tank=Tank{};
        choose(19);assert(tank.lagoon.diet==1);
        choose(19);assert(tank.lagoon.diet==2);
        choose(19);assert(!tank.lagoon.diet);
        choose(20);assert(ui.seed==1);
        choose(22);assert(ui.zone==2);
        choose(21);assert(tank.planted(3) && tank.species(3)==1 && tank.gardenZone(3)==2);
        for(int index=0;index<4;++index) {
            tank=Tank{};tank.setAuto(false);
            ui.zone=1;
            constexpr Action actions[]={Action::Wipe,Action::Vacuum,Action::Leaves,Action::Trim};
            if(index==0) {tank.care.bed[1].film=41;tank.restorePositions();}
            if(index==1) tank.addDirt(100,4);
            if(index==2) tank.deposits.shed(tank.care,110);
            if(index==3) tank.growth(1)=95;
            choose(23+index);
            assert(tank.job.action==actions[index] && tank.job.zone==1);
        }
        tank=Tank{};
        auto original=tank.eco.genes[0].id;
        choose(27);assert(ui.seat==0);
        choose(28);assert(tank.refuge[0].gene.id==original && ui.seat<0);
        choose(28);assert(tank.refuge[0].gene.id==original);
        for(int k=0;k<10 && ui.seat!=8;++k) choose(27);
        assert(ui.seat==8);
        choose(28);assert(tank.eco.genes[0].id==original);
        choose(27);assert(ui.seat==0);
        ++tank.roster;
        choose(28);assert(tank.eco.genes[0].id==original && !tank.refuge[0].gene.id);
        for(int i=0;i<4;++i) {choose(27);assert(ui.seat==i);choose(28);}
        for(int target:{11,10}) {
            for(int k=0;k<12 && ui.seat!=target;++k) choose(27);
            assert(ui.seat==target);
            const auto id=tank.refuge[target-8].gene.id;
            choose(28);assert(tank.refuge[target-8].fish.life==Life::Empty && tank.history(id));
        }
        tank=Tank{};
        assert(play::apply(tank,"draw,41,80808001ff01")==std::string_view("ok"));
        choose(29);assert(ui.picture==0);
        ++tank.roster;
        choose(30);assert(play::occupied(tank,0)>=0);
        choose(29);choose(30);assert(play::occupied(tank,0)<0);
        choose(29);choose(30);assert(play::occupied(tank,0)>=0);
        tank=Tank{};
        for(int z=0;z<3;z++) assert(tank.gardenEdit(2,z,{120,199})==std::string_view("ok"));
        assert(!tank.journal.replant && tank.thickest()<0);
        tank.patrol=0;tank.inspect({});assert(tank.thickest()<0);
        choose(31);assert(tank.journal.replant);
        for(int k=0;k<300 && tank.thickest()<0;k++)tank.advance(1.f,{});
        assert(tank.thickest()>=0);
        choose(31);assert(!tank.journal.replant);
        choose(habitatCount-1);assert(ui.page==Page::Menu);
    }
    std::puts("PASS full tank confirmation on device: admission, return, artwork, back and conflicts");
    std::puts("PASS extended controls rows 4, 7 and 19-32 across five input layouts, stale seats, replant and selection");
}
}

int main(int argc,char** argv) {
    if(argc==2 && std::string_view(argv[1])=="--decade-save") {
        assertDecadeSaveCadence();
        return 0;
    }
    assert(argc==1);
    assertBootRecovery();
    assertAppearance();
    assertProgress();
    assertSaveSchedule();
    std::cout<<"PASS storage v1-v5 import, reload, artwork write retry, corrupt state\n";
    assertSetup();
    assertSetupPortal();
    assertNetworkCycle();
    std::cout<<"PASS network-cycle LAN discovery, changed IP, hotspot timeout and Wi-Fi/cellular separation\n";
    assertButtonPaths();
    assertBootReturn();
    assertMenus();
    std::cout<<"PASS local-controls five layouts, every menu action and return path\n";
}
