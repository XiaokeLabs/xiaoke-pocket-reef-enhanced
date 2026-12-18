#pragma once
#include <cstdint>
namespace band {
enum class Press { None, Short, Long };
struct Key {
    static constexpr uint32_t debounceMs=10;
    bool raw=false, stable=false, held=false;
    uint32_t changed=0, start=0, pressedAt=0;
    Press sample(bool down,uint32_t now,uint32_t hold) {
        if (down!=raw) { raw=down; changed=now; }
        if (down!=stable && now-changed>=debounceMs) {
            stable=down;
            if (down) { pressedAt=changed; start=now; held=false; }
            // Compare the two debounced edges, excluding release debounce.
            // A release can arrive before the first scheduled long-press tick.
            else if (!held) return changed-pressedAt>=hold?Press::Long:Press::Short;
        }
        if (stable && down && !held && now-start>=hold) { held=true; return Press::Long; }
        return Press::None;
    }
};

// Consume both releases after a chord, even if the fingers lift at different times.
enum class TankKey { None, Environment, Toy, Louder, Quieter, Menu };
class TankKeys {
public:
    TankKey sample(bool up,bool down,Press higher,Press lower,uint32_t now) {
        if(up && down && !chord_ && !adjusting_) {
            chord_=true;opened_=false;bothAt_=now;
        }
        if(chord_) {
            if(up && down && !opened_ && now-bothAt_>=800) {
                opened_=true;
                return TankKey::Menu;
            }
            if(!up || !down) bothAt_=now;
            if(!up && !down) chord_=false;
            return TankKey::None;
        }
        if(adjusting_) {
            // An overlapping tap belongs to this volume gesture too.
            if(!up && !down) adjusting_=false;
            else if(up!=down && now-repeatAt_>=450) {
                repeatAt_=now;
                return up?TankKey::Louder:TankKey::Quieter;
            }
            return TankKey::None;
        }
        if(higher==Press::Long || lower==Press::Long) {
            adjusting_=up || down;repeatAt_=now;
            return higher==Press::Long?TankKey::Louder:TankKey::Quieter;
        }
        if(higher==Press::Short) return TankKey::Environment;
        if(lower==Press::Short) return TankKey::Toy;
        return TankKey::None;
    }
private:
    bool chord_=false,opened_=false,adjusting_=false;
    uint32_t bothAt_=0,repeatAt_=0;
};
}
