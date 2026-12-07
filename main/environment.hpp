#pragma once
#include "tank.hpp"
#include "soundscape.hpp"
namespace band {
struct City { const char* name; double lat, lon; };
inline constexpr City cities[]={{"珠海",22.27,113.58},{"北京",39.90,116.41},{"上海",31.23,121.47},{"广州",23.13,113.26},
    {"深圳",22.54,114.06},{"杭州",30.27,120.15},{"成都",30.57,104.07},{"哈尔滨",45.80,126.53}};
inline constexpr int cityCount=sizeof(cities)/sizeof(*cities);
inline constexpr int customCity=cityCount;
struct NetworkView {
    Weather weather{};
    bool online=false, setup=false, saved=false, custom=false;
    int city=0;
    char customName[24]{};
    char password[12]{};
};
void startNetwork(int city);
void chooseCity(int city);
void requestSetup(bool active);
NetworkView networkView();
void startSensors();
Sensors sensorView();
void startAudio();
void setWaterSound(int volume,float strength,Sky sky);
void playTankSound(Sound sound);
bool takeKnock();
bool microphoneReady();
int dancePose();
}
