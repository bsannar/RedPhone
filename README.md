# RedPhone

An old telephone converted into a standalone message recording and playback machine, built on an ESP32.

> **Status:** component testing. The firmware in `src/main.cpp` is a test bench with a serial menu, not the final application.

## Hardware

- **ESP32 DevKit, 30-pin, classic ESP32.** USB-serial is a CP2102 and shows up as **COM3**.
- **Handset:** 4 wires, earpiece and microphone.
- **Hook switch:** 2 black wires.
- **Ringer:** a small speaker (red and black wires).
- **SD card module:** 6 pins (CS, SCK, MOSI, MISO, VCC, GND).

## Wiring

| Part | Wire / pin | ESP32 pin | Notes |
|---|---|---|---|
| Hook switch | Black #1 | D27 | Internal pull-up |
| | Black #2 | GND | |
| Earpiece | Green | D25 (DAC1) | Through a 100 Ω resistor |
| | Yellow | GND | |
| Microphone | Black | D34 (ADC) | Plus 2.2 kΩ from 3V3 to this point (test circuit only) |
| | Red | GND | |
| Speaker / ringer | Red | D26 (DAC2) | Through a 100 Ω resistor |
| | Black | GND | |
| SD module | CS | D5 | |
| | SCK | D18 | |
| | MOSI | D23 | |
| | MISO | D19 | |
| | VCC | see SD card status | |
| | GND | GND | |

**The handset does not use the standard color pairing.** Measured with the board's ohmmeter command:

- **Green–yellow, about 155 Ω:** earpiece
- **Black–red, about 926 Ω:** microphone (probably dynamic)

The usual convention (red/green and black/yellow) is wrong for this handset.

## Component status

| Part | Status |
|---|---|
| Hook switch | ✅ Works. Closed (LOW) = on hook, open (HIGH) = off hook. |
| Earpiece | ✅ Works. Plays tones and the jingle. |
| Speaker / ringer | ✅ Works, but quietly, because it's driven straight from the DAC through 100 Ω. |
| Microphone | ⚠️ Connected and biased correctly (rests at about 1.0V), but its signal is below the ADC noise floor. Needs a preamp. |
| SD card | ❌ Not detected at 4 MHz, 1 MHz or 400 kHz. The module most likely needs 5V. |

## Getting started

Requires Python with PlatformIO (`python -m pip install --user platformio`).

```
python -m platformio run -t upload      # build and flash
python -m platformio device monitor     # open serial monitor (115200), Ctrl+C to exit
```

If the upload stalls at "Connecting...", hold the **BOOT** button on the board. If it fails partway through, reseat the USB cable and try again. Some USB cables are charge-only and won't connect at all.

### Test bench commands

Type these in the serial monitor:

| Key | Action |
|---|---|
| `h` | Show hook switch state (changes are also reported automatically) |
| `s` | SD card test: detect, write, read back, delete |
| `e` | 440 Hz tone on the earpiece |
| `r` | 880 Hz tone on the speaker / ringer |
| `j` | Play a jingle on the earpiece |
| `m` | Microphone level for 5 seconds (peak-to-peak and resting level) |
| `o` | Ohmmeter: resistance of whatever is connected between D34 and GND (uses the 2.2 kΩ pull-up) |
| `?` | Help |

## Next steps

1. **SD card power.** Most 6-pin modules have a regulator and need about 5V on VCC. When the board is powered over USB, the **VIN** pin supplies about 5V, so try VCC → VIN before buying a separate regulator. If the final build won't run from USB, use a 3.3V-only breakout or a separate 5V supply. Cards must be 32 GB or smaller, formatted FAT32.
2. **Microphone preamp.** Choose one:
   - Keep the original mic and add a preamp of about 100× (for example a MAX9814, or an op-amp or transistor stage).
   - Replace the mic with an INMP441 I2S digital mic hidden in the handset. This gives the best recording quality and the simplest wiring.
3. **Speaker amplifier** for proper ringing volume, for example a MAX98357A (I2S) or a PAM8302.
4. **Decide on power:** USB, battery, or wall adapter. This affects the SD module choice.
5. **Design the application:** recording and playback behaviour, file format, and the user flow on lifting the handset. Details to come.
