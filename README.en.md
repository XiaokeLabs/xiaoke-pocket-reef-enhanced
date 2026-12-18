# Pocket Reef Enhanced · 赛博养鱼改进版

A standalone aquarium for native 240×240 screens. The 32-pixel sky shows local weather above the water. Feed fish, watch them grow, digest, lay eggs and hatch, clean their waste, and give them a ball, ring or rubber duck to push. Six tropical fish start in separate swimming lanes above branching fans, sponges, kelp, an anemone and a sandy shell bed. Play music nearby and a lanternfish sings into a microphone, a hermit crab drums with its claws, and a seahorse plays the recorder.

The firmware code is `xiaoke-reef-band`. It has board ports for 240×240 rectangular and round screens in the launcher catalog. The device interface is Simplified Chinese in a dark theme, rendered at 240×240 with native 13 px glyphs. Select the installation package for the exact board code reported by your device.

## Skins and new residents

Choose **照料菜单 → 鱼缸皮肤** on the device or **鱼缸 → 鱼缸皮肤** in the local web app. Classic and Cyber are shared across connected screens. Cyber uses luminous contours and draws swimming animals 10% larger. The band, lettering and scenery keep their usual size. Switch back to Classic to restore the previous backdrop and plant colors.

New tanks start with six residents, including a manta ray and a jellyfish. Updates keep your existing fish. Choose **放入蝠鲼** (manta ray) or **放入水母** (jellyfish) in **生态养护**, or open **鱼谱 → 新伙伴** in the web app. Both start as juveniles. Each species has four growth sizes. Eggs occupy tank slots too. When the tank is full, select a resident to rest and confirm the exchange. Leave room for hatchlings to discover 薄荷 and 紫背.

## Calibrating a prism on a square screen

Open **棱镜校准** in the care menu and look through the front of the prism. The first preview uses a vertically flipped 216×216 area, a starting point for a 25.4 mm cube over a 1.54-inch panel. The default display stays full screen until you finish calibration.

In prism mode the water temperature appears on the left and the current status on the right. The seabed fills the space normally used for key hints. Physical controls keep their functions and touchscreens retain their on-screen buttons.

1. Select 25.4 mm or 30 mm. The starting widths are 216 and 240 pixels. Each profile retains its orientation, size and offsets. Choose **上下翻转** if the sky appears below the seabed, **原方向** to keep the orientation, or **关闭棱镜** to return to the full direct view.
2. Adjust the area from 200×200 to 240×240 in two-pixel steps. Keep all four white corner marks visible. Below full size, adjust the horizontal and vertical position in single pixels. Positive values move right and down.
3. Use Up and Down to adjust, then press the center key to advance or finish. Double-click the same BOOT button or hold Up and Down together for about 0.8 seconds to cancel. On a touchscreen, use the minus, plus and center buttons. With one key, tap to cycle, double-click to confirm and triple-click to cancel. The final settings are saved with the aquarium.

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
| Touch | Tap Feed, Environment, Toy or Care. Tap a menu row to act and the bottom buttons to change pages or go back. |
| Separate Up and Down keys plus Confirm | Up opens the environment, down changes the toy and confirm feeds. Hold up and down together for about 0.8 seconds to enter or leave Care. In menus, press a direction to move or hold to scroll. In the tank, hold either direction to adjust volume. |
| Confirm, down and back | Confirm feeds, down changes the toy and back opens or closes Care. Use down to select and confirm to act. |
| Single button | Tap to feed. Double-click to open Care. In menus, tap to move, double-click to select and triple-click to go back. On the setup page, tap to start the hotspot and double-click to return. |

**Going back** Double-click the same BOOT button on a multi-button device, or tap Back on a touchscreen. Leaving Habitat restores the selected Care row. With only one button available, triple-click in lists and calibration. A pending BOOT tap waits about 350 ms for a second tap so going back never activates the selected item.

**Hold either BOOT button for at least three seconds and release to restart the device.** Releasing after 0.8 seconds but before three seconds cancels the press. A restart performs no extra save. The tank resumes from the last successful snapshot.

