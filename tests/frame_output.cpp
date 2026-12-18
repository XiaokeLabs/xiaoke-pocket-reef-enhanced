// SPDX-License-Identifier: MIT
// Exercise the device mailbox with real host threads and a deliberately slow panel.
#include <algorithm>
#include <cassert>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <mutex>
#include <thread>

struct Stop {};
struct Gate {
    std::mutex mu;
    std::condition_variable changed;
    bool ready=false,stop=false;
    void signal(bool quit=false) {
        std::lock_guard<std::mutex> lock(mu);
        assert(!ready);
        ready=true;stop=quit;
        changed.notify_one();
    }
    void take() {
        std::unique_lock<std::mutex> lock(mu);
        changed.wait(lock,[this]{return ready;});
        if(stop) throw Stop{};
        ready=false;
    }
};
static Gate entered,release;
struct GameBoard {
    static constexpr int width=240,height=240;
    unsigned calls=0,windows=0;
    bool recoveryTest=false;
    bool presentWindow(const uint16_t* p,int x,int y,int cols,int rows) {
        assert(recoveryTest && x==224 && y==232 && cols==16 && rows==8 && p[7*width+239]==77);
        return ++windows!=1;
    }
    bool presentRows(const uint16_t* pixels,int top,int rows) {
        assert(top==0 && rows==height);
        ++calls;
        if(recoveryTest) return true;
        entered.signal();
        release.take();
        for(int i=0;i<width*height;++i) assert(pixels[i]==calls);
        return calls%17!=0;
    }
};
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
using StaticSemaphore_t=Gate;
using SemaphoreHandle_t=Gate*;
using TaskHandle_t=std::thread*;
static std::thread worker;
static bool failTask=true,failAlloc=false;
static size_t freeBytes=0;
static uint16_t* allocation=nullptr;
constexpr int pdPASS=1,pdTRUE=1,portMAX_DELAY=-1;
constexpr int MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2,MALLOC_CAP_INTERNAL=4;
static auto heap_caps_get_free_size(int) {return freeBytes;}
static void* heap_caps_malloc(size_t n,int) {
    assert(!allocation);
    return allocation=failAlloc?nullptr:static_cast<uint16_t*>(std::malloc(n));
}
static void heap_caps_free(void* ptr) {
    assert(ptr==allocation);
    std::free(ptr);allocation=nullptr;
}
static int xPortGetCoreID() {return 0;}
static int xTaskCreatePinnedToCore(void (*entry)(void*),const char*,int,void* p,int,TaskHandle_t* handle,int) {
    if(failTask) return 0;
    worker=std::thread([=]{try{entry(p);}catch(Stop&){}});
    *handle=&worker;return pdPASS;
}
static Gate* wake=nullptr;
static Gate* xSemaphoreCreateBinaryStatic(Gate* gate) {if(!wake) wake=gate;return gate;}
static unsigned submitted=0;
static void xSemaphoreGive(Gate* gate) {
    if(gate==wake) ++submitted;
    gate->signal();
}
static int xSemaphoreTake(Gate* gate,int) {gate->take();return pdTRUE;}
static int uxTaskGetStackHighWaterMark(TaskHandle_t) {return 900;}
static int64_t esp_timer_get_time() {static int64_t t=0;return t+=1000;}
#endif
#include "frame_output.hpp"
#include "frame_worker.hpp"

