#include "screen.hpp"
#include "play.hpp"
#include "save_schedule.hpp"
#include "keys.hpp"
#include "game_board.hpp"
#include "key_timer.hpp"
#include "build_identity.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "frame_stats.hpp"
#include "frame_worker.hpp"
#include "frame_output.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <memory>
namespace band {
namespace {
class Progress {
    struct RecordV6 {
        SnapshotV5 snapshot{};
        uint64_t sequence=0,albumSequence=0,textSequence=0;
        PrismView prism{};
        uint8_t volume=defaultVolume,sound=1,albumBank=0,textBank=0;
    };
    // Keep the exact v6 prefix. A slot is published atomically with all
    // ecology fields or imported from the previous, shorter record.
    struct RecordV7 : RecordV6 { Lagoon lagoon{}; };
    struct RecordV8 : RecordV7 { JournalV8 journal{}; };
    struct RecordV9 : RecordV7 { JournalV9 journal{}; };
    struct Record : RecordV7 {
        Journal journal{};
        std::array<RefugeFish,refugeCapacity-2> extra{};
    };
    static_assert(sizeof(Record)>sizeof(RecordV9));
    static void extend(Record& record,size_t previous) {
        if(previous<=sizeof(RecordV6)) record.lagoon={};
        if(previous<=sizeof(RecordV7)) record.journal={};
        else if(previous==sizeof(RecordV8)) record.journal.timeline={};
        record.journal.clearExtra();
        record.extra={};
    }
    static_assert(sizeof(Record)>sizeof(RecordV8));
    static_assert(sizeof(RecordV7)==sizeof(RecordV6)+sizeof(Lagoon) || sizeof(RecordV7)==sizeof(RecordV6)+sizeof(Lagoon)+4);
    template<class Contents> struct Asset {
        uint64_t sequence=0;
        Contents contents{};
    };
    struct Loaded {
        Record record;
        Asset<Album> album;
        Asset<TextCollection> text;
    };
    static constexpr const char* checkpoints[]={"tank6a","tank6b"};
    static constexpr const char* drawings[]={"art6a","art6b"};
    static constexpr const char* texts[]={"text6a","text6b"};

    nvs_handle_t h=0;
    bool writable=false,recheck=false,remount=false;
    uint64_t sequence=0,albumSequence=0,textSequence=0;
    uint8_t albumBank=0,textBank=0;

