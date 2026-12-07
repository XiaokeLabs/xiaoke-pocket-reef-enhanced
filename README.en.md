# Pocket Reef Enhanced · 赛博养鱼改进版

A standalone aquarium for the four-key ESP32-S3 ST7789 board. The 32-pixel sky shows local weather above the water. Feed fish, watch them grow, digest, lay eggs and hatch, clean their waste, and give them a ball, ring or rubber duck to push. Six tropical fish start in separate swimming lanes above branching fans, sponges, kelp, an anemone and a sandy shell bed. Play music nearby and a lanternfish sings into a microphone, a hermit crab drums with its claws, and a seahorse plays the recorder.

The first build targets `bread-compact-wifi-s3cam-st7789-240x240-4key` (16 MiB, octal PSRAM), with a native 240×240 framebuffer, 13 px Chinese glyphs and maximum board backlight. The app code is `xiaoke-reef-band`.

## Firmware editions and installation

The **Hub 1.0.7 BIN** is the community edition with SpongeBob, Patrick and Squidward as its performers. The **public community source** builds the original lanternfish, hermit crab and seahorse. Both editions use the same aquarium, Wi-Fi setup and weather location picker. [Hub app](https://xiaoke.click/community/apps/1/xiaoke-reef-band/) · [Community source](https://github.com/XiaokeLabs/xiaoke-pocket-reef-enhanced)

**To keep XiaoKe Core and other installed apps, install the aquarium from the Core app store or use the Core local installer with the matching BIN and install manifest.** Direct flashing overwrites the bootloader, partition table and Core firmware. It clears NVS within the image range, including Core Wi-Fi settings. Existing apps and saves will no longer be accessible through the original Core installation.

### Flash directly to a four-key board

1. Confirm the board code is `bread-compact-wifi-s3cam-st7789-240x240-4key` (ESP32-S3 N16R8, 240×240 ST7789). Download the 1.0.7 App BIN for that board from the Hub, or build the community edition and use `dist/bread-compact-wifi-s3cam-st7789-240x240-4key/xiaoke-reef-band.bin`. Both are merged images containing the bootloader, partition table and aquarium application.
2. Connect a USB data cable to the board's **TTL** USB-C port. Activate the ESP-IDF Python environment and open a terminal in the BIN directory. Replace `PORT` with your serial port (for example, `COM5` or `/dev/cu.usbserial-XXXX`) and use the actual downloaded filename.
3. **Write the entire BIN at `0x0`.** The application starts at `0x10000` inside that image. In a graphical flasher, add one BIN and set its start address to `0x0`.

   ```sh
   python -m esptool --chip esp32s3 --port PORT write-flash 0x0 xiaoke-reef-band.bin
   ```

4. Release the buttons after writing. If the board stays in download mode, tap **RST**. It boots directly into the aquarium and can run offline.

### Set up Wi-Fi and local weather after flashing

1. Hold Up and Down together for about 0.8 seconds. Choose **手机配网** (phone setup), press Center to enter, then press Center again to start the hotspot.
2. Join **ReefBand** on a phone or computer with the temporary password shown on the aquarium screen. Stay connected and open **`http://192.168.4.1/`**.
3. Enter the name and password of your **2.4 GHz Wi-Fi** network and select **保存 Wi-Fi**. If a network is already configured, select **更换 Wi-Fi** to edit it. The aquarium keeps running while it attempts to connect. Its setup hotspot closes about 12 seconds after saving Wi-Fi.
4. Under **天气地点**, search for a city or district, select a result and choose **保存地点**. You can save the location before saving Wi-Fi, or reopen the hotspot from the menu later.

## Four-key breadboard wiring

Use the GOOUUU ESP32-S3-CAM N16R8 (16 MiB flash, 8 MiB octal PSRAM) with its OV2640 and a non-touch 240×240 SPI ST7789. Disconnect power before wiring. Power the display, microphone and amplifier from 3V3 and use a common ground.

| Module | Pins on the ESP32-S3 board |
| --- | --- |
| ST7789 | SCL/SCK → GPIO19, SDA/MOSI → GPIO20, RES → GPIO21, DC → GPIO47, CS → GPIO45, BLK → 3V3 |
| Buttons | Normally open switches from GPIO3 (up), GPIO14 (center) and GPIO46 (down) to GND. The onboard BOOT button (GPIO0) also acts as center. RST resets the chip. |
| INMP441 microphone | SCK → GPIO2, WS → GPIO1, SD → GPIO42, L/R → GND |
| MAX98357A amplifier | BCLK → GPIO2, LRC → GPIO1, DIN → GPIO41, SD/SD_MODE → 3V3, GAIN → GND. Connect the speaker across SPK+ and SPK−. |
| OV2640 ribbon connector | SIOD/SIOC → GPIO4/5, VSYNC/HREF → GPIO6/7, XCLK/PCLK → GPIO15/13, D0–D7 → GPIO11/9/8/10/12/18/17/16 |
| Onboard TF slot | CMD/CLK/DAT0 occupy GPIO38/39/40. The game saves to flash and runs without a card. |

For serial installation of Core or startup logs, use the USB-C port marked **TTL**. The OTG port shares GPIO19/20 with the screen. Release BOOT for normal startup. In Core, check the exact board code above and use the local installer for the merged App BIN. If only the backlight lights up, power down and check continuity from SDA to GPIO20 and SCL to GPIO19. Full hardware verification for this app build is pending.

## Controls and care

The enhanced edition uses a prism palette with saturated tropical fish, small bright rim highlights and dark water. The original edition is the separate `xiaoke-pocket-reef` application.

Up opens the environment view, center feeds the fish and down switches toys. Hold up or down to raise or lower the tank volume. Hold both together for 0.8 seconds to enter or leave the care menu. Up and down select a row, center acts. Hold center for three seconds, then release to save. A Core installation returns to Core, and a directly flashed board restarts the aquarium. Use the care menu to clean waste, change city or fallback lighting, see the sensor readings, or open phone setup.

Fish need food, light, and a suitable temperature to grow. Two healthy, mature fish can lay eggs in a clean tank. An egg takes 75 suitable lit seconds to hatch, with a total capacity of eight fish and eggs. Persistent air temperature below 10°C or above 34°C drains health. Unknown temperature suspends thermal damage. The game pauses when powered off. Press feed to restock an empty tank. A private 24 KiB NVS partition holds checkpoints and configuration.

## Draw your own band

![Native 240×240 aquarium performance](docs/reef-band.png)

The public edition includes three original performers. To draw your own, edit `singer` (left), `drummer` (center) or `recorderPlayer` (right) in [performers.hpp](main/performers.hpp). Keep the function signatures and use the existing beat, bounce and side parameters to animate your drawings on the native 240×240 canvas. Rebuild and run the replay below. Open `preview/dance.png` and `preview/concert.gif` inside the board’s package directory to inspect the new poses. Use characters and artwork you created or have permission to redistribute when sharing your version.

## Weather, light and sound

The default location is Zhuhai. On the ReefBand setup page, search the offline list by city or district, select a result and save to apply it to the tank immediately. The page identifies a network supplied by Core and offers a separate action to change Wi-Fi. Core can provision Wi-Fi credentials at installation with consent. Alternatively use the temporary on-device WPA2 hotspot `ReefBand` with the password displayed on the board and open `192.168.4.1`. The hotspot closes when leaving setup, after five minutes, or about twelve seconds after changing Wi-Fi. The device calls Open-Meteo directly every 30 minutes, retries failures after 90 seconds, and discards weather after 90 minutes. Offline play, the local show and sensing continue. The public free API is for noncommercial use. [Weather API](https://open-meteo.com/en/docs) · [Terms](https://open-meteo.com/en/terms)

The board’s OV2640 measures relative light locally at fixed exposure. Point it at a lit surface. The sampling task reports relative brightness and left/right light bias within the device. An optional BH1750 at 0x23 takes priority and reports lux. With neither sensor present the simulation uses day/night or the fallback lamp. An optional TMP117 at 0x48 supplies outdoor temperature when placed outdoors. Fit 3.3 V modules on the same 3.3 V I²C bus, SDA GPIO4, SCL GPIO5 and common ground, with pull-ups to 3.3 V. An exposed camera control bus or suitable breakout is needed. Without a probe the simulation uses forecast air temperature. The board reads the left channel of its INMP441 at 16 kHz. A three-band onset detector looks for regularly spaced beats and drives the dancers locally. Changes in stable pitch can also trigger the show and carry it through passages without percussion. About 1.7 seconds after musical activity stops, the players leave. Audio samples are overwritten in memory. Regular tapping can trigger the dance, and very quiet music or passages without clear rhythm or pitch can go undetected.

Wind, gusts and wind direction shape the surface, drifting food and bubbles, bending kelp and moving the fish deeper. The camera can steer the light shafts toward a lamp. A sharp clap in a quiet room briefly scatters the fish. The speaker produces occasional wave, rain, thunder, feed and hatch sounds. The tank defaults to level 2 of 5 (40% of the previous amplitude). Level 0 and the care menu can mute it. The speaker stays silent during a show and resumes at the saved level afterwards.

## Build and replay

Activate the ESP-IDF 6.1.0 Python environment at the commit in `scripts/sdk-lock.json`. Run `python scripts/build_board.py bread-compact-wifi-s3cam-st7789-240x240-4key`, then `python3 scripts/verify.py` with Pillow and a C/C++17 compiler. FFmpeg enables the optional audiovisual preview. Pass `--forecast response.json` for a live-response parser check. Use the merged application BIN under `dist/<board>/` with the Core local installer. The local acceptance suite renders native frames, verifies the packaged image and exercises reproduction, waste, thermal stress, light-source priority, weather and key timing.

[中文说明](README.md) · [Attribution](THIRD_PARTY.md)
