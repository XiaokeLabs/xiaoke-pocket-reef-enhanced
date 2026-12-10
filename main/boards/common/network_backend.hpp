// SPDX-License-Identifier: MIT
#pragma once
#include "esp_http_client.h"
#include "esp_transport.h"
#include <memory>

namespace reef_board {
struct Modem;
class CellularNetwork {
public:
    virtual ~CellularNetwork()=default;
    virtual bool connected()=0;
    virtual bool synchronizeClock()=0;
    virtual esp_transport_handle_t configureHttp(esp_http_client_config_t&)=0;
};
std::unique_ptr<CellularNetwork> openCellular(const Modem&);
}
