#pragma once
#include "tank.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace band {
inline constexpr int defaultVolume=2,maxVolume=5;
enum class Sound { Silent, Wash, Rain, Thunder, Feed, Hatch };

// Short one-shot effects leave listening windows between the water sounds.
// Neither the renderer nor the speaker output ever receives microphone samples.
class Soundscape {
public:
    void play(Sound sound,float wind=0) {
        effect_=sound;
        remaining_=duration_=sound==Sound::Wash?3200:sound==Sound::Rain?2250:
                              sound==Sound::Thunder?4600:sound==Sound::Hatch?3500:
                              sound==Sound::Feed?1450:0;
        gain_=sound==Sound::Wash?600+1500*wind:1600;
        phase_=0;low_=0;
    }
    bool render(int16_t* output,int count,int volume=defaultVolume) {
        const bool active=remaining_>0;
        for(int i=0;i<count;++i) {
            if(!remaining_) {output[i]=0;continue;}
            const float progress=1-float(remaining_--)/duration_;
            const float envelope=4*progress*(1-progress);
            noise_=1664525u*noise_+1013904223u;
            const float white=(int(noise_>>16)-32768)/32768.f;
            low_+=(effect_==Sound::Thunder?.024f:.19f)*(white-low_);
            float value=0;
            switch(effect_) {
            case Sound::Wash: value=2.6f*low_;break;
            case Sound::Thunder: value=4.2f*low_+.18f*std::sin(progress*116);break;
            case Sound::Rain:
                phase_+=.64f+.45f*progress;
                value=.85f*std::sin(phase_)*std::exp(-11*std::fmod(progress,.42f));break;
            case Sound::Feed: case Sound::Hatch:
                phase_+=.000392699f*(effect_==Sound::Feed?420+650*progress:630+(progress>.48f?430:0));
                value=std::sin(phase_);break;
            default:break;
            }
            output[i]=int16_t(std::clamp(gain_*value*envelope,-4000.f,4000.f)*volume/maxVolume);
        }
        return active;
    }
private:
    Sound effect_=Sound::Silent;
    uint32_t noise_=0x9a401u;
    int remaining_=0,duration_=0;
    float gain_=0,phase_=0,low_=0;
};

// Called once per 10 ms I2S block. Give external music priority over effects.
class TankSpeaker {
public:
    bool maskingEcho() const {return echoBlocks_!=0;}
    void render(int16_t* output,int count,int volume,float wind,Sky sky,Sound cue,bool dancing) {
        if(echoBlocks_) --echoBlocks_;
        if(!volume || dancing) synth_.play(Sound::Silent);
        else if(cue!=Sound::Silent) synth_.play(cue);
        else if(!ambientIn_) {
            if(sky==Sky::Storm && sequence_%3==0) synth_.play(Sound::Thunder);
            else if(sky==Sky::Rain || sky==Sky::Storm) synth_.play(Sound::Rain);
            else if(wind>.14f) synth_.play(Sound::Wash,wind);
        }
        if(!ambientIn_) {
            ++sequence_;
            ambientIn_=unsigned(670-290*wind)+(sequence_*61)%143;
        } else --ambientIn_;
        // Cover DMA buffering and acoustic decay after the last non-silent block.
        if(synth_.render(output,count,volume)) echoBlocks_=22;
    }
private:
    Soundscape synth_;
    unsigned ambientIn_=350,sequence_=0,echoBlocks_=0;
};
}