If BOOT doubles as Down, tap it to change toys or move down. Tap Care or double-click Confirm to open the menu. Adjust volume under 鱼缸声音.

Use 玩具开关 in Care or under 一起玩 on the local page to put the toy away. The fish stop chasing it but can still play with floating words. Turn it back on to bring back the same toy.

Open **鱼谱** to see growth stages, first meals, maturity, breeding, rest and returns. Each diary follows the fish across transfers. Dates missing from older saves stay blank. Resting fish recover health and lose stress. Use **保存这份日记** to download the milestones, totals and matching events from the last eight care records. Look under the artwork for a withdrawn drawing or the resident it replaced. Daily care goals respond to oxygen, light and water level. Unfinished feeding and shell goals switch to welcoming fish and replanting when the tank has no fish or no plants, respectively. If another user changed the tank, refresh your selection before retrying. Check the collection before resending artwork. A tab remembers up to eight unconfirmed creations across reloads if session storage is enabled.

Automatic saves run every 15 minutes. Manual care and settings changes are combined and can be written five seconds after the last successful save. Drawings and floating text take priority. At startup, **存档不可用** means the device is retrying the load before opening the tank. During play, failed writes are retried after 30 seconds. Check save status in **照料** before disconnecting power. The new format can read earlier saves. Back up the old save before upgrading and restore that backup if you roll back.

Automatic care runs locally every four minutes and reacts earlier to critical hunger, low oxygen, extreme tank temperature and heavy waste. It is on by default. Switch it off in **自动照料** for manual play. A meal has a shared 90-second cooldown. Food is consumed on mouth contact. Full fish and those digesting a meal leave other fish’s portions alone. Low oxygen takes priority over feeding and cleaning. After aeration, the tank checks the remaining cleaning targets. Air temperature slowly affects simulated water temperature. The daylight lamp illuminates the reef without changing LCD brightness. Plants, algae, leaves and sediment evolve in three separate areas. Care actions have dedicated sound effects. The game reduces the volume at night.

Two healthy adults can lay eggs. Eggs hatch after 75 suitable lit seconds. The tank holds eight fish and eggs combined. Automatic care protects critically weak fish and restocks an empty tank. In manual mode long periods of neglect can exhaust a fish's health. Feed to restock an empty tank. Private 24 KiB NVS stores progress, drawings and settings. Time stops while the device is off.

### Small fish and planting

Open 生态养护 in the device care menu or 小鱼群 on the local aquarium page. The separate school starts with eight fish and holds twelve fish and eggs. Pausing freezes the school’s growth, incubation and spawning timers. Peaceful mode keeps both groups together. Playful chases never remove fish.

Healthy, well-fed and sociable adults have a better chance of pairing up in the main tank. Curious, active fish chase the small school more often in play mode. Stress and hunger reduce play.

Fish alternate between tail strokes, gliding and hovering. They speed up to chase a toy, race for food or flee a tap, then brake as they approach their target. During natural predation, adults can stalk, lunge and pursue. Small fish dart away before heading for plants or the cave.

Confirm Natural predation to let hungry adult residents, including hand-drawn fish, pursue the small school. Every second, each eligible adult below full satiety has an independent chance to hunt. At 75, 50 and 25 fullness the base chances are 0.09%, 0.18% and 0.27% per second. Multiply that chance by the hunting factor in the fish’s profile. Even timid adults can take a chance. Cautious hunters tend to stalk longer before striking. Several adults can hunt different targets at once. A chase ends when the target escapes or the hunter tires. A successful catch restores up to 25 fullness points. Automatic care feeds hungry fish as needed. Feeding also reduces hunting. Fish pause during care, digestion, stress, guarding and poor water conditions.

Only swimming members of the small school can be eaten. Eggs and main-tank residents are safe. At mouth contact, the base escape chance is 80% for the first 20 minutes of growth and 50% until adulthood. Well-fed fry are more likely to escape. Bold, energetic hunters reduce their chances. Plants and rocks offer cover at any age.

