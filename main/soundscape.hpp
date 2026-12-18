#pragma once
#include "tank.hpp"
#include "farewell_track.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace band {
inline constexpr int defaultVolume=2,maxVolume=5;
enum class Sound { Silent, Wash, Rain, Thunder, Feed, Hatch, Crumbs, Switch, Heater, Fan, Aerator,
                   Pump, Rinse, Siphon, Drain, Fill, Wiper, Snip, Net, Rest, Release, Knock, Note, Chord, Bell, Current, Pearls, Outflow };

// Start after the swallow. Both endpoints can join the recording in
// progress without restarting it or replaying a missed event.
inline int farewellPosition(const Tank& t) {
    if(!t.farewell.active() || !t.lagoon.farewellMusic() || t.musicPaused) return -1;
    const int ms=int(t.farewell.age*1000+.5f)-240;
    return ms>=0 && ms<march::milliseconds?ms:-1;
}
inline Sound soundFor(Action a) {
    constexpr Sound cues[]={Sound::Silent,Sound::Feed,Sound::Crumbs,Sound::Switch,Sound::Heater,Sound::Fan,
        Sound::Aerator,Sound::Pump,Sound::Rinse,Sound::Siphon,Sound::Drain,Sound::Fill,Sound::Wiper,
        Sound::Snip,Sound::Net,Sound::Rest,Sound::Release};
    static_assert(std::size(cues)==int(Action::Total));
    return cues[int(a)];
}

