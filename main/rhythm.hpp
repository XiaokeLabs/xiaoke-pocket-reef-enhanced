#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace band {
// An onset is an increase relative to the recent energy in the same band.
// Work in 10 ms audio blocks so the detector has no wall-clock or radio dependency.
class Rhythm {
public:
    static constexpr int blockSize=160;
    bool listen(const int16_t* samples,bool speakerEcho=false) {
        std::array<float,3> energy{};
        for(int i=0;i<blockSize;++i) {
            const float input=samples[i];
            dc_+=.008f*(input-dc_);
            const float ac=input-dc_;
            bass_+=.067f*(ac-bass_);
            mid_+=.44f*(ac-mid_);
            energy[0]+=std::abs(bass_);
            energy[1]+=std::abs(mid_-bass_);
            energy[2]+=std::abs(ac-mid_);
        }
        ++tick_;
        float attack=0,level=0;
        for(size_t i=0;i<energy.size();++i) {
            float amplitude=energy[i]/blockSize;
            level+=amplitude;
            float rise=std::max(0.f,amplitude-envelope_[i]);
            attack+=std::min(4.f,rise/(12+average_[i]))*(i==0?1.4f:1.f);
            envelope_[i]+=.58f*(amplitude-envelope_[i]);
            average_[i]+=.035f*(amplitude-average_[i]);
        }
        const bool onset=level>35 && attack>std::max(.68f,novelty_*2.5f) && tick_-lastOnset_>=18;
        novelty_+=.045f*(attack-novelty_);
        if(onset && !speakerEcho) acceptOnset();
        listenForMelody(samples,level,speakerEcho);
        // A sharp attack after a quiet spell is a separate interaction from
        // a repeating beat. Wait for the sound to subside before startling fish.
        bool knock=false;
        if(speakerEcho || dancing_) impulse_=0;
        else if(quiet_>=22 && level>420 && attack>3 && tick_-lastKnock_>160) impulse_=tick_;
        if(impulse_) {
            if(tick_-impulse_>11) impulse_=0;
            else if(level<100) {knock=true;impulse_=0;lastKnock_=tick_;}
        }
        quiet_=!speakerEcho && level<100?std::min(quiet_+1,100u):0;
        if(dancing_ && tick_-lastMusic_>170) {
            dancing_=false;
            historyCount_=0;
            changes_=0;
        }
        return knock;
    }
    // 0..255 is one beat. Bit 8 changes the raised arm on alternate beats.
    int pose() const {
        if(!dancing_) return -1;
        const float beats=(tick_-lastBeat_)/period_;
        const int steps=int(beats);
        return int((beats-steps)*256) + ((alternate_ ^ ((steps&1)!=0)) ? 256 : 0);
    }
private:
    // Four-kHz mono is sufficient for this short pitch check. Look for a
    // repeating waveform over 20 ms, then require the note to persist for 60 ms.
    void listenForMelody(const int16_t* samples,float level,bool speakerEcho) {
        const int offset=(tick_&1)?0:40;
        for(int i=0;i<40;++i) {
            const auto* group=samples+i*4;
            tones_[offset+i]=(group[0]+group[1]+group[2]+group[3])*.25f;
        }
        if(speakerEcho || level<42) {
            toneWindows_=0;
            return;
        }
        if(offset==0 || (tick_%4)!=2) return;
        float mean=0;
        for(float sample:tones_) mean+=sample;
        mean/=tones_.size();
        float prev=2,prev2=2;
        int pitch=0;
        for(int lag=3;lag<=39;++lag) {
            float cross=0,power=1;
            for(int i=0;i<40;++i) {
                const float left=tones_[i]-mean,right=tones_[i+lag]-mean;
                cross+=left*right;
                power+=left*left+right*right;
            }
            const float similarity=2*cross/power;
            if(prev>.79f && prev>=similarity && prev>prev2) {pitch=lag-1;break;}
            prev2=prev;prev=similarity;
        }
        if(!pitch) {toneWindows_=0;return;}
        toneWindows_=std::abs(pitch-candidatePitch_)<=1?std::min(toneWindows_+1,3):1;
        candidatePitch_=pitch;
        if(toneWindows_<3) return;
        // Learn a steady room tone before music begins. It may still be
        // present after the song stops, at roughly the same level.
        if(backgroundPitch_ && std::abs(pitch-backgroundPitch_)<=1 && level<=backgroundLevel_*1.5f) {
            if(!dancing_) backgroundLevel_+=.04f*(level-backgroundLevel_);
            return;
        }
        if(!lastPitch_ || tick_-lastTone_>180) {
            lastPitch_=pitch;
            changes_=0;
            noteSince_=tick_;
        } else if(std::abs(pitch-lastPitch_)>std::max(1.f,lastPitch_*.075f)) {
            lastPitch_=pitch;
            noteSince_=tick_;
            if(tick_-lastChange_>180) changes_=0;
            lastChange_=tick_;
            changes_=std::min(changes_+1,3);
            if(!dancing_ && changes_>=3) {
                dancing_=true;
                period_=50;
                lastBeat_=tick_;
            }
        }
        lastTone_=tick_;
        if(dancing_) lastMusic_=tick_;
        else if(tick_-noteSince_>=200) {
            backgroundPitch_=pitch;
            backgroundLevel_=level;
        }
    }
    void acceptOnset() {
        lastOnset_=tick_;
        // Once locked, intermediate eighth notes do not shift the downbeat.
        if(dancing_) {
            const unsigned since=tick_-lastBeat_;
            const int beats=int(std::lround(since/period_));
            if(beats>=1 && beats<=2 && std::abs(since-beats*period_)<=period_*.16f) {
                period_+=.18f*(float(since)/beats-period_);
                lastBeat_=lastMusic_=tick_;
                if(beats&1) alternate_=!alternate_;
            }
        }
        if(!dancing_ || tick_-lastBeat_>2.3f*period_) {
            // A candidate pulse must line up across three previous beats.
            // Prefer intervals around a walking tempo when subdivisions fit too.
            float best=1e6f;
            for(size_t i=0;i<historyCount_;++i) {
                const unsigned interval=tick_-history_[i];
                if(interval<30 || interval>103) continue;
                float score=std::abs(float(interval)-51)*.08f;
                bool matched=true;
                for(int multiple=2;multiple<=3;++multiple) {
                    int error=1000;
                    for(size_t j=i+1;j<historyCount_;++j)
                        error=std::min(error,std::abs(int(tick_-history_[j])-int(multiple*interval)));
                    if(error>std::max(3.f,interval*.115f)) {matched=false;break;}
                    score+=error;
                }
                if(matched && score<best) {best=score;period_=float(interval);}
            }
            if(best<1e6f) {lastBeat_=lastMusic_=tick_;dancing_=true;alternate_=!alternate_;}
        }
        std::move_backward(history_.begin(),history_.end()-1,history_.end());
        history_[0]=tick_;
        historyCount_=std::min(historyCount_+1,history_.size());
    }
    std::array<float,80> tones_{};
    unsigned lastMusic_=0,lastTone_=0,lastChange_=0,noteSince_=0;
    int backgroundPitch_=0;
    float backgroundLevel_=0;
    int candidatePitch_=0,lastPitch_=0,toneWindows_=0,changes_=0;
    unsigned impulse_=0,quiet_=0,lastKnock_=0;
    unsigned tick_=0,lastOnset_=0,lastBeat_=0;
    size_t historyCount_=0;
    std::array<unsigned,16> history_{};
    float period_=50,dc_=0,bass_=0,mid_=0,novelty_=0;
    std::array<float,3> envelope_{},average_{};
    bool dancing_=false,alternate_=false;
};
}
