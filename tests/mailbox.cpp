// SPDX-License-Identifier: MIT
// Deterministic schedules for the LCD / HTTP handoff. The read and write
// transactions and pollPlay below are extracted from the device sources.
#include "play.hpp"
#include <cassert>
#include <cstdio>
#include <string>

namespace band {
struct StaticSemaphore_t { bool ready=false; };
using SemaphoreHandle_t=StaticSemaphore_t*;
constexpr int pdTRUE=1;
static int pdMS_TO_TICKS(int n) {return n;}
static int64_t esp_timer_get_time() {static int64_t now=0;return ++now;}
static void xSemaphoreGive(SemaphoreHandle_t s) {assert(!s->ready);s->ready=true;}
enum class Schedule { Answer, Timeout, AnswerDuringTimeout };
static Schedule schedule;
static Tank tank;
static UI ui;
static NetworkView net;
static Climate climate;
static SoundLog sounds;
static Live live{ui,net,climate,sounds,0,-1,[](int){return true;}};
static unsigned picked=0,saves=0;

static bool xSemaphoreTake(SemaphoreHandle_t s,int ticks) {
    if(ticks && !s->ready && schedule!=Schedule::Timeout) {
        ++picked;
        saves+=pollPlay(tank,live);
        // The HTTP task has already timed out, but the LCD task won
        // the mutex before the pending flag could be cancelled.
        if(schedule==Schedule::AnswerDuringTimeout) return false;
    }
    const bool done=s->ready;
    s->ready=false;
    return done;
}
#include "mailbox.inc"

static void run() {
    box.complete=&box.storage;
    assert(!pollPlay(tank,live));
    for(int i=0;i<1000;++i) {
        const auto prior=saves;
        schedule=Schedule::AnswerDuringTimeout;
        assert(request("lamp,1","")=="ok" && box.complete->ready && tank.state.lamp==1);
        const auto done=picked;
        assert(saves==prior+1);
        schedule=Schedule::Timeout;
        assert(request("lamp,2","")=="busy");
        assert(!box.pending && !box.complete->ready && !pollPlay(tank,live));
        assert(picked==done && tank.state.lamp==1 && saves==prior+1);
        schedule=Schedule::Answer;
        assert(request("lamp,2","")=="ok" && tank.state.lamp==2 && saves==prior+2);
        const auto first=request("","0");
        auto key=first.rfind(",\"basis\":\"");
        assert(key!=std::string::npos && first.find("\"details\":{")!=std::string::npos);
        const auto next=request("",first.substr(key+10,16));
        assert(next.find("\"details\":{")==std::string::npos);
        const auto legacy=request("","");
        assert(legacy.find("\"basis\":")==std::string::npos && legacy.find("\"diary\":[")!=std::string::npos);
        assert(!box.pending && !box.complete->ready && picked==done+4 && saves==prior+2);
    }
    std::puts("PASS 6000 mailbox transactions, late completions, timeout, retry, delta and legacy clients");
}
}
int main(){band::run();}