With enough food, light and room, two adult school fish lay clutches of two to four eggs at least 30 minutes apart. A clutch hatches together in about ten minutes of healthy water. Well-fed fry take another hour to mature.

At random intervals, one to three small fish visit the nursery cave. They take turns swimming inside, linger for two to four seconds each and rejoin the school. Food, taps and chases interrupt the visit.

Small fish can hide in the cave. Large fish swim around it. A separate breeding pair inside keeps one clutch of four eggs in reserve. Choose 投放鱼卵 on the device or local page to place it at the cave entrance. This needs healthy water, four free places, no incubating eggs and no other care in progress. Wait for eggs to hatch and sheltering fish to leave before moving the rock or changing layouts.

Natural predation can leave the school empty. With four or fewer swimmers and no eggs, the cave releases its reserve as soon as it is ready. All remaining swimmers can still be caught. Manual and automatic releases share the same stock. Replenishment takes 30 minutes in suitable water and stops while the school is paused. Choose 补回亲鱼 to add parents when needed after hatching.

After a catch, nearby fish scatter and regroup. The band plays an eight-second farewell with brass and drums and then resumes requests. Turn off 捕食送别 under 生态养护 on the device or 小鱼群 on the local page to stop the scene and its music and clear queued farewells. Enabling it takes effect on the next catch. Hunting, scattering and song requests are independent. The tune respects mute and external music.

Under 造景, place up to five plants. Start with five varieties and unlock the rest through division or three collected shells. Cuttings need a vacant spot. Move the rock to move its attached plant. Wait for sheltering fish to leave and eggs to hatch before moving a protected plant.

## Play over Wi-Fi

Connect the device and your phone or computer to the same trusted LAN. Close the setup hotspot. Open **局域网互动** in the care menu. Scan the QR code to join automatically. Keep it private because it contains the six-digit code. To join manually, open the displayed HTTP address including port 8080 and enter the code from the screen. Other paired browsers share this tank. Cellular data and the provisioning hotspot do not serve this page.

- Follow an individual fish or view the floating garden under **观察视角**. Tap the water to feed, knock or collect shells. Open **造景** to move plants, rocks, coral or a pearl. Save a group photo or queue up to four more songs. External music pauses the queue until the performance ends. If a song request loses its reply, retry in the same tab. Check the queue first if the tank reports that its state changed. Three shells unlock blue plants and the glacier theme. Hatch a fry to unlock the starry theme.
- Draw a freeform fish in **工坊**. Choose its size, preview its motion, give it a name and release it. Drawn fish feed, grow, reproduce and can visit the refuge. Each of four drawings holds up to 96 points and a name of up to 24 UTF-8 bytes. When the tank is full, visit **鱼谱** to swap a guest in. Returning the guest restores the resting resident.
- In **漂浮文字**, write up to six characters. Choose a font, size, color, layout and effect. Up to three text decorations drift in the tank. Remove them in the workshop. Choose an adult width of 34, 39, 42, 45, 50 or 54 pixels for a drawn fish. Handwriting widths are 38, 43, 47, 50, 55 and 60 pixels. Typed text has three font sizes. Fish sometimes chase drifting letters. The letters keep their size and never feed or breed.
- Open **照料** for water conditions, individual garden areas and the eight most recent care events. Tap a patch of algae to wipe one of 36 areas. Snails graze on algae and shrimp eat debris. Plants spread under suitable light and water conditions. They use oxygen at night and can wither during prolonged stress.
- Check **鱼谱** for each fish's health, hunger, growth, temperament, activity and parents. Species influence schooling, shelter, play and territorial behaviour. Each fish, including one you draw, keeps its own preferences through transfers, rest and restarts. The guide shows current tendencies. Fish tend to be more active in summer, spend less time playing when hungry and look for cover when startled. Plants and the cave influence where they patrol. Seasons follow the forecast date when available. Otherwise the tank uses a 365-day cycle of saved running time. Up to four residents can rest in the refuge while at least two fish remain in the tank. When the tank is full, check the outgoing fish’s number before confirming a return or bringing in a drawing. Eggs and drawn fish are skipped. On the device, select a resident before choosing a manta ray or jellyfish to swap in. Discover ten species and earn eleven badges. Daily goals reset every 24 hours of running time.

