// SPDX-License-Identifier: MIT
#include "hardware.hpp"
#include "ml307_network.hpp"
#include "network_backend.hpp"

namespace reef_board {
namespace {
class ModemNetwork final : public CellularNetwork {
    Ml307Network network_;
public:
    explicit ModemNetwork(const Modem& pins):network_(pins.tx,pins.rx,pins.dtr) {}
    bool connected() override { return network_.Connected() || network_.Start(); }
    bool synchronizeClock() override { return network_.SynchronizeClock(); }
    esp_transport_handle_t configureHttp(esp_http_client_config_t& config) override {
        config.transport=network_.CreateTlsTransport();
        return config.transport;
    }
};
}
std::unique_ptr<CellularNetwork> openCellular(const Modem& pins) {
    return std::make_unique<ModemNetwork>(pins);
}
}
