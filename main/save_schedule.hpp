// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace band {
struct SaveSchedule {
    static constexpr uint64_t normalInterval=15*60*1000;
    static constexpr uint64_t dirtyInterval=5*1000;
    static constexpr uint64_t retryInterval=30*1000;
    uint64_t lastSaved;
    uint64_t retryAt=0;

    bool due(uint64_t now,bool dirty,bool artChanged) const {
        return now>=retryAt && (now-lastSaved>=normalInterval ||
                               (dirty && (artChanged || now-lastSaved>=dirtyInterval)) ||
                               retryAt!=0);
    }
    void completed(uint64_t now,bool success) {
        if(success) {
            lastSaved=now;
            retryAt=0;
        } else retryAt=now+retryInterval;
    }
};
}
