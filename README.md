# Unbent: dock code

Unbent is a floor dock that helps people who can't bend down put their shoes on and take them off. You step into a shoe that waits open in the dock. A pressure sensor under the heel feels your foot, a motor head comes down onto a small worm-gear reel on the shoe's tongue and winds the laces tight, then the head lifts away and a shoehorn lifts out of the heel so you can walk off. To take the shoe off, you step back in and the same motor runs backward to let the laces out. Shoes on, no bending.

This repo holds the code that runs the dock: the Arduino firmware, a web page to control it from a laptop, and a phone remote app.

Full 3D model in Fusion 360: https://a360.co/49HEGIK

## Folders

| Folder | What it is |
| --- | --- |
| `firmware/unbent_ble/` | **Final firmware.** Runs the full put-on and take-off cycles with three steppers, over USB or Bluetooth. |
| `web/` | `unbent_control.html`, a one-file control page that talks to the dock over USB (Web Serial). |
| `phone-app/` | Unbent Remote, an Expo (React Native) app that sends the same commands over Bluetooth. |
| `docs/` | Breadboard wiring picture. |
| `firmware/unbent_nano/` | Earlier bench-test sketch from the servo version of the dock. |
| `firmware/sensor_test/` | Small sketch that only tests the pressure sensor. |

## Hardware

- Arduino Nano 33 BLE Sense Rev2 (3.3 V board)
- 3 × 28BYJ-48 5 V stepper motors, each on a ULN2003 driver board
  - **Reel motor** turns the worm on the shoe, which winds the laces (5:1, self-locking)
  - **Motor lift** winds a string that raises and lowers the reel motor on parallel arms
  - **Shoehorn** drives the parallel arms that lift the shoehorn out of the heel
- Force-sensitive resistor (FSR) under the heel
- Breadboard, jumper wires, and a USB power bank for the motors

## Wiring

| Part | Part pin | Nano pin |
| --- | --- | --- |
| Heel sensor (FSR) | one leg | A0 |
| Heel sensor (FSR) | other leg | GND |
| Reel motor driver (board 1) | IN1, IN2, IN3, IN4 | D4, D5, D6, D7 |
| Motor lift driver (board 2) | IN1, IN2, IN3, IN4 | D8, D10, D11, D12 |
| Shoehorn driver (board 3) | IN1, IN2, IN3, IN4 | A1, A2, A3, A4 |
| All 3 driver boards | + / − | 5 V supply + / GND |

Put the jumper cap on all three driver boards. `docs/breadboard_wiring.png` shows where each wire goes on the breadboard.

The sensor needs no resistor. The sketch turns on the Nano's built-in pull-up, so the sensor reads as pressed or not pressed. With a 10k resistor (sensor between 3.3V and A0, resistor from A0 to GND), set `HAVE_RESISTOR = true` to get a 0 to 1023 force reading instead. Never connect 5V to A0 or any other signal pin. This board runs on 3.3 V.

### Power

The three motors need their own 5 V supply. Power the driver boards from a USB power bank through a cut USB cable, and join its GND to the Nano's GND. The Nano itself runs from the laptop's USB. The Nano's 5V pin is only fine for testing one motor at a time.

## Setup

1. Install the Arduino IDE.
2. In the Boards Manager, install **Arduino Mbed OS Nano Boards**. In the Library Manager, install **ArduinoBLE**.
3. Choose **Tools > Board > Arduino Nano 33 BLE**.
4. Open `firmware/unbent_ble/unbent_ble.ino` and click Upload.

If the upload fails, double-press the white reset button on the Nano and upload again.

## Commands

Open the Serial Monitor at **115200 baud** with the line ending set to **Newline**, or use the web page or the phone app. They all send the same commands.

Set up once:

| Command | What it does |
| --- | --- |
| `k` | Calibrate the heel sensor (empty shoe first, then with your foot in) |
| `y` | Sets zero for the shoehorn, with its blade down in the shoe |
| `u80` | Degrees from shoehorn down to up (80 is about 51 mm) |
| `z` | Sets zero for the motor head, resting on the reel with the string just slack |
| `h0.35` | Lift spool turns from resting to raised |
| `l0.1` | Extra unwind when lowering, so the string goes slack |
| `g7` | Reel motor turns to tighten (about 10 mm of lace per turn) |

Use:

| Command | What it does |
| --- | --- |
| `c1` | One full cycle: foot in, head down, tighten, head up, shoehorn up, foot out, shoehorn down |
| `c10` | 10 cycles in a row. Lines starting with `CSV` are test data |
| `f` | Take-off cycle: wait for the heel, loosen, lift away |
| `o` | Loosen now. Lets out exactly what was tightened |
| `e` | Laces are loose now (resets the wound count) |
| `x` | Stop whatever is running |

Test one part at a time:

| Command | What it does |
| --- | --- |
| `r` | Print the heel sensor reading for 10 seconds |
| `t1` / `t-1` | Reel motor 1 turn tighter / looser |
| `m0.2` / `m-0.2` | Raise / lower the motor head |
| `s10` / `s-10` | Shoehorn 10° up / down |
| `p` | Show all positions |
| `v1200` | Stepper speed, time per half step in µs (800 fastest to 4000 slowest, 900 default) |

The dock remembers how many turns it tightened, so loosening lets out exactly that much. The worm gear holds the laces tight with the power off.

## Web page

Open `web/unbent_control.html` in Chrome or Edge, click **Connect the dock** and pick the Nano's USB port. It has three big buttons (**Put shoe on**, **Take shoe off**, **Stop**), an **Adjust** panel for small moves, a guided heel sensor setup and a **Run 10 times** test. **Try it without the dock** shows how the page works with nothing plugged in. Nothing needs installing.

## Phone app

Over Bluetooth the dock shows up as **Unbent**. `phone-app/SETUP.md` explains how to build the app onto an iPhone or Android phone.

## Sensor test

Upload `firmware/sensor_test/sensor_test.ino` and open the Serial Monitor at 115200 baud. Press the sensor firmly: the orange "L" LED lights up and it prints `PRESSED`. Use **Tools > Serial Plotter** to see the presses as a graph.
