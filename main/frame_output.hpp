// SPDX-License-Identifier: MIT
#pragma once
#include <utility>
#include "game_board.hpp"
#include "frame_delta.hpp"
#include "frame_stats.hpp"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

namespace band {
// One outstanding transfer at most. The LCD task never reads the tank or UI.
// Only the main loop can exchange the buffers and account for a finished frame.
class FrameOutput {
public:
    struct Result {
        uint64_t begin=0,end=0,drawUs=0,sendUs=0;
        bool ok=false;
        FrameTrace trace{};
    };
private:
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    GameBoard* board=nullptr;
    uint16_t* other=nullptr;
    TaskHandle_t task=nullptr;
    StaticSemaphore_t wakeStorage{},doneStorage{};
    SemaphoreHandle_t wake=nullptr,done=nullptr;
    Result report{};
    FrameDelta<GameBoard::width,GameBoard::height> delta;
    bool busy=false,known=false;
    static void loop(void* arg) {
        auto& out=*static_cast<FrameOutput*>(arg);
        for(;;) {
            if(xSemaphoreTake(out.wake,portMAX_DELAY)!=pdTRUE) continue;
            const auto start=esp_timer_get_time();
            out.report.ok=out.delta.send(*out.board,out.other);
            const auto end=esp_timer_get_time();
            out.report.sendUs=end-start;
            out.report.end=end/1000;
            out.report.trace.weatherEnd=ForecastActivity::sample();
            xSemaphoreGive(out.done);
        }
    }
#endif
public:
    void start(GameBoard& screen,int rows) {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        if(rows!=GameBoard::height || task) return;
        constexpr auto bytes=GameBoard::width*GameBoard::height*sizeof(uint16_t);
        // Leave room for network clients and saves. A strip or a low-memory
        // device can always use the synchronous path with its original buffer.
        constexpr auto caps=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
        if(heap_caps_get_free_size(caps)<2*bytes ||
           heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<32768) return;
        other=static_cast<uint16_t*>(heap_caps_malloc(bytes,caps));
        if(!other) return;
        board=&screen;
        wake=xSemaphoreCreateBinaryStatic(&wakeStorage);
        done=xSemaphoreCreateBinaryStatic(&doneStorage);
        if(xTaskCreatePinnedToCore(loop,"reef-lcd",4096,this,2,&task,xPortGetCoreID())!=pdPASS) {
            heap_caps_free(other);
            other=nullptr;
            task=nullptr;
        }
#else
        (void)screen;(void)rows;
#endif
    }
    // A synchronous screen update (first frame, recovery) breaks the association
    // between the last exchanged buffer and what is on the panel.
    void invalidate() {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        known=false;
#endif
    }
    bool submit(uint16_t*& pixels,uint64_t begin,uint64_t drawUs,FrameTrace trace={}) {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        if(!task || busy) return false;
        report={begin,0,drawUs,0,false,trace};
        const auto start=esp_timer_get_time();
        delta.compare(pixels,known?other:nullptr);
        report.trace.unchanged=delta.pixels==0;
        report.drawUs+=esp_timer_get_time()-start;
        std::swap(pixels,other);
        busy=true;
        xSemaphoreGive(wake);
        return true;
#else
        (void)pixels;(void)begin;(void)drawUs;(void)trace;
        return false;
#endif
    }
    template<class Record> void drain(Record record) {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        if(!busy) return;
        while(xSemaphoreTake(done,portMAX_DELAY)!=pdTRUE) {}
        busy=false;
        known=report.ok;
        record(report);
#else
        (void)record;
#endif
    }
    unsigned stack() const {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        if(task) return unsigned(uxTaskGetStackHighWaterMark(task));
#endif
        return 0;
    }
};
}
