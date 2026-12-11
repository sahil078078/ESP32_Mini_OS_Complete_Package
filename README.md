# ESP32 Mini OS

A compact ESP32-based multimedia project with an OLED menu, microSD
storage, converted video playback, I²S audio output, Internet radio
support, a Wi-Fi web dashboard, and single-button navigation.

> **Important:** This project does not decode arbitrary MP4 files
> directly on the ESP32. Convert MP4 videos on a Windows PC into the
> project's custom `.VID` format and a matching `.MP3` audio file, then
> transfer them to the ESP32's microSD card.

---

## Table of contents

- [Features](#features)
- [Hardware](#hardware)
- [Wiring](#wiring)
- [Software requirements](#software-requirements)
- [Repository layout](#repository-layout)
- [Firmware setup](#firmware-setup)
- [microSD card setup](#microsd-card-setup)
- [Convert and transfer videos](#convert-and-transfer-videos)
- [Connect to the web dashboard](#connect-to-the-web-dashboard)
- [Single-button controls](#single-button-controls)
- [How the video format works](#how-the-video-format-works)
- [First boot and testing](#first-boot-and-testing)
- [Troubleshooting](#troubleshooting)
- [Safety notes](#safety-notes)
- [Known limitations](#known-limitations)
- [Contributing](#contributing)
- [License](#license)

---

## Features

- OLED-based Mini OS menu.
- microSD card storage and media browsing.
- Monochrome video playback on a 128×64 OLED.
- MP3 audio output through a MAX98357A I²S amplifier.
- Internet radio support, depending on the station stream URL and
  firmware configuration.
- Wi-Fi connection and browser-based dashboard.
- Supported file upload, download, delete, and playback controls as
  implemented by the installed firmware.
- Single-button navigation using short, double, and long presses.
- PC-side MP4 conversion workflow.

The exact applications and dashboard controls depend on the firmware
revision in this repository. Check the source code and release notes
before assuming a feature is enabled.

## Hardware

The reference build uses:

Component Reference part

---

Main controller ESP32-WROOM-32 DevKit V1
Display 128×64 I²C OLED, SH1106-compatible
Storage microSD card with SPI module
Audio amplifier MAX98357A I²S class-D amplifier
Speaker Passive 8 Ω speaker
Input One momentary push-button
Power Stable regulated supply appropriate for the modules
Development PC Windows PC for Arduino IDE and media conversion

Different OLED and SD breakout boards may have different voltage
requirements. Check the labels and documentation for your exact modules
before powering them.

## Wiring

### OLED display --- I²C

OLED ESP32

---

VCC 3V3, if supported by the OLED module
GND GND
SDA GPIO 21
SCL GPIO 22

Confirm that your display controller is supported by the firmware (for
example, SH1106 versus SSD1306). The wrong display driver can cause a
blank or corrupted screen.

### microSD module --- SPI

SD module ESP32

---

CS GPIO 5
SCK / CLK GPIO 14
MISO / DO GPIO 27
MOSI / DI GPIO 13
GND GND
VCC Use the voltage specified for your exact SD breakout

Some SD modules accept 5 V on their VCC input because they include a
regulator and level shifting; others are 3.3 V-only. Never assume these
modules are interchangeable.

### MAX98357A --- I²S audio

MAX98357A ESP32 / supply

---

BCLK / BCK GPIO 18
LRC / LCK / WS GPIO 19
DIN GPIO 23
VIN Regulated 5 V within the module rating
GND Common GND
SPK+ / SPK− Speaker terminals

Connect the passive speaker only to `SPK+` and `SPK−`. Do not connect
either speaker output to ESP32 GND; the amplifier output is
bridge-driven.

### Single push-button

Connect one side of the momentary push-button to **GPIO 4** and the
other side to **GND**. The firmware should configure this pin as
`INPUT_PULLUP`. Do not connect the button to 5 V.

### Wiring overview

- OLED: GPIO 21 / GPIO 22
- SD: GPIO 5 / 14 / 27 / 13
- MAX98357A: GPIO 18 / 19 / 23
- Button: GPIO 4 to GND

All modules must share a common ground unless the circuit design
explicitly provides isolation.

## Software requirements

### Arduino IDE

1.  Install Arduino IDE.
2.  Install the Espressif ESP32 board package.
3.  The known working project environment used **ESP32 Arduino core
    2.0.17**. Use the version specified by the firmware release you are
    building.
4.  Select the ESP32-WROOM-32 DevKit V1-compatible board profile.
5.  Select the correct serial/COM port.

### Arduino libraries

Install the libraries required by the source code:

- **U8g2** --- OLED display graphics.
- **ESP8266Audio** by Earle F. Philhower --- audio decoding/output
  components used by the project.

The firmware may also use ESP32 core libraries such as `WiFi`,
`WebServer`, `SPI`, and `SD`. These are generally supplied by the ESP32
board package.

If Arduino IDE reports that multiple libraries match `SD.h`, inspect
which library was selected. That message alone is not necessarily a
compilation error; use the first actual compiler error to diagnose a
failed build.

### Python video converter

The Windows converter is supplied separately in the repository/package.
Use the `requirements.txt` and the included batch files if they are
present:

1.  Run `INSTALL_DEPENDENCIES.bat`.
2.  Wait for installation to finish.
3.  Run `START_CONVERTER.bat`.
4.  Open the local address printed by the script in your browser.

Some converter versions may require the FFmpeg command-line tools. If
the converter reports that `ffmpeg` or `ffprobe` cannot be found,
install FFmpeg and add its `bin` directory to the Windows `PATH`,
following the converter's own instructions.

## Repository layout

A recommended repository layout is:

```text
ESP32-Mini-OS/
├── Firmware/
│   └── ESP32_Mini_OS/
│       ├── ESP32_Mini_OS.ino
│       └── MiniOS_HTML.h
├── PC-Converter/
│   ├── minios_mp4_converter.py
│   ├── requirements.txt
│   ├── INSTALL_DEPENDENCIES.bat
│   └── START_CONVERTER.bat
├── Documentation/
│   └── ESP32_Mini_OS_Complete_Guide.pdf
├── README.md
└── LICENSE
```

The names above are suggested. Keep the `.ino` and its included header
in the same Arduino sketch folder. Update this tree to match the actual
files committed to your repository.

## Firmware setup

1.  Download or clone this repository.
2.  Open the firmware sketch from the `Firmware` folder in Arduino IDE.
3.  Keep `MiniOS_HTML.h` in the same sketch folder if the `.ino`
    includes it.
4.  Open the firmware configuration section.
5.  Enter your own Wi-Fi SSID and password locally.
6.  Confirm the pin assignments match your wiring.
7.  Select the correct ESP32 board and COM port.
8.  Compile and upload.
9.  Open Serial Monitor at the baud rate configured by the firmware. The
    reference project logs used **115200 baud**.
10. Wait for the boot messages and note the IP address printed after
    Wi-Fi connects.

**Do not commit your real Wi-Fi password, API keys, private URLs, or
other credentials to GitHub.** If credentials were accidentally
published, change them and remove them from the repository history where
appropriate.

## microSD card setup

1.  Back up the card before formatting.
2.  Format it as FAT32 for the baseline setup, using a card size and
    format supported by the firmware/SD library.
3.  Insert it into the SD module.
4.  Boot the ESP32 and confirm that the Serial Monitor reports
    successful SD initialization.
5.  The reference firmware uses or creates these directories:

```text
/MOVIES
/MUSIC
/BOOKS
/RECORDINGS
```

Folder creation and file filtering depend on the installed firmware
revision.

### Movie files

A converted movie uses a `.VID` file and, when audio is included, a
matching `.MP3` file. Keep the same base filename for both:

```text
/MOVIES/Example.VID
/MOVIES/Example.MP3
```

If the firmware expects the audio file in the same folder, do not move
it elsewhere. A movie without a matching audio file may play silently if
silent playback is supported by that firmware.

## Convert and transfer videos

The ESP32 is not expected to decode the original MP4 in this project.
The PC converter prepares the video and audio files.

1.  Install Python as specified by the converter package.
2.  Extract the repository/package to a normal folder on Windows.
3.  Run `INSTALL_DEPENDENCIES.bat`, if included.
4.  Run `START_CONVERTER.bat`, if included.
5.  Open the local converter URL shown in the terminal.
6.  Select a short MP4 test clip.
7.  Enter the ESP32 IP address if the converter asks for it.
8.  Start conversion and transfer.
9.  Wait for the converter to report that the upload is complete.
10. Confirm that the `.VID` and matching `.MP3` files are present in the
    expected SD folder.
11. Test the short clip before transferring long videos.

The known project video target is **128×64 monochrome at 5 FPS**. The
actual available settings depend on the converter version.

Keep the PC and ESP32 on the same local network for LAN transfer. Do not
disconnect power or remove the SD card during an upload/write operation.

## Connect to the web dashboard

1.  Boot the ESP32 and wait for the Wi-Fi connected message.
2.  Read the IP address from Serial Monitor.
3.  Connect your phone or PC to the same Wi-Fi network.
4.  Open a browser and enter `http://<ESP32-IP>/`, replacing
    `<ESP32-IP>` with the address printed by your device. Example
    format: `http://192.168.1.50/`.
5.  Use the dashboard controls supported by your firmware version.

The reference setup starts the web server on port 80. The IP address may
change after a reboot if your router assigns addresses dynamically.

**Security:** The dashboard is intended for a trusted local network. Do
not expose it directly to the public internet using router port
forwarding or a public tunnel unless you have added and reviewed
appropriate authentication and security protections.

## Single-button controls

The button is wired between GPIO 4 and GND. The following is the
intended reference mapping discussed for the Movies screen; check the
actual button handler in your firmware because mappings can change
between releases.

---

Screen Short press Double press Long press

---

Home menu Next item Previous item Open selected app

Movies Select/next movie Select/previous Play selected
movie movie; while
playing, long
press may stop
playback
depending on
firmware

Other apps App-specific App-specific Usually return to
action secondary action Home

---

The firmware determines the debounce, double-click, and long-press
timing. Do not assume timings from this README if you have changed the
code.

## How the video format works

The reference `.VID` format is a project-specific binary format, not a
standard video container.

Field Size Description

---

Magic 4 bytes ASCII signature `MVID`
FPS 2 bytes Unsigned 16-bit little-endian frame rate
Frame count 4 bytes Unsigned 32-bit little-endian frame count
Frame data 1024 bytes per frame One 128×64 monochrome frame

Each frame contains 128 × 64 = 8192 pixels. At one bit per pixel, that
is 1024 bytes per frame.

For a file with no extra metadata, the expected size is:

```text
Expected file size = 10 + (frame_count × 1024) bytes
```

The ESP32 must read a complete 1024-byte frame. A short read may
indicate an incomplete file, a damaged card, a connection/power issue,
or a firmware read error.

Example duration calculation:

```text
Duration in seconds = frame_count ÷ FPS
```

For example, 900 frames at 5 FPS is approximately 180 seconds.

## First boot and testing

Test one subsystem at a time:

1.  **Power and serial:** ESP32 boots without repeated resets.
2.  **OLED:** display initializes and the menu appears.
3.  **SD:** card initializes and expected files/folders are detected.
4.  **Button:** short, double, and long presses are recognized.
5.  **Wi-Fi:** ESP32 connects and prints its IP address.
6.  **Dashboard:** page opens from another device on the same LAN.
7.  **Audio-only:** test a known MP3 at low volume.
8.  **Video-only:** test a short converted VID.
9.  **Video + audio:** test a matching VID/MP3 pair.
10. **Transfer:** upload a short clip and confirm both files are saved
    correctly.

Do not start by testing a long movie. A short clip makes it easier to
isolate conversion, storage, timing, and audio problems.

## Troubleshooting

---

Symptom / message Things to check

---

OLED stays blank Check OLED power, GND, SDA/SCL
wiring, display address, and
whether firmware uses the correct
SH1106/SSD1306 driver.

SD initialization fails Check CS/SCK/MISO/MOSI pins, card
format, module voltage, wiring
length, and common GND.

Wi-Fi does not connect Check the SSID/password and use a
compatible 2.4 GHz network.

Dashboard does not open Use the current IP from Serial
Monitor and ensure both devices are
on the same LAN.

Movie is not listed Check `/MOVIES`, `.VID` extension,
filename, and firmware file-filter
logic.

Movie starts and stops Check the VID header, file size,
complete frame reads, SD card
condition, and playback logs.

`I2S: register I2S object to platform failed` Investigate I²S
initialization/lifecycle. Stop and
release an existing audio output
before starting another; avoid two
simultaneous initializations of the
same I²S peripheral.

Video plays but there is no sound Check that the matching MP3 exists,
the base filenames match, the audio
decoder starts, and MAX98357A
wiring/power is correct.

Audio crackles or ESP32 resets Check supply stability, shared
ground, speaker wiring, volume, and
whether the amplifier is being
powered correctly.

`async function does not name a type` during JavaScript is likely outside the
compilation HTML raw string. Keep the dashboard
page inside `MiniOS_HTML.h` and
include that header from the
sketch.

`Multiple libraries were found for SD.h` This is often only a selection
notice. Check the selected library
and find the first actual compiler
error.

---

### Useful diagnostic information

When reporting a problem, include:

- Full Serial Monitor output from boot until the error.
- ESP32 board model and ESP32 Arduino core version.
- Exact firmware revision/commit.
- Whether the movie has a matching MP3.
- Photo of the wiring and module labels.
- Exact steps that reproduce the issue.

Remove Wi-Fi passwords and other secrets before sharing logs or
screenshots.

## Safety notes

- Never connect a speaker directly to an ESP32 GPIO.
- Never apply 5 V to an ESP32 GPIO.
- Verify the SD breakout's voltage requirements before connecting it.
- Use a regulated supply appropriate for the ESP32, SD module, and
  amplifier.
- Keep all required grounds common.
- Power off before changing wiring.
- Do not remove the SD card while files are being written.
- Keep the amplifier output terminals isolated from ESP32 ground.
- Do not publish Wi-Fi credentials in source code or screenshots.
- Do not expose the dashboard to the public internet without proper
  security.

## Known limitations

- OLED video is low-resolution monochrome output (128×64), not
  full-colour playback.
- MP4 conversion is performed on the PC; the ESP32 plays the prepared
  files.
- File size, supported MP3 properties, upload limits, and exact
  dashboard API features depend on the firmware and converter
  revision.
- ESP32-WROOM-32 has limited RAM; it is not intended to buffer or
  decode arbitrary high-bitrate MP4 files.
- Internet radio depends on the stream URL remaining available and
  being compatible with the audio decoder.
- Playback performance depends on SD card quality, power stability,
  firmware timing, and audio/video implementation.

## Contributing

Issues and improvements are welcome. Before submitting a pull request:

1.  Describe the hardware and firmware version tested.
2.  Include clear wiring or logic changes.
3.  Test the affected subsystem and the complete boot sequence.
4.  Do not include personal Wi-Fi credentials or private tokens.
5.  Update this README if pins, dependencies, controls, file formats, or
    setup steps change.

## License

No license has been specified in this README. Before publishing the
repository, add a `LICENSE` file and choose a license that you have the
right to apply to all code and assets in the project. Until then, do not
assume that others have permission to reuse, modify, or redistribute the
contents.

---

## Quick start

1.  Wire the OLED, SD module, MAX98357A, and button as shown above.
2.  Install Arduino IDE, the ESP32 board package, U8g2, and
    ESP8266Audio.
3.  Open the firmware sketch and keep its required header files beside
    it.
4.  Add your own Wi-Fi credentials locally; do not commit them.
5.  Upload the firmware and note the ESP32 IP address in Serial Monitor.
6.  Format and prepare the microSD card.
7.  Run the PC converter and convert a short MP4 to VID + MP3.
8.  Transfer the files to the expected SD folder.
9.  Open the dashboard from a device on the same Wi-Fi network.
10. Test playback and button controls before loading larger media files.

**Have fun building your ESP32 Mini OS!**
