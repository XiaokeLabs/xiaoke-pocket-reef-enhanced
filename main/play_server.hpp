// SPDX-License-Identifier: MIT
#pragma once
#include "environment.hpp"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "lwip/sockets.h"

namespace band {
struct PlayServer {
    httpd_handle_t handle=nullptr;
    struct ifreq interface{};
    esp_netif_ip_info_t ip{};
    Invitation invitation{};
    unsigned failures=0;
    int64_t retryAt=0;
    bool start(esp_netif_t* station,const esp_netif_ip_info_t& address);
    void stop();
};
}
