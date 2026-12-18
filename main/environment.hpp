#pragma once
#include "tank.hpp"
#include "soundscape.hpp"
#include "qrcodegen.h"
#include <cstdio>
#include <cstring>
#include <mutex>
namespace band {
// The network task holds short-lived handles in the same partition as the
// aquarium. No such handle may outlive a remount after a failed write.
inline std::mutex storageMount;

struct City { const char* name; double lat, lon; };
inline constexpr City cities[]={{"珠海",22.27,113.58},{"北京",39.90,116.41},{"上海",31.23,121.47},{"广州",23.13,113.26},
    {"深圳",22.54,114.06},{"杭州",30.27,120.15},{"成都",30.57,104.07},{"哈尔滨",45.80,126.53}};
inline constexpr int cityCount=sizeof(cities)/sizeof(*cities);
inline constexpr int customCity=cityCount;
struct Invitation {
    char address[24]{},pin[7]{};
    uint32_t session=0;
    uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(2)]{};
    bool encode() {
        qr[0]=0;
        if(!address[0] || !qrcodegen_isAlphanumeric(address) ||
           std::strlen(pin)!=6 || !qrcodegen_isNumeric(pin)) return false;
        // http://<IPv4>:8080/#<pin>. Encode the host in alphanumeric mode:
        // even a 15-character IP fits version 2 at three pixels per module.
        uint8_t scheme[]="http://",host[sizeof(address)],fragment[]="/#000000";
        std::memcpy(fragment+2,pin,6);
        const qrcodegen_Segment parts[]={
            {qrcodegen_Mode_BYTE,7,scheme,7*8},
            qrcodegen_makeAlphanumeric(address,host),
            {qrcodegen_Mode_BYTE,8,fragment,8*8}
        };
        uint8_t scratch[sizeof(qr)];
        return qrcodegen_encodeSegmentsAdvanced(parts,3,qrcodegen_Ecc_LOW,2,2,
                                                qrcodegen_Mask_AUTO,true,scratch,qr);
    }
    bool module(int x,int y) const {return qrcodegen_getModule(qr,x,y);}
};
inline constexpr char setupSsid[]="ReefBand";
struct SetupQr {
    static constexpr int version=3,modules=17+4*version;
    uint8_t data[qrcodegen_BUFFER_LEN_FOR_VERSION(version)]{};
    bool encode(const char* password) {
        data[0]=0;
        if(std::strlen(password)!=10 || !qrcodegen_isNumeric(password)) return false;
        char payload[64];
        std::snprintf(payload,sizeof(payload),"WIFI:T:WPA;S:%s;P:%s;;",setupSsid,password);
        uint8_t scratch[sizeof(data)];
        return qrcodegen_encodeText(payload,scratch,data,qrcodegen_Ecc_MEDIUM,version,version,
                                    qrcodegen_Mask_AUTO,true);
    }
};
struct NetworkView {
    Invitation play{};
    Weather weather{};
    bool online=false, setup=false, saved=false, custom=false;
    int city=0;
    char customName[24]{};
    char password[12]{};
    SetupQr setupQr{};
};
void startNetwork(int city);
bool chooseCity(int city);
Sound takeAmbient();
void requestSetup(bool active);
NetworkView networkView();
void startSensors();
Sensors sensorView();
void reportAudio();
void startAudio();
void setWaterSound(int volume,float strength,Sky sky,int circulation,int marchMs,bool autoDance);
void playTankSound(Sound sound);
bool takeKnock();
bool microphoneReady();
int dancePose();
}