// Short one-shot effects leave listening windows between the water sounds.
// Neither the renderer nor the speaker output ever receives microphone samples.
class Soundscape {
public:
    void play(Sound sound,float wind=0) {
        effect_=sound;
        remaining_=duration_=sound==Sound::Wash?3200:sound==Sound::Rain?2250:
                              sound==Sound::Thunder?4600:sound==Sound::Hatch?3500:
                              sound==Sound::Feed?1950:sound==Sound::Silent?0:
                              sound==Sound::Switch || sound==Sound::Knock?1150:5200;
        gain_=sound==Sound::Wash?600+1500*wind:1600;
        if(sound==Sound::Current || sound==Sound::Pearls || sound==Sound::Outflow) {
            remaining_=duration_=sound==Sound::Current?14600:10800;
            gain_=470+290*wind;
        }
        phase_=0;low_=0;deep_=0;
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
            case Sound::Current:case Sound::Pearls:case Sound::Outflow: {
                // Soft low-pass flow plus irregular, pitch-rising air releases.
                deep_+=.036f*(low_-deep_);
                float hum=std::sin(progress*duration_*.0345f);
                float p=std::fmod(progress*(effect_==Sound::Pearls?7:4)+progress*progress*.88f,1.f);
                phase_+=.092f+p*.41f+.035f*std::sin(progress*27);
                float pop=std::sin(phase_)*p*12*std::exp(-7*p);
                value=effect_==Sound::Current?deep_*3+.19f*hum:
                      effect_==Sound::Pearls?pop*1.5f+low_*.38f:low_*1.5f+deep_*.86f+pop*.64f;
                break;
            }
            case Sound::Wash: value=2.6f*low_;break;
            case Sound::Thunder: value=4.2f*low_+.18f*std::sin(progress*116);break;
            case Sound::Rain:
                phase_+=.64f+.45f*progress;
                value=.85f*std::sin(phase_)*std::exp(-11*std::fmod(progress,.42f));break;
            case Sound::Switch:case Sound::Snip:case Sound::Knock:
                value=(effect_==Sound::Knock?std::sin(progress*86):white*2)*
                      std::exp(-9*std::fmod(progress,effect_==Sound::Snip?.4f:1.f));break;
            case Sound::Wiper:case Sound::Net:
                value=low_*2.8f*std::abs(std::sin(progress*(effect_==Sound::Wiper?6.28f:3.14f)));break;
            case Sound::Heater:case Sound::Pump:case Sound::Fan:
                phase_+=effect_==Sound::Heater?.0236f:effect_==Sound::Pump?.041f:.051f+.023f*progress;
                value=.38f*std::sin(phase_)+low_*(effect_==Sound::Fan?1.9f:.63f);break;
            case Sound::Drain:case Sound::Fill:case Sound::Siphon:case Sound::Rinse:
                phase_+=.064f+(effect_==Sound::Fill?progress:1-progress)*.19f;
                value=low_*(effect_==Sound::Rinse?2.8f:1.9f)+.48f*std::sin(phase_)*
                      std::sin(progress*(effect_==Sound::Drain?22:effect_==Sound::Siphon?51:90));break;
            case Sound::Crumbs:case Sound::Aerator:case Sound::Release:case Sound::Feed: {
                float p=std::fmod(progress*(effect_==Sound::Crumbs?9:effect_==Sound::Aerator?6:effect_==Sound::Feed?3:2),1.f);
                phase_+=.12f+.42f*p;
                value=(std::sin(phase_)+.6f*white)*4*p*(1-p);break;
            }
            case Sound::Rest:case Sound::Note:case Sound::Chord:case Sound::Bell:
                phase_+=effect_==Sound::Rest?.0864f:effect_==Sound::Note?.2055f:effect_==Sound::Chord?.2589f:.3079f;
                value=.7f*std::sin(phase_)+.25f*std::sin(phase_*1.5f);break;
            case Sound::Hatch:
                phase_+=.000392699f*(630+(progress>.48f?430:0));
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
    float gain_=0,phase_=0,low_=0,deep_=0;
};

// Match a live microphone block against recent loudspeaker output, including
// DMA delay. Compare the waveform at 2 kHz, allowing different gains.
// The reference contains only samples sent to the speaker.
class MarchEcho {
    static constexpr int window=20, history=window*22;
    int16_t reference_[history]{};
    int used_=0;
    static int16_t average(const int16_t* p) {
        int sum=0;
        for(int i=0;i<8;++i)sum+=p[i];
        return int16_t(sum/64);
    }
public:
    void record(const int16_t* out,int count) {
        if(count!=window*8) {used_=0;return;}
        if(used_==history) {
            std::move(reference_+window,reference_+history,reference_);
            used_-=window;
        }
        for(int i=0;i<window;++i)reference_[used_++]=average(out+8*i);
    }
    void clear() {used_=0;}
    bool active() const {return used_>0;}
    bool matches(const int16_t* mic) const {
        int16_t block[window];
        int power=0;
        for(int i=0;i<window;++i) {
            block[i]=average(mic+8*i);
            power+=block[i]*block[i];
        }
        if(power<window*4)return true;
        for(int s=used_-window;s>=0;--s) {
            int cross=0,energy=0;
            for(int i=0;i<window;++i) {
                const int sample=reference_[s+i];
                cross+=block[i]*sample;
                energy+=sample*sample;
            }
            if(energy && int64_t(cross)*cross*10>int64_t(power)*energy*7)return true;
        }
        return false;
    }
};

// Called once per 10 ms I2S block. Give external music priority over effects.
class TankSpeaker {
public:
    bool maskingEcho() const {return echoBlocks_!=0;}
    // The three local notes contain a fundamental and its 3:2 partial.
    // At two periods both repeat. Ignore a matching speaker echo, while
    // allowing unrelated microphone audio to reach the onset detector.
    bool maskingEcho(const int16_t* mic) const {
        if(marchEcho_.active())return marchEcho_.matches(mic);
        if(!echoBlocks_ || !period_) return maskingEcho();
        float power=0,residual=0;
        for(int i=period_;i<160;++i) {
            const float x=mic[i],d=x-mic[i-period_];
            power+=x*x;residual+=d*d;
        }
        return power<24000 || residual<.08f*power;
    }
    Sound render(int16_t* output,int count,int volume,float wind,Sky sky,Sound cue,bool dancing,unsigned circulation=0,
                 int marchMs=-1) {
        const bool playing=marchMs>=0 && volume && !dancing;
        Sound ambient=Sound::Silent;
        if(echoBlocks_) --echoBlocks_;
        if(!volume || dancing) synth_.play(Sound::Silent);
        else if(cue!=Sound::Silent) {
            period_=cue==Sound::Note?61:cue==Sound::Chord?49:cue==Sound::Bell?41:0;
            synth_.play(cue);ambientIn_=std::max(ambientIn_,160u);}
        else if(!playing && !ambientIn_) {
            if(sky==Sky::Storm && sequence_%3==0) ambient=Sound::Thunder;
            else if(sky==Sky::Rain || sky==Sky::Storm) ambient=Sound::Rain;
            else if(wind>.14f && (!circulation || sequence_%2)) ambient=Sound::Wash;
            else if(circulation) {
                ambient=sequence_%3==0?Sound::Outflow:sequence_%3==1?Sound::Pearls:Sound::Current;
            }
            if(ambient!=Sound::Silent) period_=0;
            if(ambient!=Sound::Silent) synth_.play(ambient,ambient==Sound::Wash?wind:circulation/100.f);
        }
        if(!ambientIn_) {
            ++sequence_;
            ambientIn_=unsigned(670-290*wind)+(sequence_*61)%143;
        } else --ambientIn_;
        // Cover DMA buffering and acoustic decay after the last non-silent block.
        if(synth_.render(output,count,volume)) echoBlocks_=22;
        march_.mix(output,count,volume,playing?marchMs:-1);
        if(playing) {
            period_=0;echoBlocks_=22;
            marchEcho_.record(output,count);
        } else marchEcho_.clear();
        return ambient;
    }
private:
    Soundscape synth_;
    march::Player march_;
    MarchEcho marchEcho_;
    int period_=0;
    unsigned ambientIn_=350,sequence_=0,echoBlocks_=0;
};
}
