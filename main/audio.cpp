#include "environment.hpp"
#include "audio_stream.hpp"
#include "rhythm.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>

namespace band {
namespace {
std::atomic<int> pose{-1};
std::atomic<bool> available{false},knock{false};
std::atomic<Sound> action{Sound::Silent};
std::atomic<int> settings{0};

void listenAndPlay(reef_board::AudioStream& stream) {
    Rhythm rhythm;
    TankSpeaker speaker;
    constexpr int n=Rhythm::blockSize;
    int16_t pcm[n],sound[n];
    while(stream.read(pcm,n)) {
        if(rhythm.listen(pcm,speaker.maskingEcho())) knock=true;
        const int dance=rhythm.pose();
        available=true;pose=dance;
        const int config=settings.load();
        const auto cue=action.exchange(Sound::Silent);
        const float wind=(config&127)/100.f;
        speaker.render(sound,n,config>>12,wind,Sky((config>>8)&15),cue,dance>=0);
        if(!stream.write(sound,n)) return;
    }
}

void audioTask(void*) {
    const auto& hw=reef_board::hardware();
    for(;;) {
        {
            auto stream=hw.open_audio(hw.audio);
            if(stream) listenAndPlay(*stream);
        }
        available=false;pose=-1;knock=false;
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}
}
void startAudio() {
    if(reef_board::hardware().open_audio) xTaskCreate(audioTask,"reef-audio",8192,nullptr,5,nullptr);
}
void setWaterSound(int volume,float strength,Sky sky) {
    settings=(volume<<12)|(int(sky)<<8)|int(strength*100);
}
void playTankSound(Sound sound) {action=sound;}
bool takeKnock() {return knock.exchange(false);}
bool microphoneReady() {return available.load();}
int dancePose() {return pose.load();}
}
