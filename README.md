# Game Bot

A pocket-sized robot pet with animated eyes, built on an ESP32-C3 SuperMini, a small OLED screen and
one touch sensor. Everything runs on the device: no Wi-Fi, no phone, no account.

- **It hatches.** The first time it's switched on there is a heartbeat in the dark, then an egg. Tap it three times and Game Bot pops out and says hi.
- **It likes being petted.** Touch its head for happy eyes. Keep holding and they turn into beating hearts.
- **It has moods.** Eleven of them, from curious to grumpy. It grows fond of you with petting, gets lonely after half a minute alone, and sometimes wakes up in a bad mood.
- **It has habits.** It looks around, sneezes, yawns, gets hiccups, dances, chases a fly until it's dizzy, and says small things in a speech bubble.
- **It sleeps.** Sleepy after 1 minute alone, asleep after 1.5, switched off after 2. A pet wakes it.
- **It remembers.** Pets, best scores and the notes you've found are saved in flash, so they survive a power cut.
- **It plays.** Seven one-touch games: *Skip rope*, *Cake stack*, *Fly Bot*, *Pour drink*, *Sneak up*,
  *Fishing* and *Moon hop*.

## Controls

There is one input, the touch pad, so everything is a tap, a few taps or a hold. A dot appears under
the eyes for each tap, so you can see it counting.

| Touch | What happens |
| --- | --- |
| Touch | Happy eyes |
| Hold 2 s | Heart eyes, and a counter that ticks up to 20 hearts and then bursts across the screen |
| Hold 6 s or more | It melts: hearts, then content sleepy eyes |
| 2 taps | A note. Half the time it's a new one, with how many you've found ("new note! 13/60") |
| 3 taps | Games: tap for the next one, hold to play |
| 7 taps | "Reset?": hold 3 s to wipe its memory and switch off, or let go to cancel |
| 9 taps | Battery check: its voltage and about how full it is |

Four taps count as three and eight as seven. Five and six do nothing on purpose, so a few taps too
many don't end up on reset.

| Game | How to play |
| --- | --- |
| Skip rope | Tap to jump as the rope comes round. It speeds up with every jump. |
| Cake stack | Tap to drop each layer. Whatever hangs over the edge is cut off. |
| Fly Bot | Tap to flap through the gaps in the walls. |
| Pour drink | Hold to pour up to the line, let go to stop. Game Bot reacts to every glass. |
| Sneak up | Hold to tiptoe to the cookie, let go before Game Bot opens its eyes. |
| Fishing | Tap when the float goes under. Hold to reel in, let go before the line snaps. |
| Moon hop | Hold to charge a jump, let go to leap to the next moon. The middle scores double. |

## Try it in the browser

Open `preview/index.html` in any modern browser. There is nothing to install, and it works offline.
Press and hold the screen (or Space) to pet it.

The preview is a JavaScript version of the eyes and moods, drawn with a port of the Adafruit GFX
routines so shapes land on the same pixels as on the OLED. It runs faster than the device (off after
40 seconds instead of 2 minutes) and leaves out the hatching, notes, memory,
speech bubbles and some of the habits. Of the games it has *Skip rope*, with the same rules, speed and
pixels as on the device.

## Parts

| Part | Notes |
| --- | --- |
| **ESP32-C3 SuperMini** | The brain, with USB-C for uploading. |
| **1.3" OLED, 128×64, I2C, 4 pins** | The face. These use the SH1106 chip, which the firmware expects. A 0.96" SSD1306 works by setting `OLED_SH1106` to `0`. |
| **TTP223 touch module** | The touch pad. Works through a thin plastic shell. |
| **3.7 V LiPo with a protection board** | Planned around a 1000 mAh cell. Check that it allows your charger's current. |
| **TP4056 charging board, 6-pad kind** | The kind with OUT+ and OUT−, which adds battery protection. |
| On/off switch | One that stays in position. |
| 2 × 100 kΩ resistors | Optional: lets Game Bot read its own battery. |
| Wire, perfboard, soldering iron, multimeter | |

## Wiring

```
OLED:       GND → G     VCC → 3.3   SCL → GPIO6   SDA → GPIO5
TTP223:     GND → G     VCC → 3.3   I/O → GPIO0   (also labelled OUT or SIG)
Battery:    5V pin → 100k → GPIO4 → 100k → G      (optional)
```

- **Read the labels on each module.** Some OLEDs swap the order of GND and VCC. VCC goes to 3.3, never 5V.
- Leave GPIO 2, 8 and 9 free: they decide how the chip boots, 8 also drives the blue LED and 9 is the BOOT button.
- The touch sensor has to be on GPIO 0 to 5, the only pins that can wake a sleeping C3.

