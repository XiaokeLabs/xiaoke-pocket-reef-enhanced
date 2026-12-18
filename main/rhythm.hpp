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
        // Separate a percussive note from a click. A usable onset needs a
        // sustained, coloured tail. Confirmation lags the onset by 60 ms.
        const bool onset=level>15 && attack>std::max(.68f,novelty_*2.5f) && tick_-lastOnset_>=18;
        novelty_+=.045f*(attack-novelty_);
        const bool active=dancing_;
        if(speakerEcho) {
            pending_=0;
            historyCount_=0;
            changes_=bassRun_=0;
        } else {
            if(onset && !pending_) {
                pending_=tick_;peak_=level;voiced_=0;bassHits_=0;
            }
            if(pending_) {
                peak_=std::max(peak_,level);
                if(level>std::max(12.f,.15f*peak_)) {
                    if(energy[0]+energy[1]>.61f*level*blockSize) ++voiced_;
                    if(energy[0]>.47f*level*blockSize) ++bassHits_;
                }
                if(tick_-pending_==6) {
                    if(voiced_>=5 && (bassHits_>=4 || pitched_>=2 || active)) acceptOnset();
                    pending_=0;
                }
            }
        }
        listenForMelody(samples,level,speakerEcho);
        // A brief break in the percussion need not end a song. Only audio
        // with repeating structure earns this grace period. Room hiss,
        // playback bleed and a learned fan tone do not extend it.
        if(dancing_) {
            if(!active) {
                phase_=lastOnset_==tick_?6.f/period_:0.f;
                lastSupport_=tick_;
            } else {
                const float step=1.f/period_;
                const float nudge=std::clamp(correction_*.055f,-step*.28f,step*.28f);
                phase_+=step+nudge;
                correction_-=nudge;
                if(phase_>=2) phase_-=2;
            }
            phaseAt_=tick_;
            if(tick_-lastMusic_>420 || (tick_-lastMusic_>165 && tick_-lastSupport_>165)) {
                dancing_=false;
                historyCount_=0;
                changes_=toneWindows_=bassRun_=0;
                lastPitch_=0;
                correction_=0;
            }
        }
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
        return knock;
    }
    // 0..255 is one beat. Bit 8 changes the raised arm on alternate beats.
    int pose() const {
        if(!dancing_) return -1;
        // Keep phase continuous when a later beat refines the tempo.
        const auto elapsed=tick_-phaseAt_;
        if(!elapsed) return int(phase_*256)&511;
        return int((phase_+std::fmod(double(elapsed),double(period_)*2)/period_)*256)&511;
    }
