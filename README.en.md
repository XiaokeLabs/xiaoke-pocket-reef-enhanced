# Pocket Reef Enhanced · 赛博养鱼改进版

A standalone aquarium for native 240×240 screens. The 32-pixel sky shows local weather above the water. Feed fish, watch them grow, digest, lay eggs and hatch, clean their waste, and give them a ball, ring or rubber duck to push. Six tropical fish start in separate swimming lanes above branching fans, sponges, kelp, an anemone and a sandy shell bed. Play music nearby and a lanternfish sings into a microphone, a hermit crab drums with its claws, and a seahorse plays the recorder.

The firmware code is `xiaoke-reef-band`. It has board ports for 240×240 rectangular and round screens in the launcher catalog. The device interface is Simplified Chinese in a dark theme, rendered at 240×240 with native 13 px glyphs. Select the installation package for the exact board code reported by your device.

## Installation

Use the launcher store or select the board's installation package and `app.json` in the local installer to keep the launcher, other firmware and settings.

Standalone flashing erases the launcher, installed firmware and device settings. Confirm the board code and replace `PORT` with the actual serial port.

```sh
python -m esptool --port PORT write-flash --erase-all 0x0 xiaoke-reef-band.bin
```

[Four-key board wiring and USB port](main/boards/bread-compact-wifi-s3cam-st7789-240x240-4key/README.en.md)

## Controls and care

| Input | Aquarium and care menu |
| --- | --- |
| Touch | Tap Feed, Environment, Toy or Care. Tap a menu row to act and the bottom button to change pages. |
| Up, down and confirm | Up opens the environment, down changes the toy and confirm feeds. Hold up and down together for about 0.8 seconds to enter or leave Care. Use up and down to select and confirm to act. Hold either direction to adjust volume. |
| Confirm, down and back | Confirm feeds, down changes the toy and back opens or closes Care. Use down to select and confirm to act. |
| Single button | Tap to feed. Hold for about 0.8 seconds and release to open Care. In Care, tap to move and hold for about 0.8 seconds and release to act. |

Hold the board's launcher exit button for three seconds and release to save. Firmware installed through the launcher returns to it. A directly flashed board restarts the aquarium.

Fish need food, light, and a suitable temperature to grow. Two healthy, mature fish can lay eggs in a clean tank. An egg takes 75 suitable lit seconds to hatch, with a total capacity of eight fish and eggs. Persistent air temperature below 10°C or above 34°C drains health. Unknown temperature suspends thermal damage. The game pauses when powered off. Press feed to restock an empty tank. A private 24 KiB NVS partition holds checkpoints and configuration.

## Draw your own band

![Native 240×240 aquarium performance](docs/reef-band.png)

The public edition includes three original performers. To draw your own, edit `singer` (left), `drummer` (center) or `recorderPlayer` (right) in [performers.hpp](main/performers.hpp). Keep the function signatures and use the existing beat, bounce and side parameters to animate your drawings on the native 240×240 canvas. Rebuild and run the replay below. Open `preview/dance.png` and `preview/concert.gif` inside the board’s package directory to inspect the new poses. Use characters and artwork you created or have permission to redistribute when sharing your version.

## Weather, light and sound

The default location is Zhuhai. On the ReefBand setup page, search the offline list by city or district, select a result and save to apply it to the tank immediately. The page identifies a network supplied by the launcher and offers a separate action to change Wi-Fi. The launcher can share Wi-Fi credentials at installation. Cellular boards fetch the forecast through an active SIM and use the hotspot to select the location. Alternatively use the temporary on-device WPA2 hotspot `ReefBand` with the password displayed on the board and open `192.168.4.1`. The hotspot closes when leaving setup, after five minutes, or about twelve seconds after changing Wi-Fi. The device calls Open-Meteo directly every 30 minutes, retries failures after 90 seconds, and discards weather after 90 minutes. Offline play, the local show and sensing continue. The public free API is for noncommercial use. [Weather API](https://open-meteo.com/en/docs) · [Terms](https://open-meteo.com/en/terms)

On supported camera boards, the camera measures relative light locally at fixed exposure. Point it at a lit surface. The sampling task reports relative brightness and left/right light bias within the device. An optional BH1750 at 0x23 takes priority and reports lux. With neither sensor present the simulation uses day/night or the fallback lamp. An optional TMP117 at 0x48 supplies outdoor temperature when placed outdoors. See the [four-key board wiring](main/boards/bread-compact-wifi-s3cam-st7789-240x240-4key/README.en.md) for connecting these modules. Without a probe the simulation uses forecast air temperature. The firmware processes microphone samples at 16 kHz. A three-band onset detector looks for regularly spaced beats and drives the dancers locally. Changes in stable pitch can also trigger the show and carry it through passages without percussion. About 1.7 seconds after musical activity stops, the players leave. Audio samples are overwritten in memory. Regular tapping can trigger the dance, and very quiet music or passages without clear rhythm or pitch can go undetected.

Wind, gusts and wind direction shape the surface, drifting food and bubbles, bending kelp and moving the fish deeper. The camera can steer the light shafts toward a lamp. A sharp clap in a quiet room briefly scatters the fish. The speaker produces occasional wave, rain, thunder, feed and hatch sounds. The tank defaults to level 2 of 5. Level 0 and the care menu can mute it. The speaker stays silent during a show and resumes at the saved level afterwards.

## Build and replay

Activate the ESP-IDF 6.1.0 Python environment at the commit in `scripts/sdk-lock.json`. Set `BOARD` to the exact board code. Run `python scripts/build_board.py "$BOARD"`, then `python3 scripts/verify.py --board "$BOARD"` with Pillow and a C/C++17 compiler. Previews use the panel shape and input configuration embedded in the matching locally built firmware. Boards with optional touch also produce previews of the button-only layout. If you used a custom build directory, pass the same `--build-dir` to the verifier. With only the package available, the verifier checks its contents. FFmpeg enables the optional audiovisual preview. Pass `--forecast response.json` for a live-response parser check. Use the same `dist/<board>/xiaoke-reef-band.bin` for standalone flashing and the launcher local installer. The local acceptance suite renders native frames, verifies the packaged image and exercises reproduction, waste, thermal stress, light-source priority, weather and key timing.

When the companion launcher checkout is present, packaging also generates its local audit indexes from the board directories. Standalone builds use the board declarations included here.

See [main/boards](main/boards) for each board’s pins, hardware sources, build profile and verification status.

[中文说明](README.md) · [Attribution](THIRD_PARTY.md)
