# Smart Garage

A small parking garage with 5 slots. An ESP32-CAM reads a QR card at the gate and sends the code to the main ESP32 over Wi-Fi. If the card is known, the gate opens and the slot is marked taken. Scanning the same card again on the way out frees the slot.

## Parts

- ESP32
- ESP32-CAM (AI-Thinker)
- SG90 servo for the gate
- SSD1306 OLED screen
- Green and red LEDs
- Buzzer

## Wiring

| Part | ESP32 pin |
|---|---|
| Servo | GPIO18 |
| OLED SDA / SCL | GPIO21 / GPIO22 |
| Green / red LED | GPIO25 / GPIO26 |
| Buzzer | GPIO27 |

Both boards run from a 5V supply with a common ground. The OLED takes 3.3V.

## How it works

The main ESP32 creates its own Wi-Fi network called `SmartGarage`. The camera board joins it and sends each scanned code to `/scan?code=A1`. Cards are `A1` to `A5`, one per slot. Unknown cards are rejected with the red LED and buzzer. A status page at the board's IP shows which slots are free.

## Photos
![garage](garage-top.jpg)
![front](garage-front.jpg)
![phi](garage-phi.jpg)

## Wiring diagram
![wiring](wiring.jpg)