private:
    friend struct RhythmLongRunTest;
    // Four-kHz mono is sufficient for this short pitch check. Look for a
    // repeating waveform over 20 ms, then require the note to persist across several frames.
    void listenForMelody(const int16_t* samples,float level,bool speakerEcho) {
        const int offset=(tick_&1)?0:40;
        for(int i=0;i<40;++i) {
            const auto* group=samples+i*4;
            tones_[offset+i]=(group[0]+group[1]+group[2]+group[3])*.25f;
        }
        if(speakerEcho || level<(dancing_?8:16)) {
            pitched_=0;
            toneWindows_=0;
            return;
        }
        // Use each complete 20 ms window. Six consistent pitches give
        // 120 ms of evidence for entry, three suffice during a performance.
        if(offset==0) return;
        float mean=0;
        for(float sample:tones_) mean+=sample;
        mean/=tones_.size();
        // Prefer a stable local maximum rather than the first weak
        // correlation. A fractional lag separates nearby high notes.
        float prev=0,prev2=0,quality=0,pitch=0;
        for(int lag=2;lag<=39;++lag) {
            float cross=0,power=1;
            for(int i=0;i<40;++i) {
                const float left=tones_[i]-mean,right=tones_[i+lag]-mean;
                cross+=left*right;
                power+=left*left+right*right;
            }
            const float similarity=2*cross/power;
            if(lag>=4 && prev>=similarity && prev>prev2 && prev>quality+.045f) {
                quality=prev;
                pitch=lag-1+.5f*(similarity-prev2)/(2*prev-prev2-similarity);
            }
            prev2=prev;prev=similarity;
        }
        const bool background=backgroundPitch_ && std::abs(pitch-backgroundPitch_)<backgroundPitch_*.065f
                              && level<=backgroundLevel_*1.5f;
        if(quality>.63f && !background) lastSupport_=tick_;
        if(quality<0.78f || background) {
            if(background && !dancing_) backgroundLevel_+=.04f*(level-backgroundLevel_);
            toneWindows_=0;
            pitched_=std::max(0,pitched_-1);
            return;
        }
        pitched_=std::min(pitched_+1,7);
        // A sung or played note stays near one pitch. Voiced speech tends
        // to glide and transient impacts rarely persist across windows.
        if(std::abs(pitch-candidatePitch_)>candidatePitch_*0.019f || !toneWindows_) {
            candidatePitch_=pitch;toneWindows_=1;
        } else {
            candidatePitch_+=.2f*(pitch-candidatePitch_);
            toneWindows_=std::min(toneWindows_+1,9);
        }
        if(toneWindows_<(dancing_?3:6)) return;
        pitch=candidatePitch_;
        if(!lastPitch_ || tick_-lastTone_>90) {
            lastPitch_=pitch;
            changes_=0;
            noteSince_=tick_;
        } else if(std::abs(pitch-lastPitch_)>lastPitch_*.049f) {
            lastPitch_=pitch;
            if(tick_-lastChange_>115) changes_=0;
            noteSince_=lastChange_=tick_;
            changes_=std::min(changes_+1,3);
            if(!dancing_ && changes_>=2) {
                dancing_=true;
                period_=50;
                lastBeat_=tick_;
            }
        }
        lastTone_=tick_;
        // A sustained pitch can bridge a soft passage, but cannot keep a
        // concert alive indefinitely after the last changing note.
        bool harmonic=false;
        if(dancing_ && tick_-noteSince_>=165 && pitch>5) {
            // Distinguish a sustained instrument from a new steady motor tone.
            // A Hann window limits leakage from the fundamental into harmonic 2.
            const float angle=12.5663706f/pitch;
            float x=1,y=0,c=std::cos(angle),s=std::sin(angle),wx=1,wy=0;
            float re=0,im=0,power=1;
            for(float sample:tones_) {
                const float v=(sample-mean)*(1-wx);
                re+=v*x;im+=v*y;power+=v*v;
                float tmp=x*c-y*s;y=y*c+x*s;x=tmp;
                tmp=wx*.9969173f-wy*.0784591f;wy=wy*.9969173f+wx*.0784591f;wx=tmp;
            }
            harmonic=re*re+im*im>power*.65f;
        }
        if(dancing_ && (tick_-noteSince_<165 || harmonic)) lastMusic_=tick_;
        if(!harmonic && tick_-noteSince_>=200) {
            backgroundPitch_=pitch;
            backgroundLevel_=level;
        }
    }
    void acceptOnset() {
        bassRun_=bassHits_>=4?(tick_-lastOnset_<=104?std::min(4,bassRun_+1):1):0;
        lastOnset_=tick_;
        // Once locked, intermediate eighth notes do not shift the downbeat.
        const auto since=tick_-lastBeat_;
        if(dancing_ && since<=period_*3) {
            const int beats=int(std::lround(since/period_));
            if(beats>=1 && beats<=2 && std::abs(since-beats*period_)<=period_*.16f) {
                period_+=.18f*(float(since)/beats-period_);
                lastBeat_=lastMusic_=tick_;
                correction_=std::round(phase_)+5.f/period_-phase_;
            }
        }
        if(!dancing_ || tick_-lastBeat_>2.3f*period_) {
            // Without clear bass or distinct notes, demand two extra beats
            // and tighter timing to reject conversational syllables.
            const bool strict=!dancing_ && bassRun_<3;
            // Prefer intervals around a walking tempo when subdivisions fit too.
            float best=1e6f;
            for(size_t i=0;i<historyCount_;++i) {
                const auto interval=tick_-history_[i];
                if(interval<30 || interval>103) continue;
                float score=std::abs(float(interval)-51)*.08f;
                bool matched=true;
                for(int multiple=2;multiple<=(strict?5:3);++multiple) {
                    int error=1000;
                    for(size_t j=i+1;j<historyCount_;++j) {
                        const auto age=tick_-history_[j];
                        if(age>520) break;
                        error=std::min(error,std::abs(int(age)-int(multiple*interval)));
                    }
                    if(error>(strict?std::max(2.f,interval*.025f):std::max(3.f,interval*.115f))) {matched=false;break;}
                    score+=error;
                }
                if(matched && score<best) {best=score;period_=float(interval);}
            }
            if(best<1e6f) {
                if(dancing_) correction_=std::round(phase_)+5.f/period_-phase_;
                lastBeat_=lastMusic_=tick_;dancing_=true;
            }
        }
        std::move_backward(history_.begin(),history_.end()-1,history_.end());
        history_[0]=tick_;
        historyCount_=std::min(historyCount_+1,history_.size());
    }
    std::array<float,80> tones_{};
    uint64_t lastMusic_=0,lastTone_=0,lastChange_=0,noteSince_=0;
    float backgroundPitch_=0;
    float backgroundLevel_=0;
    float candidatePitch_=0,lastPitch_=0;
    int toneWindows_=0,changes_=0;
    uint64_t impulse_=0,lastKnock_=0;
    uint64_t tick_=0,lastOnset_=0,lastBeat_=0;
    unsigned quiet_=0;
    size_t historyCount_=0;
    std::array<uint64_t,16> history_{};
    float period_=50,dc_=0,bass_=0,mid_=0,novelty_=0;
    std::array<float,3> envelope_{},average_{};
    uint64_t pending_=0,lastSupport_=0,phaseAt_=0;
    int voiced_=0,bassHits_=0,pitched_=0,bassRun_=0;
    float phase_=0,correction_=0,peak_=0;
    bool dancing_=false;
};
}
