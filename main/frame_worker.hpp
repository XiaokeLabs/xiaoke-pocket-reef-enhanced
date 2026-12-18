// SPDX-License-Identifier: MIT
#pragma once
#include "frame_scene.hpp"
#include "frame_stats.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

namespace band {
class FrameWorker {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    StaticSemaphore_t startBuffer{},endBuffer{};
    SemaphoreHandle_t ready=nullptr,done=nullptr;
    TaskHandle_t worker=nullptr;
    const FrameScene* next=nullptr;
    static void loop(void* arg) {
        auto& self=*static_cast<FrameWorker*>(arg);
        for(;;) {
            if(xSemaphoreTake(self.ready,portMAX_DELAY)!=pdTRUE) continue;
            const auto& scene=*self.next;
            const int split=scene.split();
            scene.draw(split,reef::H-split);
            xSemaphoreGive(self.done);
        }
    }
#endif
public:
    void start(int rows) {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        if(rows!=reef::H || worker) return;
        ready=xSemaphoreCreateBinaryStatic(&startBuffer);
        done=xSemaphoreCreateBinaryStatic(&endBuffer);
        // App lifetime. On allocation failure stay with the serial renderer.
        if(xTaskCreatePinnedToCore(loop,"reef-draw",6144,this,framePriority,&worker,
                                  xPortGetCoreID()==0?1:0)!=pdPASS) worker=nullptr;
#else
        (void)rows;
#endif
    }
    void render(const FrameScene& scene,int top,int count) {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        if(worker && count==reef::H) {
            next=&scene;
            xSemaphoreGive(ready);
            scene.draw(0,scene.split());
            while(xSemaphoreTake(done,portMAX_DELAY)!=pdTRUE) {}
            return;
        }
#endif
        // A strip has a buffer of its own, not a pointer into a full canvas.
        frame(scene.pixels,scene.tank,scene.climate,scene.network,scene.ui,scene.pose,top,count,scene.cache);
    }
    unsigned stack() const {
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
        if(worker) return unsigned(uxTaskGetStackHighWaterMark(worker));
#endif
        return 0;
    }
};
}
