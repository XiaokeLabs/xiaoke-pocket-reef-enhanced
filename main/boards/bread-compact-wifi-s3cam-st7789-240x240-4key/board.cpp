// SPDX-License-Identifier: MIT
#include "game_board.hpp"
#include "square_viewport.hpp"

#include <algorithm>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace {
constexpr int kSide = SquareViewport::side, kRows = 8;
constexpr auto kBoot = GPIO_NUM_0, kUp = GPIO_NUM_3, kDown = GPIO_NUM_46, kBootAlias = GPIO_NUM_14;
esp_lcd_panel_handle_t panel = nullptr;
SemaphoreHandle_t transfer_done = nullptr;
uint16_t* wire_pixels = nullptr;
bool display_on = false;

bool transfer_finished(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void*) {
  BaseType_t wake = pdFALSE;
  xSemaphoreGiveFromISR(transfer_done, &wake);
  return wake == pdTRUE;
}
}

bool GameBoard::initialize() {
  gpio_config_t keys{};
  keys.pin_bit_mask = (UINT64_C(1) << kBoot) | (UINT64_C(1) << kUp) |
                      (UINT64_C(1) << kDown) | (UINT64_C(1) << kBootAlias);
  keys.mode = GPIO_MODE_INPUT;
  keys.pull_up_en = GPIO_PULLUP_ENABLE;
  if (gpio_config(&keys) != ESP_OK) return false;
  spi_bus_config_t bus{};
  bus.sclk_io_num = GPIO_NUM_19;
  bus.mosi_io_num = GPIO_NUM_20;
  bus.miso_io_num = bus.quadwp_io_num = bus.quadhd_io_num = -1;
  bus.max_transfer_sz = kSide * kRows * sizeof(uint16_t);
  if (spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
  transfer_done = xSemaphoreCreateBinary();
  wire_pixels = static_cast<uint16_t*>(heap_caps_malloc(kSide * kRows * sizeof(uint16_t), MALLOC_CAP_DMA));
  if (!transfer_done || !wire_pixels) return false;
  esp_lcd_panel_io_spi_config_t io_config{};
  io_config.cs_gpio_num = GPIO_NUM_45;
  io_config.dc_gpio_num = GPIO_NUM_47;
  io_config.pclk_hz = 20000000;
  io_config.lcd_cmd_bits = io_config.lcd_param_bits = 8;
  io_config.trans_queue_depth = 1;
  esp_lcd_panel_io_handle_t io = nullptr;
  if (esp_lcd_new_panel_io_spi(SPI3_HOST, &io_config, &io) != ESP_OK) return false;
  esp_lcd_panel_io_callbacks_t callbacks{};
  callbacks.on_color_trans_done = transfer_finished;
  if (esp_lcd_panel_io_register_event_callbacks(io, &callbacks, nullptr) != ESP_OK) return false;
  esp_lcd_panel_dev_config_t config{};
  config.reset_gpio_num = GPIO_NUM_21;
  config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
  config.bits_per_pixel = 16;
  // BLK is wired to 3V3 on the four-key board. Set the ST7789 luminance controls after reset.
  constexpr uint8_t maximum = 0xff, adaptive_off = 0, manual_without_dimming = 0x24;
  return esp_lcd_new_panel_st7789(io, &config, &panel) == ESP_OK &&
         esp_lcd_panel_reset(panel) == ESP_OK && esp_lcd_panel_init(panel) == ESP_OK &&
         esp_lcd_panel_invert_color(panel, true) == ESP_OK &&
         esp_lcd_panel_swap_xy(panel, false) == ESP_OK &&
         esp_lcd_panel_mirror(panel, true, true) == ESP_OK &&
         esp_lcd_panel_set_gap(panel, 0, 80) == ESP_OK &&
         esp_lcd_panel_io_tx_param(io, 0x55, &adaptive_off, 1) == ESP_OK &&
         esp_lcd_panel_io_tx_param(io, 0x51, &maximum, 1) == ESP_OK &&
         esp_lcd_panel_io_tx_param(io, 0x53, &manual_without_dimming, 1) == ESP_OK;
}

void GameBoard::present(const uint16_t* pixels, int x, int y, int width, int height, int stride) {
  if (!pixels || !SquareViewport::valid(x, y, width, height, stride)) return;
  const bool full = x == 0 && y == 0 && width == SquareViewport::source_width
                    && height == SquareViewport::source_height;
  const auto area = SquareViewport::region(x, y, width, height);
  const int output_width = area.right - area.left;
  for (int top = area.top; top < area.bottom; top += kRows) {
    const int rows = std::min(kRows, area.bottom - top);
    for (int row = 0; row < rows; ++row)
      for (int col = 0; col < output_width; ++col)
        wire_pixels[row * output_width + col] = __builtin_bswap16(
            SquareViewport::pixel(pixels, stride, x, y, area.left + col, top + row));
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, area.left, top, area.right, top + rows, wire_pixels));
    ESP_ERROR_CHECK(xSemaphoreTake(transfer_done, pdMS_TO_TICKS(1000)) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT);
  }
  if (full && !display_on) {
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));
    display_on = true;
  }
}

bool GameBoard::touches(GameTouch*, size_t, size_t& count) {
  count = 0;
  return true;
}

bool GameBoard::boot_down() const {
  return gpio_get_level(kBoot) == 0 || gpio_get_level(kBootAlias) == 0;
}

bool GameBoard::action_key_down(int action) const {
  if (action == 1) return gpio_get_level(kUp) == 0;
  if (action == 2) return gpio_get_level(kDown) == 0;
  return false;
}
