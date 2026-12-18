# XiaoKe four-key 240×240 board

Board code `bread-compact-wifi-s3cam-st7789-240x240-4key`.

Use the GOOUUU ESP32-S3-CAM N16R8 (16 MiB flash, 8 MiB octal PSRAM) with its OV2640 and a non-touch 240×240 SPI ST7789. Disconnect power before wiring. Power the display, microphone and amplifier from 3V3 and use a common ground.

| Module | Pins on the ESP32-S3 board |
| --- | --- |
| ST7789 | SCL/SCK → GPIO19, SDA/MOSI → GPIO20, RES → GPIO21, DC → GPIO47, CS → GPIO45, BLK → 3V3 |
| Buttons | Normally open switches from GPIO3 (up), GPIO14 (center) and GPIO46 (down) to GND. The onboard BOOT button (GPIO0) also acts as center. RST resets the chip. |
| INMP441 microphone | SCK → GPIO2, WS → GPIO1, SD → GPIO42, L/R → GND |
| MAX98357A amplifier | BCLK → GPIO2, LRC → GPIO1, DIN → GPIO41, SD/SD_MODE → 3V3, GAIN → GND. Connect the speaker across SPK+ and SPK−. |
| OV2640 ribbon connector | SIOD/SIOC → GPIO4/5, VSYNC/HREF → GPIO6/7, XCLK/PCLK → GPIO15/13, D0–D7 → GPIO11/9/8/10/12/18/17/16 |
| Onboard TF slot | CMD/CLK/DAT0 occupy GPIO38/39/40. The game saves to flash and runs without a card. |

For serial installation of the launcher or startup logs, use the USB-C port marked **TTL**. The OTG port shares GPIO19/20 with the screen. Release BOOT for normal startup. In the launcher, check the exact board code above and use the local installer for the firmware installation package. If only the backlight lights up, power down and check continuity from SDA to GPIO20 and SCL to GPIO19.

Connect optional BH1750 and TMP117 modules to GPIO4 (SDA) and GPIO5 (SCL), with a common ground, 3.3 V power and pull-ups to 3.3 V. Tie BH1750 ADDR and TMP117 ADD0 to ground.

In the tank, tap Center to feed or hold Up and Down together for about 0.8 seconds to open Care. In lists, press a direction to move or hold to scroll. Tap Center to confirm or double-click to go back one level. Onboard BOOT and the external Center button work alike. Use the same button for both taps. Hold either for at least three seconds and release to restart the device.

[Firmware installation and controls](../../../README.en.md)
