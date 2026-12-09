#include "screen.hpp"
#include "keys.hpp"
#include "game_board.hpp"
#include "build_identity.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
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
    auto* pixels=static_cast<uint16_t*>(heap_caps_malloc(reef::W*reef::H*sizeof(uint16_t),MALLOC_CAP_SPIRAM));
    if(!pixels || !board.initialize()) {heap_caps_free(pixels);ESP_LOGE("reef-band","Display initialization failed");return;}
    Tank tank;
    Progress store;
    UI ui{};
    bool storageOK=store.open(tank,ui);
    startNetwork(tank.state.city);startSensors();startAudio();
    Page climateReturn=Page::Menu;Key center,up,down;TankKeys tankKeys;
    uint32_t previous=esp_timer_get_time()/1000, lastSaved=previous,noticeAt=previous;
    char volumeMessage[48]{};
    const char* message=storageOK?"同时按住上下键打开照料菜单":"存档不可用";
    bool dirty=false;
    for(;;) {
        uint32_t now=esp_timer_get_time()/1000;
        auto ok=center.sample(board.boot_down(),now,3000);
        auto higher=up.sample(board.action_key_down(1),now,800);
        auto lower=down.sample(board.action_key_down(2),now,800);
        const auto tankKey=tankKeys.sample(up.stable,down.stable,higher,lower,now);
        const auto net=networkView();
        tank.state.city=net.city;
        const Climate climate{net.weather,sensorView(),tank.state.lamp};
        auto notice=[&](const char* value){message=value;noticeAt=now;};
        if(ok==Press::Long) {
            store.write(tank.state,ui);
            while(board.boot_down()) vTaskDelay(pdMS_TO_TICKS(30));
            esp_restart();
        }
        if(ui.page==Page::Tank) {
            if(ok==Press::Short) {tank.feed();playTankSound(Sound::Feed);dirty=true;notice("鱼食已投下");}
            if(tankKey==TankKey::Environment) {climateReturn=Page::Tank;ui.page=Page::Climate;}
            if(tankKey==TankKey::Toy) {
                tank.changeToy();dirty=true;
                const char* toys[]={"玩具 · 彩球","玩具 · 游泳圈","玩具 · 小黄鸭"};notice(toys[tank.state.toy]);
            }
            if(tankKey==TankKey::Louder || tankKey==TankKey::Quieter) {
                int previousLevel=ui.soundOn?ui.volume:0;
                ui.volume=std::clamp(previousLevel+(tankKey==TankKey::Louder?1:-1),0,maxVolume);
                ui.soundOn=ui.volume>0;
                dirty=true;
                snprintf(volumeMessage,sizeof(volumeMessage),"鱼缸音量  %d / %d",ui.volume,maxVolume);
                notice(volumeMessage);
            }
            if(tankKey==TankKey::Menu) {ui.page=Page::Menu;ui.row=0;}
        } else if(ui.page==Page::Menu) {
            if(tankKey==TankKey::Environment) ui.row=(ui.row+6)%7;
            if(tankKey==TankKey::Toy) ui.row=(ui.row+1)%7;
            if(tankKey==TankKey::Menu) ui.page=Page::Tank;
            if(ok==Press::Short) {
                switch(ui.row) {
                case 0: tank.clean();dirty=true;ui.page=Page::Tank;notice("鱼缸已清理");break;
                case 1: chooseCity((net.city+1)%(cityCount+int(net.custom)));dirty=true;break;
                case 2: tank.state.lamp=(tank.state.lamp+1)%3;dirty=true;break;
                case 3: climateReturn=Page::Menu;ui.page=Page::Climate;break;
                case 4: ui.page=Page::Setup;break;
                case 5:
                    ui.soundOn=!(ui.soundOn && ui.volume);
                    if(ui.soundOn && !ui.volume) ui.volume=defaultVolume;
                    dirty=true;break;
                case 6: ui.page=Page::Tank;break;
                }
            }
        } else if(ui.page==Page::Climate) {
            if(ok==Press::Short || lower==Press::Short) ui.page=climateReturn;
        } else {
            if(ok==Press::Short && !net.setup) requestSetup(true);
            if(lower==Press::Short) {requestSetup(false);ui.page=Page::Menu;}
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
        frame(pixels,tank,climate,net,ui,dancePose());board.present(pixels);
        vTaskDelay(pdMS_TO_TICKS(22));
    }
}