### Power

```
LiPo +  ──► charging board B+
LiPo −  ──► charging board B−
charging board OUT+ ──► on/off switch ──► SuperMini 5V pin
charging board OUT− ────────────────────► SuperMini G
```

- **Never connect USB to the SuperMini while the battery switch is on.** The board can't choose between two power sources.
- **Check the charge current.** Most TP4056 boards charge at 1 A, which is too fast for a small cell. The resistor marked R3 or PROG sets it: 1.2 kΩ is 1 A, 2.4 kΩ is 500 mA, 3 kΩ is 400 mA.
- Check the battery's polarity with a multimeter before soldering. Wire colours aren't always right.

With the two resistors fitted, the battery becomes part of the pet. It says it's hungry at about 20%,
starving at 15%, and switches itself off at 10% so the cell is never run flat. It says "nom nom nom"
when the charger goes in and asks to be unplugged at about 80%, which is kinder to a lithium cell than
keeping it full.

## Build and upload

1. Install [Arduino IDE 2](https://www.arduino.cc/en/software).
2. In **File → Preferences → Additional boards manager URLs**, add `https://espressif.github.io/arduino-esp32/package_esp32_index.json`.
3. In **Boards Manager**, install **esp32 by Espressif Systems** (built with 3.3.1).
4. In **Library Manager**, install **Adafruit SSD1306** with all its dependencies.
5. Switch the battery off, then plug in the SuperMini with a USB data cable.
6. Open `firmware/game_bot/game_bot.ino`, pick **Nologo ESP32C3 Super Mini** and its port, and upload.
7. Open the Serial Monitor at 115200 baud. It reports the board and the screen, and lists the test commands (`?` shows them again).

If no port shows up, Game Bot is probably asleep: pet it, or hold **BOOT**, tap **RST** and let go of BOOT.

To change what it says, edit `Words.h` and `Notes.h`.

### Other boards

The same sketch builds for two more boards, and `Board.h` switches the pins by itself. Both use a push
button to GND to wake up.

| Board | SDA | SCL | Touch | Button |
| --- | --- | --- | --- | --- |
| Seeed XIAO ESP32S3 | D4 | D5 | D0 | D1 |
| AI Thinker ESP32-CAM | IO14 | IO15 | IO13 | IO2 |

## Troubleshooting

| What you see | Likely cause |
| --- | --- |
| Blank screen, serial says *OLED not found* | A loose wire, or SDA and SCL swapped. |
| Screen found, but dark, noisy or shifted | Wrong screen chip: flip `OLED_SH1106` at the top of the sketch. |
| Petting does nothing | Send `t` in the Serial Monitor to see what the touch module reports. |
| Always happy, never sleeps | The touch module is resting on metal or a wire. |
| No port, or the upload fails | A charge-only cable, or Game Bot is asleep. |

## What has been tested

| | |
| --- | --- |
| Compiles | ESP32-C3 SuperMini, XIAO ESP32S3 and ESP32-CAM |
| Run on hardware, in an earlier build | Eyes, petting, the first four games and saved memory on a C3 SuperMini with a 1.3" OLED, powered over USB |
| Measured on that build | 35 to 37 frames per second, about 283 KB of 315 KB heap free |
| Not run on hardware yet | This exact version, the three newest games (Sneak up, Fishing, Moon hop), and the other two boards |
| Not tested yet | Battery level, charging, the hunger messages and life on one charge |

## How it's built

| File | What it does |
| --- | --- |
| `game_bot.ino` | Hardware setup, touch, deep sleep and waking, serial commands |
| `Eyes.h` | Draws the eyes. Springs drive size and gaze, so motion has a little overshoot; eyelids are black shapes over each eye. |
| `Brain.h` | Decides the mood and where to look |
| `Extras.h` | Tap gestures, saved memory, hatching, notes and the games |
| `Words.h`, `Notes.h` | Everything Game Bot says |
| `Battery.h` | Works out charge level and charging from the voltage alone |
| `Sh1106.h` | A small screen driver that sends only the parts of the picture that changed |
| `Board.h` | Pins for each board |
| `preview/` | The browser version |

A few choices worth pointing out:

- **Fixed-step physics.** The eyes and the games advance in 10 ms steps, so they behave the same at any frame rate.
- **Sending less.** The screen is split into 16 pieces and only changed ones go over I2C.
- **Forgiving touch.** Touch pads drop out for a moment while held, so a short gap still counts as the same touch, and slow taps still belong to the same burst.

## Ideas for later

- Bring the other games and the notes to the browser preview.
- A tiny buzzer for chirps and purrs.
