ESP32 MINI OS — COMPLETE PACKAGE
================================

FIRMWARE TARGET
- Board: ESP32-WROOM-32 DevKit V1 (Arduino IDE: ESP32 Dev Module)
- ESP32 Arduino core: 2.0.17
- Serial Monitor: 115200 baud
- Libraries: U8g2 by oliver; ESP8266Audio by Earle F. Philhower (1.9.7 recommended)
- Firmware files: Firmware/ESP32_Mini_OS_Advanced_Dashboard/ESP32_Mini_OS_Advanced_Dashboard.ino and Firmware/ESP32_Mini_OS_Advanced_Dashboard/MiniOS_HTML.h

WIRING (PRESERVED)
OLED SH1106 I2C: SDA GPIO21, SCL GPIO22, VCC 3.3V, GND GND
SD SPI: CS GPIO5, SCK GPIO14, MISO GPIO27, MOSI GPIO13, VCC per module rating, GND common
Single button: GPIO4 to GND (INPUT_PULLUP)
MAX98357A: BCLK GPIO18, LRC GPIO19, DIN GPIO23, VIN regulated 5V, GND common
Speaker: passive speaker only across SPK+ and SPK- on MAX98357A. Never connect speaker terminals to ESP32 GPIO/GND.

ARDUINO IDE SETUP
1. Install Arduino IDE. In Boards Manager install ESP32 by Espressif Systems and select version 2.0.17.
2. Install libraries: U8g2 and ESP8266Audio.
3. Open Firmware/ESP32_Mini_OS_Advanced_Dashboard/ESP32_Mini_OS_Advanced_Dashboard.ino in Arduino IDE. Keep MiniOS_HTML.h beside it in that same folder.
4. In USER SETTINGS near the top of the sketch, enter your own 2.4 GHz Wi-Fi SSID and password. Do not share the sketch with credentials in it.
5. Select Tools > Board > ESP32 Arduino > ESP32 Dev Module; select your COM port.
6. Upload. Open Serial Monitor at 115200 and note the ESP32 IP address.
7. On a phone/PC connected to the same Wi-Fi, open http://ESP32_IP/ .

WHY THE HTML HEADER IS SEPARATE
The dashboard contains JavaScript async functions. Keeping its HTML/JavaScript raw string in MiniOS_HTML.h prevents Arduino's .ino auto-prototype preprocessor from treating JavaScript as C++ (the asyncfunction compile error). Do not paste the header's HTML back into the .ino file.

PC MP4 CONVERTER SETUP
1. Install Python 3.10–3.12 (64-bit) and enable “Add Python to PATH” during installation.
2. Double-click PC_Converter/INSTALL_DEPENDENCIES.bat and wait for installation.
3. Double-click START_CONVERTER.bat. Keep the black terminal window open.
4. On the same PC open http://127.0.0.1:5000 . On another device, find the PC IPv4 using ipconfig and open http://PC_IP:5000 .
5. Enter the ESP32 IP shown in Serial Monitor/dashboard, choose an MP4, choose 5 FPS, then click Convert and Send.
6. The converter uploads a .VID and, when source audio exists, a matching .MP3 to ESP32 /MOVIES.
7. Open ESP32 dashboard > Browse Movies, or use OLED Movies menu to play.

MOVIE FILE FORMAT (FIRMWARE COMPATIBILITY)
- 4 bytes ASCII MVID
- 2 bytes FPS, unsigned little-endian (1–20)
- 4 bytes frame count, unsigned little-endian
- Then 1024 bytes per frame: 128x64 monochrome XBM bitmap, row-major, least-significant bit first
- Paired audio is same basename with .MP3 extension. ESP32 does not decode MP4 directly.

WEB DASHBOARD
- Live status, Wi-Fi signal, SD usage, playback status
- Audio volume slider, play/pause/resume/stop, radio
- SD browse, upload, download, delete and folders
- Movie converter link, restart, OLED Home

TROUBLESHOOTING
- If browser cannot reach ESP32, confirm PC/phone and ESP32 are on the same LAN and use the current ESP32 IP.
- If converter cannot upload, check that ESP32 is powered, SD card initialized, and the PC firewall allows Python on private networks.
- If Python command is not found, reinstall Python and tick Add Python to PATH; then reopen terminal.
- If video decode fails, re-encode source as H.264 MP4.
- Try 5 FPS first. Higher FPS increases SD storage and playback load.
- A 1-minute movie at 5 FPS uses about 300 x 1024 bytes = 307 KB for video, plus MP3 audio.
- Format SD as FAT32 for best compatibility; safely eject it before removing.

SAFETY / LIMITATIONS
- Use a regulated 5V supply for MAX98357A; share GND with ESP32. Do not power a 15W speaker at its rated maximum from this small 3W amplifier module.
- Volume slider is software gain, not a hardware power control.
- Firmware is reconstructed from the latest saved project artifact and has not been compiled/tested on the physical board in this environment. Test first with a small file.
- Wi-Fi credentials are placeholders. Replace them locally and never post real passwords in chat.


LATEST PLAYBACK / I2S FIX (DEC 2026)
-----------------------------------
- I2S output is explicitly stopped before its object is deleted. This releases the ESP-IDF I2S driver and prevents repeated playback starts from failing with "I2S: register I2S object to platform failed".
- Movies app button mapping: short press = next movie; double press = previous movie; long press (0.8 sec) = play selected movie; long press while playing = stop movie.
- Long press in other apps still returns to Home; Home long press still opens the selected app.
- Firmware checks that the VID file contains the full declared frame payload before playback and reports short SD reads with frame diagnostics.
- Serial Monitor should be set to 115200 baud. Look for [I2S], [AUDIO], and [MOVIE] diagnostics.
