// SPDX-License-Identifier: MIT
#pragma once
#include "driver/i2c_master.h"
#include "soc/soc_caps.h"
#include <array>
#include <mutex>

namespace base_i2c {
struct Entry {
    i2c_master_bus_handle_t handle=nullptr;
    int sda=-1,scl=-1;
    unsigned users=0;
};
inline std::mutex registryMutex;
inline std::array<Entry,SOC_HP_I2C_NUM> buses{};

// Touch, the codec and SCCB can share physical wires. Each caller releases its
// devices before returning its bus reference.
inline bool Acquire(int sda,int scl,int preferred,i2c_master_bus_handle_t& bus,int& port) {
    if(sda<0 || scl<0 || preferred<0 || preferred>=int(buses.size())) return false;
    std::lock_guard<std::mutex> guard(registryMutex);
    for(size_t i=0;i<buses.size();++i) {
        auto& entry=buses[i];
        if(entry.handle && entry.sda==sda && entry.scl==scl) {
            ++entry.users;bus=entry.handle;port=i;
            return true;
        }
    }
    for(size_t i=0;i<buses.size();++i) {
        const int candidate=(preferred+i)%buses.size();
        auto& entry=buses[candidate];
        if(entry.handle) continue;
        i2c_master_bus_config_t config{};
        config.i2c_port=candidate;
        config.sda_io_num=static_cast<gpio_num_t>(sda);
        config.scl_io_num=static_cast<gpio_num_t>(scl);
        config.clk_source=I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt=7;
        config.flags.enable_internal_pullup=true;
        if(i2c_new_master_bus(&config,&bus)!=ESP_OK) continue;
        entry={bus,sda,scl,1};port=candidate;
        return true;
    }
    return false;
}

inline void Release(i2c_master_bus_handle_t bus) {
    if(!bus) return;
    std::lock_guard<std::mutex> guard(registryMutex);
    for(auto& entry:buses) {
        if(entry.handle!=bus || !entry.users) continue;
        if(--entry.users==0 && i2c_del_master_bus(bus)==ESP_OK) entry={};
        return;
    }
}
}
