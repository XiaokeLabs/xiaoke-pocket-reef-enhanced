#include "screen.hpp"
#include "keys.hpp"
#include "game_board.hpp"
#include "build_identity.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
namespace band {
namespace {
class Progress {
    nvs_handle_t h=0;
    bool writable=false;
public:
    bool open(Tank& tank,UI& ui) {
        if(nvs_flash_init()!=ESP_OK || nvs_open("reefband",NVS_READWRITE,&h)!=ESP_OK) return false;
        Save snapshot{};
        size_t bytes=sizeof(snapshot);
        auto err=nvs_get_blob(h,"tank1",&snapshot,&bytes);
        if(err==ESP_OK && bytes==sizeof(snapshot) && valid(snapshot,cityCount+1)) tank.state=snapshot;
        else if(err!=ESP_ERR_NVS_NOT_FOUND) return false;
        uint8_t setting=1;
        if(nvs_get_u8(h,"sound",&setting)==ESP_OK) ui.soundOn=setting!=0;
        if(nvs_get_u8(h,"volume",&setting)==ESP_OK && setting<=maxVolume) ui.volume=setting;
        return writable=true;
    }
    bool write(const Save& s,const UI& ui) {
        return writable && nvs_set_blob(h,"tank1",&s,sizeof(s))==ESP_OK &&
               nvs_set_u8(h,"sound",ui.soundOn)==ESP_OK && nvs_set_u8(h,"volume",ui.volume)==ESP_OK && nvs_commit(h)==ESP_OK;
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
    Tank tank;
    Progress store;
    UI ui{};
    ui.controls=board.controls();
    bool storageOK=store.open(tank,ui);
    startNetwork(tank.state.city);startSensors();startAudio();
    Page climateReturn=Page::Menu;ReefControls controls;
    uint32_t previous=esp_timer_get_time()/1000, lastSaved=previous,noticeAt=previous;
    char volumeMessage[48]{};
    const char* message=storageOK?(ui.controls.chord()&&!ui.controls.touch?"同时按住上下键打开照料菜单":nullptr):"存档不可用";
    bool dirty=false;
    unsigned displayFailures=0;
    for(;;) {
        uint32_t now=esp_timer_get_time()/1000;
        const auto keys=board.keys();
        const auto contact=board.touch();
        auto key=controls.buttons(ui.page,ui.controls,keys.primary,keys.up,keys.down,keys.back,keys.exit,now);
        const auto tap=controls.pointer(ui.page,ui.controls,contact.down,contact.x,contact.y,ui.row,contact.valid);
        if(key.action==Control::None) key=tap;
        if(displayFailures && key.action!=Control::Exit) key={};
        if(key.row>=0) ui.row=key.row;
        const auto net=networkView();
        tank.state.city=net.city;
        const Climate climate{net.weather,sensorView(),tank.state.lamp};
        auto notice=[&](const char* value){message=value;noticeAt=now;};
        if(key.action==Control::Exit) {
            const auto* running=esp_ota_get_running_partition();
            const auto* factory=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,nullptr);
            if(!store.write(tank.state,ui)) ESP_LOGW("reef-band","Could not save progress at exit");
            if(!factory || !running || (running->address!=factory->address && esp_ota_set_boot_partition(factory)!=ESP_OK))
                notice("返回启动器失败");
            else {
                while(board.keys().exit) vTaskDelay(pdMS_TO_TICKS(30));
                esp_restart();
            }
        }
        const auto changeToy=[&] {
            tank.changeToy();dirty=true;
            const char* toys[]={"玩具 · 彩球","玩具 · 游泳圈","玩具 · 小黄鸭"};notice(toys[tank.state.toy]);
        };
        if(ui.page==Page::Tank) {
            if(key.action==Control::Primary) {tank.feed();playTankSound(Sound::Feed);dirty=true;notice("鱼食已投下");}
            if(key.action==Control::Previous) {climateReturn=Page::Tank;ui.page=Page::Climate;}
            if(key.action==Control::Next) changeToy();
            if(key.action==Control::Louder || key.action==Control::Quieter) {
                int previousLevel=ui.soundOn?ui.volume:0;
                ui.volume=std::clamp(previousLevel+(key.action==Control::Louder?1:-1),0,maxVolume);
                ui.soundOn=ui.volume>0;
                dirty=true;
                snprintf(volumeMessage,sizeof(volumeMessage),"鱼缸音量  %d / %d",ui.volume,maxVolume);
                notice(volumeMessage);
            }
            if(key.action==Control::Menu) {ui.page=Page::Menu;ui.row=0;}
        } else if(ui.page==Page::Menu) {
            if(key.action==Control::Previous) ui.row=(ui.row+MenuItems-1)%MenuItems;
            if(key.action==Control::Next) ui.row=(ui.row+1)%MenuItems;
            if(key.action==Control::Menu || key.action==Control::Back) ui.page=Page::Tank;
            if(key.action==Control::Primary) {
                switch(ui.row) {
                case 0: tank.clean();dirty=true;ui.page=Page::Tank;notice("鱼缸已清理");break;
                case 1: chooseCity((net.city+1)%(cityCount+int(net.custom)));dirty=true;break;
                case 2: tank.state.lamp=(tank.state.lamp+1)%3;dirty=true;break;
                case 3: climateReturn=Page::Menu;ui.page=Page::Climate;break;
                case 4: ui.page=Page::Setup;break;
                case 5:
                    if(ui.controls.chord()&&!ui.controls.touch) {
                        ui.soundOn=!(ui.soundOn && ui.volume);
                        if(ui.soundOn && !ui.volume) ui.volume=defaultVolume;
                    } else {
                        ui.volume=(ui.soundOn?ui.volume+1:1)%(maxVolume+1);
                        ui.soundOn=ui.volume>0;
                    }
                    dirty=true;break;
                case 6: changeToy();ui.page=Page::Tank;break;
                case 7: ui.page=Page::Tank;break;
                }
            }
        } else if(ui.page==Page::Climate) {
            if(key.action==Control::Primary || key.action==Control::Next || key.action==Control::Back) ui.page=climateReturn;
        } else {
            if(key.action==Control::Primary && !net.setup) requestSetup(true);
            if(key.action==Control::Next || key.action==Control::Back) {requestSetup(false);ui.page=Page::Menu;}
        }
        if(takeKnock()) tank.splash();
        const int fishBefore=tank.count(Life::Fish);
        tank.advance(std::min(.25f,(now-previous)/1000.f),climate);previous=now;
        if(tank.count(Life::Fish)>fishBefore) playTankSound(Sound::Hatch);
        setWaterSound(ui.soundOn?ui.volume:0,tank.water.strength,net.weather.sky);
        if(now-lastSaved>=60000 || (dirty && now-lastSaved>=5000)) {
            storageOK=store.write(tank.state,ui);lastSaved=now;dirty=false;
        }
        ui.notice=now-noticeAt<4500?message:(!storageOK?"存档不可用":nullptr);
        ui.micReady=microphoneReady();
        const int pose=dancePose();
        bool frameComplete=true;
        for(int top=0;top<reef::H;top+=rows) {
            const int count=std::min(rows,reef::H-top);
            frame(pixels,tank,climate,net,ui,pose,top,count);
            if(!board.presentRows(pixels,top,count)) {
                ESP_LOGE("reef-band","Display transfer failed at row %d",top);
                frameComplete=false;
                break;
            }
        }
        if(frameComplete) displayFailures=0;
        else if(++displayFailures>=3) {
            if(!store.write(tank.state,ui)) ESP_LOGW("reef-band","Could not save before display recovery");
            esp_restart();
        }
        vTaskDelay(pdMS_TO_TICKS(frameComplete?22:150));
    }
}