In **照料**, select a saved weather location, set simulated light, or change the device volume and mute settings. Light meter and camera readings take priority over simulated light. On square displays, use **棱镜画面** to adjust vertical reflection, size and position. Tap **应用到设备** to save. Finish any on-device calibration first. If another viewer saves a change, the browser loads the latest position.

The device drives the tank, care animations and band poses. Expect a short network delay. Enable **在本页收听** separately in each browser to hear synthesized effects and tunes. Playback follows device mute and night volume and pauses while the band follows external music. The browser receives readings, poses and sound events. Camera frames and microphone samples stay on the device.

Cleaning starts once debris lands on the bed. The brush wipes algae on contact, the siphon visits occupied spots, and the net collects leaves where they fell. Choose one cell, a zone, or **全缸清洁** to skip clean zones throughout the tank. Older saves retain totals per zone. The first load assigns positions inside each zone and future saves preserve them.

Daytime flow, bubbles and filter sounds give way to distinct care cues. Night and rest periods mute ambient sounds and soften cues. By default, the speaker falls silent when the band follows external music. Turn off 外部音乐起舞 in the device care menu or under 照料 → 声音 on the local page to keep outside music from triggering the band or interrupting requests. Taps, farewells and volume controls remain available.

## Draw your own band

![Native 240×240 aquarium performance](docs/reef-band.png)

Edit `singer`, `drummer` or `piper` in [performers.hpp](main/performers.hpp). Use `Stage::dot` and `Stage::line` on the native 240×240 canvas. Each movement spans two beats. Keep the order, number, colors and stroke widths of the shapes consistent so the web canvas can interpolate between poses. Rebuild and replay to inspect `preview/dance.png` and `preview/concert.gif`. FFmpeg adds the test track to `preview/concert.mp4`. Please share only original or licensed artwork.

## Weather, light and sound

