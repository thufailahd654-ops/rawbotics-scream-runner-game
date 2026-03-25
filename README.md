# rawbotics-scream-runner-game
A side-scrolling runner game for ESP32 + SSD1306 OLED, controlled entirely by your voice using a sound sensor.

# Scream Runner 🎮

A fully playable side-scrolling runner game built on ESP32 with a 128x64 OLED display.
No buttons. No joystick. You scream to jump.

## How it works
The game uses a sound sensor (DO pin only) as the sole input.
Hold your voice → stickman rises
Release → gravity pulls it down
Short sound = low jump, long sound = high jump

## Features
- Animated side-view stickman with 8-frame running cycle
- Small and tall brick obstacles
- Difficulty scales automatically as score increases
- High score saved to EEPROM (survives power off)
- Start and restart by voice only

## Hardware
- ESP32
- SSD1306 OLED 128x64 (I2C)
- Sound sensor module (DO pin only, AO not needed)

## Libraries
- Adafruit SSD1306
- Adafruit GFX
- EEPROM (built-in)

## Wiring
. Component        . ESP32 Pin 

• OLED SDA         -> GPIO 21   
• OLED SCL         -> GPIO 22   
• Sound Sensor DO  -> GPIO 35   
