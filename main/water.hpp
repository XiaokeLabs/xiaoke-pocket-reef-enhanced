#pragma once
#include <algorithm>
#include <cmath>

namespace band {
struct Wind {
    float speed=-1, gust=-1; // metres per second, negative if unavailable
    int from=-1;            // meteorological bearing, clockwise from north
};

// Screen right is east in this side view. Strength controls vertical motion
// even for a northerly wind whose horizontal projection is zero.
struct Water {
    float drop=0, strength=0, drift=0, phase=0, heave=0,surfaceDrop=0;
    void advance(const Wind& wind,float t,float dt) {
        const float speed=std::max(0.f,wind.speed);
        const float gust=wind.speed<0?0.f:std::max(0.f,wind.gust-speed);
        const float pulse=.5f+.5f*std::sin(t*.71f+std::sin(t*.31f));
        const float target=std::clamp((speed+gust*pulse*pulse)/17.f,0.f,1.f);
        const float east=wind.from<0?0.f:-std::sin(wind.from*.017453293f);
        // Care updates the target in whole seconds; the visible surface follows it between ticks.
        surfaceDrop+=std::clamp((drop-surfaceDrop)*dt/(dt+.18f),-18.f*dt,18.f*dt);
        const float blend=1-std::exp(-dt*.85f);
        strength+=(target-strength)*blend;
        drift+=(target*east-drift)*blend;
        phase=std::fmod(phase+dt*(drift*5.f),6.2831853f);
        heave=std::fmod(heave+dt*(.85f+2.1f*strength),6.2831853f);
    }
    float surface(int x) const {
        const float angle=x*(.058f+.047f*strength)-phase;
        const float swell=std::sin(angle+.48f*std::sin(heave));
        const float chop=std::sin(2*angle+heave);
        return 32.f+surfaceDrop+(.65f+4.8f*strength)*swell+1.7f*strength*chop;
    }
};
}