The default location is Zhuhai. On the ReefBand setup page, search the offline list by city or district, select a result and save to apply it to the tank immediately. The page identifies a network supplied by the launcher and offers a separate action to change Wi-Fi. The launcher can share Wi-Fi credentials at installation. Cellular boards fetch the forecast through an active SIM and use the hotspot to select the location. To join the temporary WPA2 hotspot `ReefBand`, scan the QR code or enter the password shown on the device. If the setup page does not open automatically, visit `http://192.168.4.1/`. The hotspot closes when leaving setup, after five minutes, or about twelve seconds after changing Wi-Fi. The device calls Open-Meteo directly every 30 minutes, retries failures after 90 seconds, and discards weather after 90 minutes. Offline play, the local show and sensing continue. The public free API is for noncommercial use. [Weather API](https://open-meteo.com/en/docs) · [Terms](https://open-meteo.com/en/terms)

On supported camera boards, the camera measures relative light locally at fixed exposure. Point it at a lit surface. The sampling task reports relative brightness and left/right light bias within the device. An optional BH1750 at 0x23 takes priority and reports lux. With neither sensor present the simulation uses day/night or the fallback lamp. An optional TMP117 at 0x48 supplies outdoor temperature when placed outdoors. See the [four-key board wiring](main/boards/bread-compact-wifi-s3cam-st7789-240x240-4key/README.en.md) for connecting these modules. Without a probe the simulation uses forecast air temperature. The microphone processes 16 kHz audio on the device and discards each sample after use. Sustained attacks, a regular bass pulse or a sequence of steady notes help distinguish music from short noises. A melody can keep the performers on stage during a break in percussion. They leave after about 1.7 seconds of quiet. Very faint music or loud surroundings may cause missed cues. Repeating pitched sounds can still trigger the show. Check that the microphone is ready and try moving the audio source closer.

Wind, gusts and wind direction shape the surface, drifting food and bubbles, bending kelp and moving the fish deeper. The camera can steer the light shafts toward a lamp. A sharp clap in a quiet room briefly scatters the fish. The speaker produces occasional wave, rain, thunder, feed and hatch sounds. The tank defaults to level 2 of 5. Level 0 and the care menu can mute it. The speaker stays silent during performances triggered by external music and resumes at the saved level afterwards.

## Build and replay

The firmware uses the checked-in fish atlas. If you edit the fish model in `main/play.html`, install Pillow and Node.js and run `python3 scripts/make_reef_art.py`. The generator uses the web model to render 17 turning poses for each of the eight species at four growth sizes. The head leads, the body curves and the tail follows.

Activate the ESP-IDF 6.1.0 Python environment at the commit in `scripts/sdk-lock.json`. Set `BOARD` to the exact board code. Run `python scripts/build_board.py "$BOARD"`, then `python3 scripts/verify.py --board "$BOARD"` with Pillow and a C/C++17 compiler. Previews use the panel shape and input configuration embedded in the matching locally built firmware. Boards with optional touch also produce previews of the button-only layout. If you used a custom build directory, pass the same `--build-dir` to the verifier. With only the package available, the verifier checks its contents. FFmpeg enables the optional audiovisual preview. Pass `--forecast response.json` for a live-response parser check. Use the same `dist/<board>/xiaoke-reef-band.bin` for standalone flashing and the launcher local installer. The local acceptance suite renders native frames, verifies the packaged image and exercises reproduction, waste, thermal stress, light-source priority, weather and key timing.

When the companion launcher checkout is present, packaging also generates its local audit indexes from the board directories. Standalone builds use the board declarations included here.

To simulate a week each with missing, dark and bright light readings, run the following from the repository root.

```sh
mkdir -p build
c++ -std=c++17 -O2 -Imain tests/week.cpp -o build/week
build/week
```

With Node.js, Playwright and Chromium installed, run `node tests/play.cjs`. Two pages share a local game simulation to exercise drawing, layout changes, localized cleaning, water changes, band poses, sound, shared settings, swaps and reconnection. Screenshots go to `build/browser`. Check LAN connectivity, prism alignment and speaker output separately on the device.

### Reproduce behaviour and timing tests

Run `sh tests/business_host.sh build/check/host` to compare ten species across seasons, lighting, stress, hunger and plant cover. Paired trials hold identity and random draws constant. A hunting attempt can still end in escape.

On hosts with thread CPU clocks, use the commands below. Compare the same edition, check frozen scene hashes and alternate builds over several runs. Times are mean microseconds for scenery, full frames, strips, simulation and mixed workloads. The mixed tests include fish, full state encoding and audio computation. Read the device serial log for frame times, memory, audio block intervals and LAN timing.

```sh
c++ -std=c++17 -O2 -Imain tests/benchmark.cpp build/check/host/qr.o -o build/check/benchmark
build/check/benchmark
```

### Generate installation guides

Install Pillow in the build environment and run the commands below. Omit `--build` to recheck existing packages for the same source.

```sh
sh tests/business_host.sh build/check/host
python3 tests/board_matrix.py --build --root build/check --edition community
python3 scripts/prepare_usage.py --root build/check
```

Each board directory under `build/check/candidate/` contains a BIN, its local installation manifest `app.json`, and the guide `usage.zh-CN.txt`. Select the matching BIN and `app.json` on the launcher’s local installation page. Hub uses `hub-meta.json` with the guide and native preview.

Run `sh tests/business_host.sh build/check/host` followed by `sh tests/regressions.sh build/check` to compare eight random seeds across three layouts and two feeding schedules. To replay daily multiplayer visits and interrupted saves, activate the SDK, run `bash tests/nvs/build.sh build/check/recovery` and then `build/check/recovery/replay visits`. These tests use simulated flash.

See [main/boards](main/boards) for each board’s pins, hardware sources, build profile and verification status.

[中文说明](README.md) · [Attribution](THIRD_PARTY.md)
