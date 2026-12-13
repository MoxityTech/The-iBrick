# The-iBrick

iBrick is a DIY portable music player in a compact brick-style design, inspired mostly by the Tangara. The project is always being upgraded with new features and improvements.

It now runs on an ESP32 (LILYGO T-Display) with a scroll wheel, Bluetooth and a headphone jack. The code is in `iBrick_ESP32/`. It compiles but has not been tested on hardware.

## Parts
- LILYGO TTGO T-Display (original ESP32, not the S3)
- Adafruit ANO wheel (#5001) and breakout (#5221)
- PCM5102A DAC board with a 3.5 mm jack
- 3.3 V microSD breakout and a FAT32 card
- 3.7 V LiPo, hookup wire, USB-C data cable
## Battery and charging
The T-Display charges the battery by itself whenever USB-C is connected.
- Use a protected single-cell 3.7 V LiPo, around 1100 mAh, with a 1.25 mm 2-pin plug.
- Check that the red wire matches the + marking on the board before plugging in. Reversed polarity can damage the board.
- Optional: put a small slide switch in the red wire. It must be on to charge.
- Don't use a puffy or damaged battery, and don't let the case crush it.
## Wiring
| From | T-Display pin |
|---|---|
| SD SCK / MISO / MOSI / CS | 25 / 27 / 26 / 33 |
| SD VCC, GND | 3V3, GND |
| ANO ENCA, ENCB | 21, 22 |
| ANO SW1 (center) | 13 |
| ANO SW3 (left) | 15 |
| ANO SW5 (right) | 2 |
| ANO COMA and COMB | GND |
| PCM5102A BCK / LCK / DIN | 17 / 32 / 12 |
| PCM5102A VIN, GND, SCK | 3V3, GND, GND |

If the board won't accept an upload, unplug the wire on pin 2 while flashing.

## Software
1. In Arduino IDE, install the **esp32** board package, version 2.0.17.
2. Install the **TFT_eSPI** library. In its `User_Setup_Select.h`, comment out the default setup and enable `Setup25_TTGO_T_Display.h`.
3. Install these from GitHub (Download ZIP, then Add .ZIP Library), all by pschatzmann: `ESP32-A2DP`, `arduino-audio-tools`, `arduino-libhelix`.
4. Select board **ESP32 Dev Module** and partition scheme **Huge APP**, then upload.

## Use
- Put MP3s in the card's top folder. They must be **44.1 kHz**, or they play at the wrong speed.
- Put headphones in pairing mode, then power on. Pick them from the list with the wheel and press center. It remembers them; hold center for 3 seconds to forget and scan again.
- Turn the wheel to browse. Center plays or pauses, left and right skip, the two buttons on the T-Display set volume (wheel up and down are no longer wired).
- For the headphone jack, hold wheel left while powering on. Otherwise it uses Bluetooth.

There is no case for this wiring yet.

## Old version
The original Arduino Nano code is kept in `V0/`.