// Drawing both regions by hand proves parity but cannot detect a dispatch
// regression that silently forces all menus back onto one core.
static void dispatch() {
    using namespace band;
    FrameWorker renderer;
    renderer.start(40);
    assert(!renderer.stack());
    renderer.start(reef::H);
    static std::array<Color,reef::W*reef::H> pixels,reference;
    Tank tank;Climate climate;UI ui;NetworkView network;
    ui.controls=controlMode(3);
    std::strcpy(network.play.address,"192.0.2.20:8080");
    std::strcpy(network.play.pin,"012345");
    assert(network.play.encode());
    unsigned expected=0;
    for(auto page:{Page::Tank,Page::Menu,Page::Play,Page::Climate,
                   Page::Setup,Page::Prism,Page::Habitat,Page::Tank}) {
        ui.page=page;
        FrameScene scene{pixels.data(),tank,climate,network,ui,-1};
        scene.prepare();
        renderer.render(scene,0,reef::H);
        ++expected;
        frame(reference.data(),tank,climate,network,ui,-1);
        assert(reference==pixels);
        renderer.render(scene,73,40);
        assert(std::equal(pixels.begin(),pixels.begin()+40*reef::W,reference.begin()+73*reef::W));
    }
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    assert(renderer.stack() && submitted==expected);
    wake->signal(true);
    worker.join();
#else
    assert(!renderer.stack() && expected==8);
#endif
    std::puts("PASS worker dispatch and strip fallback on every page");
}

int main() {
    using namespace band;
    GameBoard board;
    static uint16_t first[GameBoard::width*GameBoard::height];
    auto* pixels=first;
    FrameOutput out;
    out.start(board,40);
    assert(!out.submit(pixels,1,1));
    out.start(board,240);
    assert(!out.submit(pixels,1,1) && pixels==first && !out.stack());
    out.drain([](auto){assert(false);});
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    freeBytes=1024*1024;
    failAlloc=true;out.start(board,240);
    assert(!out.submit(pixels,1,1) && !allocation);
    failAlloc=false;out.start(board,240);
    assert(!out.submit(pixels,1,1) && !allocation);
    failTask=false;out.start(board,240);
    assert(out.stack()==900);
    unsigned count=0,errors=0;
    for(unsigned i=1;i<=1024;++i) {
        std::fill_n(pixels,240*240,i);
        auto* prior=pixels;
        FrameTrace trace{ForecastActivity::sample(),0,i,2*i,3*i,4*i};
        assert(out.submit(pixels,i,3*i,trace));
        assert(prior!=pixels);
        entered.take();
        assert(!out.submit(pixels,i,5) && prior!=pixels);
        std::fill_n(pixels,240*240,0xffff);
        if(i%2) {ForecastActivity fetch;}
        release.signal();
        out.drain([&](auto f) {
            assert(f.trace.inputMs==i && f.trace.webMs==2*i && f.trace.simulationMs==3*i && f.trace.saveMs==4*i);
            assert(ForecastActivity::overlaps(f.trace.weatherStart,f.trace.weatherEnd)==bool(i%2));
            assert(f.begin==i && f.end==4*i && f.drawUs==3*i+1000 && f.sendUs==1000);
            assert(f.ok==bool(i%17));
            ++count;errors+=!f.ok;
        });
        out.drain([](auto){assert(false);});
    }
    assert(count==1024 && errors==60 && pixels==first);
    board.recoveryTest=true;
    auto present=[&](bool expected,bool unchanged=false) {
        FrameTrace trace;
        trace.view=FrameTrace::Play;
        assert(out.submit(pixels,1,0,trace));
        trace.view=FrameTrace::Tank;
        out.drain([&](auto report){
            assert(report.ok==expected && report.trace.unchanged==unchanged);
            assert(report.trace.view==FrameTrace::Play);
        });
    };
    out.invalidate();
    std::fill_n(pixels,240*240,0);present(true);
    std::fill_n(pixels,240*240,0);present(true,true);
    assert(board.calls==1025 && !board.windows);
    pixels[240*240-1]=77;present(false);
    pixels[240*240-1]=77;present(true);
    assert(board.calls==1026 && board.windows==1);
    out.invalidate();present(true);
    assert(board.calls==1027);
    wake->signal(true);
    worker.join();
    heap_caps_free(allocation);
    wake=nullptr;submitted=0;
    std::puts("PASS 1024 double-buffer transfers, 60 failures, no early reuse or double count");
#else
    std::puts("PASS single-core synchronous fallback");
#endif
    dispatch();
}
