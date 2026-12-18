#include "environment.hpp"
#include "audio_stream.hpp"
#include "rhythm.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>
#include "esp_timer.h"
#include "esp_log.h"

namespace band {
namespace {
std::atomic<int> pose{-1};
std::atomic<bool> available{false},knock{false};
std::atomic<Sound> action{Sound::Silent},ambient{Sound::Silent};
std::atomic<int> settings{0},marchPosition{-1};
// Keep listening for physical knocks regardless of the band's preference.
constexpr int followMusicBit=1<<23;

// Report on the display task. Serial output must not stall the audio worker.
std::atomic<unsigned> blocks{0},longestUs{0},freeStack{0},interruptions{0};
void listenAndPlay(reef_board::AudioStream& stream) {
    Rhythm rhythm;
    TankSpeaker speaker;
    constexpr int n=Rhythm::blockSize;
    int16_t pcm[n],sound[n];
    int64_t last=esp_timer_get_time(),start=last;
    unsigned frames=0,longest=0;
    while(stream.read(pcm,n)) {
        if(rhythm.listen(pcm,speaker.maskingEcho(pcm))) knock=true;
        const int dance=rhythm.pose();
        available=true;pose=dance;
        const int config=settings.load();
        const auto cue=action.exchange(Sound::Silent);
        const float wind=(config&127)/100.f;
        const auto water=speaker.render(sound,n,(config>>12)&7,wind,Sky((config>>8)&15),cue,
                                        (config&followMusicBit) && dance>=0,(config>>16)&127,
                                        marchPosition.load());
        if(water!=Sound::Silent) ambient=water;
        if(!stream.write(sound,n)) break;
        auto end=esp_timer_get_time();
        ++frames;
        longest=std::max(longest,unsigned(end-last));last=end;
        if(end-start>=60000000) {
            longestUs=longest;freeStack=uxTaskGetStackHighWaterMark(nullptr);blocks=frames;
            frames=longest=0;start=end;
        }
    }
    ++interruptions;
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
void reportAudio() {
    unsigned count=blocks.exchange(0),errors=interruptions.exchange(0);
    if(count || errors)
        ESP_LOGI("reef-audio","blocks=%u longest_us=%u stack=%u interruptions=%u",
                 count,longestUs.load(),freeStack.load(),errors);
}
void startAudio() {
    if(reef_board::hardware().open_audio) xTaskCreate(audioTask,"reef-audio",8192,nullptr,5,nullptr);
}
void setWaterSound(int volume,float strength,Sky sky,int circulation,int marchMs,bool autoDance) {
    marchPosition=marchMs;
    settings=(autoDance?followMusicBit:0)|(circulation<<16)|(volume<<12)|(int(sky)<<8)|int(strength*100);
}
void playTankSound(Sound sound) {action=sound;}
Sound takeAmbient() {return ambient.exchange(Sound::Silent);}
bool takeKnock() {return knock.exchange(false);}
bool microphoneReady() {return available.load();}
int dancePose() {return pose.load();}
}
