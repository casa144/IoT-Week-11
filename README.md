# Face Recognition Bot — Wokwi Simulation

This is a Wokwi simulation of the ESP32-CAM attendance system. Wokwi has no ESP32-CAM or camera, so some parts are replaced:

| Real hardware | In Wokwi | Pin |
|---|---|---|
| ESP32-CAM | ESP32 DevKit | – |
| IR obstacle sensor (active LOW) | Green pushbutton to GND | GPIO 13 |
| OV2640 camera + face recognition | Potentiometer picks the face it "sees": left = Malvin, middle = Naufal, right = unknown | GPIO 34 |
| Servo SG90 | Servo (moves to 90° for 1.5 s when attendance succeeds) | GPIO 14 |
| Flash LED | White LED + 220 Ω resistor | GPIO 4 |

## How it works
1. Press the IR button. The flash LED blinks to show a "photo" was taken.
2. The sketch reads the potentiometer to decide which face it sees.
3. What happens next depends on the face:
   - **Registered student:** the servo lifts, then Blynk, Telegram and Google Sheets are updated.
   - **Unknown face:** the flash blinks 3 times, a Telegram warning is sent, and Sheets logs it as "Ditolak".
   - **Student already marked present today:** the flash blinks and nothing is logged again.
4. The daily count resets when the date changes (time comes from NTP, WIB / UTC+7).

## Running it
**Option A – wokwi.com:** create a new ESP32 project. Paste `sketch/sketch.ino` into `sketch.ino` and replace `diagram.json`. Then add the `libraries.txt` entries in the Library Manager (Blynk and ESP32Servo).

**Option B – VS Code (Wokwi extension):**
```
arduino-cli compile --fqbn esp32:esp32:esp32 --output-dir build sketch
```
Then open `diagram.json` and click play (or press F1 and choose "Wokwi: Start Simulator").

## Cloud setup (optional)
The sketch skips any service whose credentials still start with `ISI_`. Fill these in at the top of `sketch/sketch.ino`:

- **Blynk IoT:** create a template with datastreams **V0** (String, last name), **V1** (Integer, today's count) and **V2** (String, log). Then copy the Template ID, name and Auth Token. Online/offline status is shown by Blynk automatically.
- **Telegram:** create a bot with @BotFather to get the token. Get your chat ID from @userinfobot. In the simulation the bot sends text only, because there is no real photo.
- **Google Sheets:** deploy `google_apps_script.gs` as a Web App and paste the `/exec` URL.
