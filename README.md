# Vertical Name ID Card (Glyph ESP32-S3)

A wearable digital name badge built on the **Glyph ESP32-S3** and its built-in 160x80 ST7735 LCD. The name is shown as **upright letters stacked vertically** (A / N / I / S / H) and scrolls up or down the screen. You can also show a **picture or logo**. Everything can be changed from your phone over **WiFi** or **Bluetooth (BLE)**, with no re-flashing.

## Features

- Vertical stacked, upright letters that scroll up or down
- Image support: upload a photo or logo from your phone's browser
- Three display modes: name only, image only, or image then name on repeat
- Edit name, color, text size, speed, brightness and direction from a web page
- Bluetooth text commands (works with any BLE app, for example nRF Connect)
- Three on-board buttons: pause, change color, reverse direction
- All settings and the image are saved to flash and survive power-off

## Hardware

- Glyph ESP32-S3 board (ST7735 160x80 LCD, 3 buttons)
- USB-C data cable
- Optional: small LiPo battery or power bank to wear it

### Pin mapping

| Function        | GPIO |
|-----------------|------|
| LCD CS          | 21   |
| LCD DC          | 12   |
| LCD RST         | 42   |
| LCD MOSI        | 36   |
| LCD CLK         | 35   |
| LCD backlight   | 41   |
| Button bottom (SW4) | 39 |
| Button center (SW5) | 38 |
| Button top (SW6)    | 40 |

## Software setup

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) (2.x).
2. Add the ESP32 board package: in **File → Preferences**, add this to *Additional Boards Manager URLs*:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. In **Boards Manager**, install **esp32 by Espressif**.
4. In **Library Manager**, install:
   - **Adafruit GFX Library**
   - **Adafruit ST7735 and ST7789 Library**
5. WiFi, BLE, Preferences and LittleFS are included with the ESP32 core.

## Upload

1. Keep the sketch in a folder with the same name: `NameCardImage/NameCardImage.ino`.
2. Open it in the Arduino IDE.
3. Select **Tools → Board → ESP32S3 Dev Module**.
4. Set **USB CDC On Boot: Enabled**.
5. Select your port and click **Upload**.
6. If the port does not appear, hold **BOOT**, tap **RESET**, then release **BOOT**.

## Usage

### WiFi (web page)

1. On your phone, join the WiFi network **`NameCard`** (password **`12345678`**).
2. Open **http://192.168.4.1** in a browser. If the phone warns about no internet, stay connected.
3. Change the name, color, size, speed, brightness, direction and display mode, then tap **Update**.

### Adding an image

1. On the same web page, scroll to the **Image** section.
2. Choose a photo or logo. Pick *Fit whole image* or *Crop to fill*.
3. Check the preview, then tap **Upload image**.

The image is resized to 80x160 in your phone's browser and stored on the board. **Delete image** removes it.

### Display modes

| Mode | Behavior |
|------|----------|
| 0    | Name only |
| 1    | Image only |
| 2    | Image for a few seconds, then the name scrolls once, repeat |

### Bluetooth (BLE)

Connect to the device named **`NameCard`** with a BLE app such as **nRF Connect**. Write plain text commands to the characteristic `6e400002-b5a3-f393-e0a9-e50e24dcca9e` (service `6e400001-b5a3-f393-e0a9-e50e24dcca9e`).

| Command | Example | Description |
|---------|---------|-------------|
| `TEXT:` | `TEXT:Anish` | Set the name (up to 40 characters) |
| `COLOR:` | `COLOR:FF8800` | Text color as hex RRGGBB |
| `SPEED:` | `SPEED:15` | Milliseconds per step, 5 (fast) to 100 (slow) |
| `BRIGHT:` | `BRIGHT:80` | Backlight, 1 to 100 |
| `SIZE:` | `SIZE:5` | Text size, 1 to 7 |
| `DIR:` | `DIR:1` | 0 = scroll up, 1 = scroll down |
| `MODE:` | `MODE:2` | Display mode 0, 1 or 2 |
| `IMGSEC:` | `IMGSEC:5` | Seconds the image shows in mode 2 |

Images can only be uploaded over WiFi.

### Buttons

| Button | Action |
|--------|--------|
| Top    | Pause / resume |
| Center | Next color preset |
| Bottom | Reverse scroll direction |

## Troubleshooting

- **Blank screen:** swap the hardware SPI line for the software SPI constructor shown in the comment above the `tft` declaration in the sketch.
- **Colors inverted or picture shifted:** change `tft.invertDisplay(false)` to `true`.
- **Red and blue look swapped:** the sketch already compensates for this panel. If your panel differs, remove the swap in `render()` and in the upload script.
- **Letters too big or cut off:** use text size 5 or 6. The screen is 80 px wide.
- **Image upload fails:** stay connected to the `NameCard` WiFi, then retry. A wrong-sized file is rejected automatically.
- **Cannot see the BLE device:** make sure phone Bluetooth and location permissions are on, then rescan.

## Project structure

```
NameCardImage/
└── NameCardImage.ino   # full firmware (display, web UI, BLE, image storage)
README.md
```

## How it works

- The name is drawn letter by letter into an 80x160 off-screen buffer, then pushed to the display over hardware SPI.
- Uploaded images are converted to RGB565 in the browser, sent to the board and saved in LittleFS (`/img.bin`).
- Settings are stored with the ESP32 `Preferences` library.
- WiFi runs in access-point mode and BLE runs alongside it.

## Customizing

- Change the WiFi name and password with `AP_SSID` and `AP_PASS` at the top of the sketch.
- Change the color presets by editing the `presets[]` array.
- Change the default name by editing `nameText`.

## License

Add a license of your choice, for example MIT.

## Credits

Built for the Glyph ESP32-S3 with the Adafruit GFX and Adafruit ST7735 libraries.