    // Skip empty slots, transparent mask bytes and empty sediment columns.
    // One bit per original byte plus literal nonzero bytes. NVS supplies CRC.
    // Store the raw layout if compression would not help or its length
    // could be confused with the pre-extension checkpoint.
    template<class Stored>
    esp_err_t read(const char* key,Stored& value) const {
        size_t bytes=sizeof(value);
        auto status=nvs_get_blob(h,key,&value,&bytes);
        if(status!=ESP_OK || bytes==sizeof(value)) return status;
        size_t length=sizeof(value);
        auto* raw=reinterpret_cast<uint8_t*>(&value);
        const bool old=bytes>=4 && !std::memcmp(raw,"RFZ7",4);
        if constexpr(std::is_same_v<Stored,Record>) {
            if(bytes==sizeof(RecordV6) || bytes==sizeof(RecordV7) ||
               bytes==sizeof(RecordV8) || bytes==sizeof(RecordV9)) {
                extend(value,bytes);return ESP_OK;
            }
            if(old) length=sizeof(RecordV7);
            else if(bytes>=4 && !std::memcmp(raw,"RFZ8",4)) length=sizeof(RecordV8);
            else if(bytes>=4 && !std::memcmp(raw,"RFZ9",4)) length=sizeof(RecordV9);
            else if(bytes<4 || std::memcmp(raw,"RFZA",4)) return ESP_FAIL;
        } else if(!old) return ESP_FAIL;
        const size_t base=4+(length+7)/8;
        if(bytes<base || bytes>=length) return ESP_FAIL;
        std::unique_ptr<uint8_t[]> packed(new(std::nothrow) uint8_t[bytes]);
        if(!packed) return ESP_ERR_NO_MEM;
        std::memcpy(packed.get(),raw,bytes);
        size_t pos=base;
        for(size_t i=0;i<length;++i) {
            if(packed[4+i/8]&(1u<<(i%8))) {
                if(pos>=bytes) return ESP_FAIL;
                raw[i]=packed[pos++];
            } else raw[i]=0;
        }
        if constexpr(std::is_same_v<Stored,Record>) {
            if(length<sizeof(Record)) extend(value,length);
        }
        return pos==bytes?ESP_OK:ESP_FAIL;
    }
    bool written(esp_err_t status) {
        // A torn page can pass the initial scan but fail write verification.
        // Retry on the normal save timer. A full partition stays mounted.
        if(status==ESP_FAIL || status==ESP_ERR_NVS_INVALID_STATE || status==ESP_ERR_NVS_REMOVE_FAILED)
            remount=true;
        return status==ESP_OK;
    }
    bool recoverMount() {
        std::lock_guard<std::mutex> lock(storageMount);
        const auto status=nvs_flash_deinit();
        if(status!=ESP_OK && status!=ESP_ERR_NVS_NOT_INITIALIZED) return false;
        h=0;
        if(nvs_flash_init()!=ESP_OK || nvs_open("reefband",NVS_READWRITE,&h)!=ESP_OK) return false;
        // Never reload the tank over unsaved edits. Only recover ownership
        // of the latest committed banks before staging the next attempt.
        recheck=true;
        remount=false;
        return true;
    }
    template<class Stored>
    bool writeValue(const char* key,const Stored& value) {
        constexpr size_t base=4+(sizeof(value)+7)/8;
        std::unique_ptr<uint8_t[]> packed(new(std::nothrow) uint8_t[sizeof(value)]);
        if(!packed) return false;
        std::memset(packed.get(),0,base);
        std::memcpy(packed.get(),std::is_same_v<Stored,Record>?"RFZA":"RFZ7",4);
        auto* raw=reinterpret_cast<const uint8_t*>(&value);
        size_t pos=base;
        for(size_t i=0;i<sizeof(value) && pos<sizeof(value);++i) if(raw[i]) {
            packed[4+i/8]|=1u<<(i%8);
            packed[pos++]=raw[i];
        }
        if(pos>=sizeof(value) || pos==sizeof(RecordV6) || pos==sizeof(RecordV7) ||
           pos==sizeof(RecordV8) || pos==sizeof(RecordV9)) return written(nvs_set_blob(h,key,&value,sizeof(value)));
        return written(nvs_set_blob(h,key,packed.get(),pos));
    }
    // The checkpoint is the only publication step. Its references select
    // complete assets, so a partially written replacement is never loaded.
    esp_err_t loadAssets(Loaded& state) const {
        const auto& r=state.record;
        if(!r.journal.valid() || !r.lagoon.valid() || !r.sequence || r.albumBank>1 || r.textBank>1 || r.volume>maxVolume || r.sound>1 ||
           !r.prism.valid() || r.albumSequence>r.sequence || r.textSequence>r.sequence ||
           bool(r.albumSequence)!=bool(r.snapshot.care.hasAlbum) ||
           r.albumBank!=r.snapshot.care.bank) return ESP_FAIL;
        state.album={};state.text={};
        if(r.albumSequence) {
            const auto status=read(drawings[r.albumBank],state.album);
            if(status!=ESP_OK) return status;
            if(state.album.sequence!=r.albumSequence || !state.album.contents.valid()) return ESP_FAIL;
        }
        if(r.textSequence) {
            const auto status=read(texts[r.textBank],state.text);
            if(status!=ESP_OK) return status;
            if(state.text.sequence!=r.textSequence || !state.text.contents.valid()) return ESP_FAIL;
        }
        return r.snapshot.sane(cityCount+1,state.album.contents) &&
               Snapshot::validRefuge(r.extra,cityCount+1,state.album.contents)?ESP_OK:ESP_FAIL;
    }
    static bool unreadable(esp_err_t status) {
        return status!=ESP_OK && status!=ESP_FAIL &&
               status!=ESP_ERR_NVS_NOT_FOUND && status!=ESP_ERR_NVS_INVALID_LENGTH;
    }
    // Validate both slots newest first. Never silently replace a recognized
    // but unreadable checkpoint with a legacy or empty aquarium.
    esp_err_t findLatest(Loaded& state) const {
        Record secondary;
        const auto first=read(checkpoints[0],state.record);
        const auto second=read(checkpoints[1],secondary);
        if(first==ESP_ERR_NVS_NOT_FOUND && second==ESP_ERR_NVS_NOT_FOUND) return first;
        if(unreadable(first) || unreadable(second)) return ESP_FAIL;
        if(first!=ESP_OK) state.record.sequence=0;
        if(second!=ESP_OK) secondary.sequence=0;
        if(secondary.sequence>state.record.sequence) std::swap(secondary,state.record);
        const auto status=loadAssets(state);
        if(status==ESP_OK) return ESP_OK;
        if(unreadable(status)) return ESP_FAIL;
        state.record=secondary;
        return loadAssets(state)==ESP_OK?ESP_OK:ESP_FAIL;
    }
    void remember(const Record& record) {
        sequence=record.sequence;
        albumSequence=record.albumSequence;albumBank=record.albumBank;
        textSequence=record.textSequence;textBank=record.textBank;
    }
    esp_err_t readLegacySnapshot(Snapshot& snapshot) const {
        SnapshotV5 prefix{};
        auto status=read("tank5",prefix);
        if(status==ESP_OK) snapshot.adoptLegacy(prefix);
        if(status!=ESP_ERR_NVS_NOT_FOUND) return status;
        {
            SnapshotV4 old{};
            status=read("tank4",old);
            if(status==ESP_OK) snapshot.adoptLegacy(old);
            if(status!=ESP_ERR_NVS_NOT_FOUND) return status;
        }
        {
            SnapshotV3 old{};
            status=read("tank3",old);
            if(status==ESP_OK) {
                if(!old.care.valid() || !old.eco.valid()) return ESP_FAIL;
                snapshot.adoptLegacy(old);
            }
            if(status!=ESP_ERR_NVS_NOT_FOUND) return status;
        }
        SnapshotV2 old{};
        status=read("tank2",old);
        if(status==ESP_OK) {
            if(!old.care.valid() || !valid(old.state,cityCount+1)) return ESP_FAIL;
            snapshot.adoptLegacy(old);
        }
        return status;
    }
    bool loadLegacy(Tank& tank,UI& ui) const {
        Snapshot snapshot{};
        const auto status=readLegacySnapshot(snapshot);
        if(status==ESP_OK) {
            if(snapshot.care.hasAlbum &&
               (read(snapshot.care.bank?"draw1":"draw0",tank.album)!=ESP_OK || !tank.album.valid())) {
                tank.album={};return false;
            }
            if(!snapshot.sane(cityCount+1,tank.album)) return false;
            tank.journal={};
            static_cast<Snapshot&>(tank)=snapshot;
            tank.beginJournal();
        } else if(status==ESP_ERR_NVS_NOT_FOUND) {
            Save old;
            const auto first=read("tank1",old);
            if(first==ESP_OK && valid(old,cityCount+1)) {
                tank.journal={};tank.migrate(old);tank.beginJournal();
            }
            else if(first!=ESP_ERR_NVS_NOT_FOUND) return false;
        } else return false;
        // Optional legacy keys may be absent. A failed read must not turn a
        // saved preference or decoration into a default at the first checkpoint.
        uint8_t setting=1;
        const auto sound=nvs_get_u8(h,"sound",&setting);
        if(sound==ESP_OK) ui.soundOn=setting!=0;
        else if(sound!=ESP_ERR_NVS_NOT_FOUND) return false;
        const auto volume=nvs_get_u8(h,"volume",&setting);
        if(volume==ESP_OK) {
            if(setting<=maxVolume) ui.volume=setting;
        } else if(volume!=ESP_ERR_NVS_NOT_FOUND) return false;
        if(!ui.controls.round) {
            PrismView view;
            const auto prism=read("prism1",view);
            if(prism==ESP_OK) {
                if(view.valid()) ui.prismView=view;
            } else if(prism!=ESP_ERR_NVS_NOT_FOUND) return false;
        }
        const auto words=read("words1",tank.floatingText);
        if(words!=ESP_OK && words!=ESP_ERR_NVS_NOT_FOUND) return false;
        if(words!=ESP_OK || !tank.floatingText.valid()) tank.floatingText={};
        return true;
    }
    bool reconcile() {
        auto saved=std::unique_ptr<Loaded>(new(std::nothrow) Loaded);
        if(!saved) return false;
        const auto status=findLatest(*saved);
        if(status==ESP_OK) remember(saved->record);
        else if(status!=ESP_ERR_NVS_NOT_FOUND || sequence) return false;
        recheck=false;
        return true;
    }
public:
    bool open(Tank& tank,UI& ui) {
        if(nvs_flash_init()!=ESP_OK || nvs_open("reefband",NVS_READWRITE,&h)!=ESP_OK) return false;
        if(load(tank,ui)) return writable=true;
        nvs_close(h);
        h=0;
        return false;
    }
    // No provisional tank, network edits or simulated time during a failed boot.
    // A failed save on an already running tank takes the separate remount path.
    template<class Wait> void awaitStorage(Tank& tank,UI& ui,Wait wait) {
        unsigned pause=1;
        while(!open(tank,ui)) {
            wait(pause);
            pause=std::min(30u,pause*2);
        }
    }
private:
    bool load(Tank& tank,UI& ui) {
        {
            auto saved=std::unique_ptr<Loaded>(new(std::nothrow) Loaded);
            if(!saved) return false;
            const auto status=findLatest(*saved);
            if(status==ESP_OK) {
                const auto& r=saved->record;
                tank.adoptLegacy(r.snapshot);
                std::copy(r.extra.begin(),r.extra.end(),tank.refuge.begin()+r.snapshot.refuge.size());
                tank.lagoon=r.lagoon;tank.lagoon.shoal.restoreNursery();tank.journal=r.journal;
                tank.beginJournal();
                tank.rememberView(r.prism);
                tank.album=saved->album.contents;
                tank.floatingText=saved->text.contents;
                if(!ui.controls.round) ui.prismView=r.prism;
                ui.volume=r.volume;ui.soundOn=r.sound;
                remember(r);
                return true;
            }
            if(status!=ESP_ERR_NVS_NOT_FOUND) return false;
        }
        return loadLegacy(tank,ui);
    }
public:
    bool write(Tank& tank,const UI& ui) {
        if(!writable || (remount && !recoverMount()) || (recheck && !reconcile())) return false;
        return publish(tank,ui);
    }
private:
    // Sparse checkpoints count nonzero bytes, including ABI padding.
    // Clear only known gaps in the copy, keeping imported field offsets intact.
    template<size_t From,size_t To,class T>
    static void clearGap(T& object) {
        static_assert(From<=To && To<=sizeof(T));
        if constexpr(From<To) std::memset(reinterpret_cast<uint8_t*>(&object)+From,0,To-From);
    }
    static void normalizePadding(Record& record) {
        auto& e=record.snapshot.eco;
        clearGap<offsetof(Ecosystem,plants)+sizeof(e.plants),offsetof(Ecosystem,cleaners)>(e);
        clearGap<offsetof(Ecosystem,badges)+sizeof(e.badges),offsetof(Ecosystem,spawned)>(e);
        clearGap<offsetof(Ecosystem,missions)+sizeof(e.missions),offsetof(Ecosystem,completedDays)>(e);
        for(auto& c:e.cleaners) {
            using C=Cleaner<uint32_t>;
            clearGap<offsetof(C,rest)+sizeof(c.rest),offsetof(C,meals)>(c);
        }
        auto& g=record.lagoon.garden;
        // The old gap can contain unspecified bytes. Preserve only an explicit opt-out.
        if(g.externalDanceSetting!=Tank::danceOff) g.externalDanceSetting=0;
        auto& s=record.lagoon.shoal;
        if(!s.streamId()) {s.stream=0;s.seedTag=0;}
        clearGap<offsetof(Shoal::Catch,hunter)+sizeof(s.lastCatch.hunter),sizeof(Shoal::Catch)>(s.lastCatch);
    }
    // On a retry, release the read-side records before allocating a new
    // checkpoint and artwork. Keep these frames separate on the main stack.
    [[gnu::noinline]] bool publish(Tank& tank,const UI& ui) {
        Record record{};
        tank.storePrefix(record.snapshot);
        std::copy(tank.refuge.begin()+record.snapshot.refuge.size(),tank.refuge.end(),record.extra.begin());
        record.lagoon=tank.lagoon;record.journal=tank.journal;
        normalizePadding(record);
        record.snapshot.care.mealWait=tank.checkpointMealWait();
        record.sequence=sequence+1;
        record.albumSequence=albumSequence;record.albumBank=albumBank;
        record.textSequence=textSequence;record.textBank=textBank;
        record.prism=ui.prismView;record.volume=ui.volume;record.sound=ui.soundOn;

        // Assets only write on change or migration. Always stage into the
        // bank not referenced by the most recent recoverable checkpoint.
        const bool hasDrawings=std::any_of(tank.album.drawings.begin(),tank.album.drawings.end(),
                                           [](const auto& item){return item.size!=0;});
        if(!hasDrawings) record.albumSequence=0;
        else if(tank.albumDirty || !albumSequence) {
            record.albumBank^=1;
            const Asset<Album> next{record.sequence,tank.album};
            if(!writeValue(drawings[record.albumBank],next)) return false;
            record.albumSequence=record.sequence;
        }
        const bool hasText=tank.floatingText.sequence ||
                           std::any_of(tank.floatingText.items.begin(),tank.floatingText.items.end(),
                                       [](const auto& item){return item.id!=0;});
        if(tank.textDirty || (!textSequence && hasText)) {
            // Persist the ID counter even after the last decoration is
            // removed, so a stale browser cannot remove a replacement.
            record.textBank^=1;
            const Asset<TextCollection> next{record.sequence,tank.floatingText};
            if(!writeValue(texts[record.textBank],next)) return false;
            record.textSequence=record.sequence;
        }
        record.snapshot.care.hasAlbum=record.albumSequence!=0;
        record.snapshot.care.bank=record.albumBank;
        if(!writeValue(checkpoints[record.sequence%2],record) || !written(nvs_commit(h))) {
            // An I/O error can happen after the index became visible. Before
            // retrying, determine which banks the persisted checkpoint owns.
            recheck=true;
            return false;
        }
        remember(record);
        tank.care.hasAlbum=record.snapshot.care.hasAlbum;
        tank.care.bank=record.albumBank;
        tank.albumDirty=tank.textDirty=false;
        return true;
    }
};
}
}
extern "C" void app_main() {
    using namespace band;
    ESP_LOGI("reef-band","%s",xiaoke_build_identity());
    GameBoard board;
    static_assert(GameBoard::width == reef::W && GameBoard::height == reef::H,
                  "The board adapter must present the game's native canvas");
    int rows=reef::H;
    auto* pixels=static_cast<uint16_t*>(heap_caps_malloc(reef::W*rows*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!pixels) {
        rows=40;
        pixels=static_cast<uint16_t*>(heap_caps_malloc(reef::W*rows*sizeof(uint16_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    }
    if(!pixels || !board.initialize()) {heap_caps_free(pixels);ESP_LOGE("reef-band","Display initialization failed");return;}
    static Tank tank;
    SoundLog audio;
    Progress store;
    UI ui{};
    ui.controls=board.controls();
    static KeyTimer controls(board);
    if(!controls.start()) ESP_LOGW("reef-band","Key timer unavailable, polling once per frame");
    store.awaitStorage(tank,ui,[&](unsigned seconds) {
        ESP_LOGW("reef-band","Storage unavailable, retry in %u s",seconds);
        for(unsigned left=seconds;left;--left) {
            char line[40];
            snprintf(line,sizeof(line),"请稍后  %u s",left);
            for(int top=0;top<reef::H;top+=rows) {
                const int count=std::min(rows,reef::H-top);
                std::fill_n(pixels,reef::W*count,0);
                Art a(pixels,top,count);
                a.centered(120,99,"存档不可用",prism::white,168);
                a.centered(120,124,line,prism::mint,168);
                if(!board.presentRows(pixels,top,count)) break;
            }
            const auto until=esp_timer_get_time()+1000000;
            do {
                if(controls.read(ui.row,ui.view(),ui.keyActive).action==Control::Restart) esp_restart();
                vTaskDelay(std::max<TickType_t>(1,pdMS_TO_TICKS(15)));
            } while(esp_timer_get_time()<until);
        }
    });
    bool storageOK=true;
    tank.lagoon.shoal.seedOnce(esp_random());
    tank.roster=esp_random();tank.savedAt=tank.state.seconds;
    tank.water.drop=tank.water.surfaceDrop=(100-tank.care.level)*.5f;
    ESP_LOGI("reef-band","storage=%s fish=%d eggs=%d auto=%d prism=%d",
             storageOK?"ok":"unavailable",tank.count(Life::Fish),tank.count(Life::Egg),tank.care.automatic,
             int(ui.view().mode));
    startNetwork(tank.state.city);startSensors();startAudio();
    Page climateReturn=Page::Menu;
    uint64_t previous=esp_timer_get_time()/1000, noticeAt=previous;
    SaveSchedule saves{previous};
    char volumeMessage[48]{};
    const bool showKeys=ui.view().mode==PrismView::Off && ui.controls.menuChord() && !ui.controls.touch;
    const char* message=showKeys?"同时按住上下键打开照料菜单":nullptr;
    bool dirty=false,manualCare=false;
    static FrameWorker renderer;
    renderer.start(rows);
    unsigned displayFailures=0;
    uint64_t renderUs=0,transferUs=0;
    unsigned renderSamples=0;
    static FrameOutput output;
    output.start(board,rows);
    // Only retain a background for full framebuffers. Reserve room for
    // networking and the save path. Lack of PSRAM keeps the strip renderer.
    static FrameCache cache;
    constexpr auto caps=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
    if(rows==reef::H && heap_caps_get_free_size(caps)>FrameCache::bytes+128*1024)
        cache.bed=static_cast<Color*>(heap_caps_malloc(FrameCache::bytes,caps));
    bool readyForOverlap=false;
    const auto record=[&](const FrameOutput::Result& result) {
        if(!result.ok) ESP_LOGE("reef-band","Display transfer failed");
        // Local UART diagnostics for full tanks. No network identifiers or user content.
        static FrameStats frames;
        const auto finished=result.end;
        static FrameOutput::Result slowest{};
        static uint32_t lastWeather=0;
        static bool overlap=false;
        const auto& trace=result.trace;
        if(finished-(frames.previous?frames.previous:result.begin)>frames.gap) {
            slowest=result;
            overlap=ForecastActivity::overlaps(trace.weatherStart,trace.weatherEnd) ||
                    (frames.previous && ForecastActivity::overlaps(lastWeather,trace.weatherEnd));
        }
        if(result.ok) lastWeather=trace.weatherEnd;
        renderUs+=result.drawUs;
        transferUs+=result.sendUs;
        ++renderSamples;
        if(frames.record(result.begin,finished,result.ok,trace)) {
            ESP_LOGI("reef-band","frames/min=%u window_ms=%u failed=%u max_ms=%u work_ms=%u",
                frames.frames,unsigned(finished-frames.start),frames.failed,frames.gap,frames.work);
            ESP_LOGI("reef-band","draw_us=%u lcd_us=%u worker_stack=%u lcd_stack=%u",
                     unsigned(renderUs/renderSamples),unsigned(transferUs/renderSamples),renderer.stack(),output.stack());
            ESP_LOGI("reef-band","play_frames=%u other_menu_frames=%u unchanged_frames=%u",
                     frames.play,frames.other,frames.unchanged);
            if(frames.gap>=250) {
                const auto& t=slowest.trace;
                ESP_LOGW("reef-band","peak_ms input=%u web=%u sim=%u save=%u draw=%u lcd=%u weather_overlap=%d",
                         t.inputMs,t.webMs,t.simulationMs,t.saveMs,unsigned(slowest.drawUs/1000),
                         unsigned(slowest.sendUs/1000),int(overlap));
            }
            renderUs=transferUs=renderSamples=0;
            ESP_LOGI("reef-band","min_heap=%u largest=%u stack=%u",
                unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
                unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
                unsigned(uxTaskGetStackHighWaterMark(nullptr)));
            reportAudio();
            frames.reset(finished);
        }
        if(result.ok) displayFailures=0;
        else if(++displayFailures>=3) {
            if(!store.write(tank,ui)) ESP_LOGW("reef-band","Could not save before display recovery");
            esp_restart();
        }
    };
    TickType_t frameStart=xTaskGetTickCount();
    for(;;) {
        uint64_t now=esp_timer_get_time()/1000;
        FrameTrace trace{ForecastActivity::sample()};
        const int previousRow=ui.row;
        const auto localToy=tank.state.toy;
        const auto localPage=ui.page;
        auto key=controls.read(ui.row,ui.view(),ui.keyActive);
        if(key.action!=Control::None || key.row>=0) output.drain(record);
        if(key.action==Control::Restart) esp_restart();
        if(displayFailures) key={};
        if(key.row>=0) ui.row=key.row;
        const auto net=networkView();
        tank.state.city=net.city;
        Climate climate{net.weather,sensorView(),tank.state.lamp};
        auto notice=[&](const char* value){message=value;noticeAt=now;};
        const bool idleBeforeInput=tank.job.action==Action::Idle;
        const auto changeToy=[&] {
            if(!tank.toyEnabled()) {notice("玩具已关闭");return;}
            tank.changeToy();dirty=true;
            const char* toys[]={"玩具 · 彩球","玩具 · 游泳圈","玩具 · 小黄鸭"};notice(toys[tank.state.toy]);
        };
        if(ui.page==Page::Tank) {
            const bool inPrism=ui.view().mode!=PrismView::Off;
            if(key.action==Control::Primary) {
                if(tank.feed()) {notice(inPrism?nullptr:"正在照料鱼群");}
                else notice(inPrism?"稍后再喂":"刚喂过或正在照料");
            }
            if(key.action==Control::Previous) {climateReturn=Page::Tank;ui.page=Page::Climate;}
            if(key.action==Control::Next) changeToy();
            if(key.action==Control::Louder || key.action==Control::Quieter) {
                int previousLevel=ui.soundOn?ui.volume:0;
                ui.volume=std::clamp(previousLevel+(key.action==Control::Louder?1:-1),0,maxVolume);
                ui.soundOn=ui.volume>0;
                dirty=true;
                snprintf(volumeMessage,sizeof(volumeMessage),inPrism?"音量 %d/%d":"鱼缸音量  %d / %d",ui.volume,maxVolume);
                notice(volumeMessage);
            }
            if(key.action==Control::Menu) {ui.page=Page::Menu;ui.row=ui.menuRow;}
        } else if(ui.page==Page::Menu) {
            const int count=menuCount(ui.controls);
            if(key.action==Control::Previous) ui.row=(ui.row+count-1)%count;
            if(key.action==Control::Next) ui.row=(ui.row+1)%count;
            ui.menuRow=ui.row;
            if(key.action==Control::Menu || key.action==Control::Back) ui.page=Page::Tank;
            if(key.action==Control::Primary) {
                switch(menuAction(ui.row,ui.controls)) {
                case 0:
                    ui.page=Page::Tank;
                    if(tank.sweep(Action::Vacuum)) {notice(nullptr);}
                    else notice(tank.job.action==Action::Idle?"缸底干净":"正在照料");
                    break;
                case 1: chooseCity((net.city+1)%(cityCount+int(net.custom)));dirty=true;break;
                case 2: tank.state.lamp=(tank.state.lamp+1)%3;dirty=true;break;
                case 3: climateReturn=Page::Menu;ui.page=Page::Climate;break;
                case 4: ui.page=Page::Setup;break;
                case 5:
                    if(ui.controls.menuChord()&&!ui.controls.touch) {
                        ui.soundOn=!(ui.soundOn && ui.volume);
                        if(ui.soundOn && !ui.volume) ui.volume=defaultVolume;
                    } else {
                        ui.volume=(ui.soundOn?ui.volume+1:1)%(maxVolume+1);
                        ui.soundOn=ui.volume>0;
                    }
                    dirty=true;break;
                case 6: changeToy();ui.page=Page::Tank;break;
                case skinAction:
                    tank.eco.setNeon(!tank.eco.neon());dirty=true;notice(nullptr);break;
                case autoDanceAction: tank.setAutoDance(!tank.autoDanceEnabled());dirty=true;notice(nullptr);break;
                case toySwitchAction: tank.setToyEnabled(!tank.toyEnabled());dirty=true;notice(nullptr);break;
                case 7: ui.calibration.choose(ui.prismView,tank.journal.views,tank.journal.profile);ui.page=Page::Prism;break;
                case 8: tank.setAuto(!tank.care.automatic);dirty=true;break;
                case 9: ui.page=Page::Play;break;
                case 10: ui.page=Page::Tank;break;
                case 11: ui.clearChoice();ui.page=Page::Habitat;ui.row=0;ui.confirmHunt=false;break;
                }
            }
        } else if(ui.page==Page::Habitat) {
            if(key.action==Control::Previous) ui.row=(ui.row+habitatCount-1)%habitatCount;
            if(key.action==Control::Next) ui.row=(ui.row+1)%habitatCount;
            if(ui.confirmRow!=ui.row) ui.confirmRow=-1;
            // The photo or fish selection is valid only in this menu and roster.
            // A change while the confirmation is visible must cancel the gesture
            // even when an empty seat has just appeared.
            const int item=ui.row-(ui.row>farewellRow)-(ui.row>clutchRow);
            const bool newcomer=ui.row==mantaRow || ui.row==jellyRow;
            const bool full=!tank.count(Life::Empty);
            const bool chosen=ui.seat>=0 || ui.picture>=0;
            const bool stale=chosen && ui.selectedRoster!=tank.roster;
            const bool returning=item==26 && ui.seat>=8;
            const bool visiting=item==28 && ui.picture>=0 && tank.album.drawings[ui.picture].size &&
                play::occupied(tank,ui.picture)<0 && !play::artworkResting(tank,ui.picture);
            const bool admitSwap=newcomer && full && ui.seat>=0 && ui.seat<8;
            const int outgoing=full && !stale && (returning || visiting || admitSwap)?
                (admitSwap?ui.seat:play::exchangeSlot(tank)):-1;
            if(key.action==Control::Back || key.action==Control::Menu ||
               (key.action==Control::Primary && ui.row==habitatCount-1)) {
                ui.clearChoice();ui.page=Page::Menu;ui.row=ui.menuRow;ui.confirmHunt=false;
            } else if(key.action==Control::Primary) {
                if(stale && (item==26 || item==28 || newcomer)) {
                    ui.clearChoice();ui.page=Page::Tank;notice("请重新选择");
                } else if(newcomer && full &&
                          std::none_of(tank.refuge.begin(),tank.refuge.end(),[](const auto& r){return r.fish.life==Life::Empty;})) {
                    ui.page=Page::Tank;notice("休养池已满");
                } else if(newcomer && full && tank.count(Life::Fish)<=2) {
                    ui.page=Page::Tank;notice("请先等鱼卵孵化");
                } else if(outgoing>=0 && (ui.confirmRow!=ui.row || ui.outgoingId!=tank.eco.genes[outgoing].id)) {
                    ui.confirmRow=ui.row;ui.outgoingId=tank.eco.genes[outgoing].id;
                } else if(admitSwap) {
                    char command[48]{};
                    const bool ray=ui.row==mantaRow;
                    snprintf(command,sizeof(command),"welcome,%d@%08lx",
                        (ray?mantaKind:jellyKind)*10+ui.seat,(unsigned long)ui.selectedRoster);
                    const std::string_view result=play::dispatch(tank,command);
                    if(result=="ok") dirty=true;
                    ui.page=Page::Tank;
                    notice(result=="ok"?(ray?"蝠鲼已入缸":"水母已入缸"):
                           result=="occupied"?"休养池已满":"请重新选鱼");
                } else if(newcomer) {
                    const bool ray=ui.row==mantaRow;
                    if(tank.admit(ray?mantaKind:jellyKind)) {
                        ++tank.roster;tank.habitatsChanged();dirty=true;ui.page=Page::Tank;
                        notice(ray?"蝠鲼已入缸":"水母已入缸");
                    } else {ui.page=Page::Tank;notice("缸满请先选主缸鱼");}
                } else if(ui.row==farewellRow) {
                    tank.setFarewell(!tank.lagoon.farewellMusic());
                    dirty=true;
                } else if(ui.row==clutchRow) {
                    const auto& group=tank.lagoon.shoal;
                    if(tank.placeEggs()) {
                        dirty=true;ui.page=Page::Tank;notice("已投放一簇鱼卵");
                    } else notice(!group.enabled?"请先接回小鱼群":group.eggs()?"已有鱼卵在孵化":
                        !tank.safeWater()?"请先调水":group.nursery.wait?"洞内正在备卵":
                        group.fish()>8?"需要四个空位":"正在照料");
                } else if(item==17) {
                    tank.lagoon.diet=(tank.lagoon.diet+1)%3;
                    ++tank.lagoon.garden.revision;dirty=true;
                } else if(item==18) {
                    do {ui.seed=(ui.seed+1)%Garden::species;} while(!tank.seedUnlocked(ui.seed));
                } else if(item==20) ui.zone=(ui.zone+1)%3;
                else if(item==25 || item==27) {
                    ui.pickingPicture=item==27;ui.selectedRoster=tank.roster;
                    if(ui.pickingPicture) {
                        ui.seat=-1;
                        for(int i=0;i<4;++i) {
                            ui.picture=(ui.picture+1)%4;
                            if(tank.album.drawings[ui.picture].size) break;
                        }
                        if(!tank.album.drawings[ui.picture].size) ui.picture=-1;
                    } else {
                        ui.picture=-1;
                        int cursor=ui.seat;
                        ui.seat=-1;
                        for(size_t i=0;i<tank.state.stock.size()+tank.refuge.size();++i) {
                            cursor=(cursor+1)%int(tank.state.stock.size()+tank.refuge.size());
                            if((cursor<8?tank.state.stock[cursor]:tank.refuge[cursor-8].fish).life==Life::Fish) {
                                ui.seat=cursor;break;
                            }
                        }
                    }
                } else if(item==29) {
                    tank.journal.replant^=1;tank.patrol=1;++tank.lagoon.garden.revision;dirty=true;
                } else if(item==3 && !ui.confirmHunt) ui.confirmHunt=true;
                else {
                    const auto started=tank.startedJobs;
                    bool accepted=false;
                    if(item<17) accepted=tank.localCare(item);
                    if(item==19) accepted=tank.plantAvailable(ui.seed,ui.zone);
                    if(item>=21 && item<=24) {
                        constexpr Action tasks[]={Action::Wipe,Action::Vacuum,Action::Leaves,Action::Trim};
                        auto act=tasks[item-21];
                        accepted=tank.start(act,act==Action::Trim?tank.thickest(ui.zone):ui.zone);
                    }
                    if((item==26 || item==28) && ui.pickingPicture==(item==28)) {
                        char command[48]{};
                        if(item==26 && ui.seat>=0) snprintf(command,sizeof(command),"%s,%d@%08lx",
                            ui.seat<8?"refuge":"return",ui.seat%8,(unsigned long)ui.selectedRoster);
                        if(item==28 && ui.picture>=0) snprintf(command,sizeof(command),"visit,%d@%08lx",
                            ui.picture,(unsigned long)ui.selectedRoster);
                        accepted=command[0] && std::string_view(play::dispatch(tank,command))=="ok";
                        ui.seat=ui.picture=-1;
                    }
                    // An unrelated automatic job must not swallow an immediate menu edit.
                    if(accepted && tank.startedJobs==started) dirty=true;
                    ui.page=Page::Tank;
                    notice(accepted?"已应用":"暂无需要或正在照料");
                }
            }
            if(ui.page!=Page::Habitat) ui.clearChoice();
            if(ui.row!=3) ui.confirmHunt=false;
        } else if(ui.page==Page::Prism) {
            if(key.action==Control::Back || key.action==Control::Menu) ui.page=Page::Menu;
            if(key.action==Control::Primary && ui.calibration.confirm()) {
                tank.journal.profile=ui.calibration.profile;
                ui.prismView=ui.calibration.draft;tank.rememberView(ui.prismView);
                ui.page=Page::Tank;
                dirty=true;
                notice("画面已调整");
            }
            const bool plus=key.action==Control::Previous || key.action==Control::Louder;
            if(plus || key.action==Control::Next || key.action==Control::Quieter) {
                const bool cycle=!ui.controls.up && !ui.controls.touch;
                ui.calibration.adjust(plus || cycle?1:-1,cycle);
            }
        } else if(ui.page==Page::Play) {
            if(key.action!=Control::None) ui.page=Page::Menu;
        } else if(ui.page==Page::Climate) {
            if(key.action==Control::Primary || key.action==Control::Next || key.action==Control::Back) ui.page=climateReturn;
        } else {
            if(key.action==Control::Primary && !net.setup) requestSetup(true);
            if(key.action==Control::Next || key.action==Control::Back) {requestSetup(false);ui.page=Page::Menu;}
        }
        controls.focus(ui.page,previousRow!=ui.row);
        if(tank.state.toy!=localToy)
            ESP_LOGI("reef-band","toy=%d source=%s",int(tank.state.toy),localPage==Page::Tank?"tank":"menu");
        ui.micReady=microphoneReady();
        const auto webStart=esp_timer_get_time()/1000;
        trace.inputMs=webStart-now;
        // State replies describe the most recently submitted frame. At most
        // one is on the wire. Both renderers have already finished reading it.
        tank.saveStatus=!storageOK?2:dirty || manualCare || tank.albumDirty || tank.textDirty?1:0;
        Live live{ui,net,climate,audio,previous,dancePose(),chooseCity};
        const bool wasIdle=tank.job.action==Action::Idle;
        const auto webToy=tank.state.toy;
        if(pollPlay(tank,live) && (!wasIdle || tank.job.action==Action::Idle)) dirty=true;
        if(tank.state.toy!=webToy) ESP_LOGI("reef-band","toy=%d source=web",int(tank.state.toy));
        const auto simulationStart=esp_timer_get_time()/1000;
        trace.webMs=simulationStart-webStart;
        live.now=now;
        tank.musicPaused=live.followingMusic(tank);
        audio.add(now,takeAmbient());
        if(idleBeforeInput && tank.job.action!=Action::Idle) manualCare=true;
        climate.lamp=tank.state.lamp;
        if(takeKnock()) tank.splash();
        const int fishBefore=tank.count(Life::Fish);
        const auto completedJobs=tank.completedJobs;
        tank.advanceFrame(now-previous,climate);previous=now;
        if(manualCare && tank.completedJobs!=completedJobs) {
            dirty=true;
            manualCare=tank.pausedExchange.action!=Action::Idle || tank.job.action==Action::Exchange;
        }
        const bool quiet=!tank.day(climate) || tank.care.rest;
        setWaterSound(ui.soundOn?(quiet?std::min(1,ui.volume):ui.volume):0,
                      quiet?0:tank.water.strength,quiet?Sky::Unknown:net.weather.sky,
                      quiet || tank.showTicks?0:100-tank.care.clog,
                      farewellPosition(tank),tank.autoDanceEnabled());
        const auto emit=[&](Sound sound) {
            playTankSound(sound);
            if(live.gain(tank)) audio.add(now,sound);
        };
        static uint64_t beatAt=0;
        static unsigned beat=0;
        static uint64_t lastCue=0;
        if(tank.cue!=Action::Idle && (!lastCue || now-lastCue>=105)) {
            emit(soundFor(tank.nextCue()));lastCue=now;
        }
        else if(tank.tapped) emit(Sound::Knock);
        else if(tank.count(Life::Fish)>fishBefore) emit(Sound::Hatch);
        else if(!tank.farewell.active() && tank.showTicks && !tank.musicPaused && now-beatAt>=480) {
            constexpr int notes[][8]={{0,1,2,1,0,2,1,0},{2,2,1,0,1,1,0,2},{0,0,1,2,2,1,0,1}};
            beatAt=now;
            emit(Sound(int(Sound::Note)+notes[tank.song][beat++%8]));
        }
        tank.tapped=false;
        const auto saveStart=esp_timer_get_time()/1000;
        trace.simulationMs=saveStart-simulationStart;
        if(saves.due(now,dirty,tank.albumDirty || tank.textDirty)) {
            storageOK=store.write(tank,ui);
            trace.saveMs=esp_timer_get_time()/1000-saveStart;
            saves.completed(now,storageOK);
            if(storageOK) {dirty=false;tank.savedAt=tank.state.seconds;}
        }
        ui.notice=now-noticeAt<4500?message:(!storageOK?"存档不可用":nullptr);
        const int pose=live.pose(tank);
        // Label the buffer we draw, not the page active when it completes.
        trace.view=ui.page==Page::Play?FrameTrace::Play:
                   ui.page==Page::Tank?FrameTrace::Tank:FrameTrace::Other;
        FrameOutput::Result current{now,0,0,0,true,trace};
        FrameScene scene{pixels,tank,climate,net,ui,pose,&cache};
        const auto beginPrepare=esp_timer_get_time();
        scene.prepare();
        current.drawUs+=esp_timer_get_time()-beginPrepare;
        bool accounted=false;
        for(int top=0;top<reef::H;top+=rows) {
            const int count=std::min(rows,reef::H-top);
            const auto beginDraw=esp_timer_get_time();
            renderer.render(scene,top,count);
            current.drawUs+=esp_timer_get_time()-beginDraw;
            // Finished drawing into our own buffer. Reuse the previous one
            // only after it has left the panel driver, including on failure.
            const bool recovering=displayFailures!=0;
            output.drain(record);
            if(!recovering && displayFailures) {
                // Wait before retrying. Do not count a frame that never left RAM.
                readyForOverlap=false;
                accounted=true;
                break;
            }
            if(scene.cache && scene.cache->rebuild) output.invalidate();
            if(readyForOverlap && !displayFailures && count==reef::H &&
               output.submit(pixels,now,current.drawUs,trace)) {
                accounted=true;
                break;
            }
            output.invalidate();
            const auto beginTransfer=esp_timer_get_time();
            current.ok=board.presentRows(pixels,top,count);
            current.sendUs+=esp_timer_get_time()-beginTransfer;
            if(!current.ok) break;
        }
        if(!accounted) {
            current.end=esp_timer_get_time()/1000;
            current.trace.weatherEnd=ForecastActivity::sample();
            record(current);
            readyForOverlap=current.ok;
        }
        if(displayFailures) {
            vTaskDelay(pdMS_TO_TICKS(150));
            frameStart=xTaskGetTickCount();
        } else if(xTaskDelayUntil(&frameStart,pdMS_TO_TICKS(33))==pdFALSE) {
            // Rendering used the frame budget. Reschedule from now instead of
            // catching up several LCD updates after an expensive operation.
            vTaskDelay(1);
            frameStart=xTaskGetTickCount();
        }
    }
}
