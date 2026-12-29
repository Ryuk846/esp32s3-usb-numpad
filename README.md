# esp32s3-usb-numpad

Wired 17-key USB numpad built with ESP-IDF and TinyUSB on the ESP32-S3 MCU and a simple Python GUI for LED control. Started as my Electrical Engineering senior design project, and I later rewrote the firmware. I am responsible for the firmware and the GUI.

![Demo: typing on the numpad and changing the LED visual from the GUI](docs/demo.gif)

## Features

- USB Full Speed, 1 kHz polling rate
- No ghosting, one diode per key
- Key matrix scan every 0.2 ms (5 kHz scan rate), driven by a hardware timer
- N-key rollover in the OS (6KRO in the BIOS)
- Per-key eager debounce, each key's state change is accepted immediately then 5 ms lockout
- 17 WS2812B LEDs: solid colors, rainbow chase, Num Lock indicator, turn off while the host sleeps
- Python GUI to change the LED visual, sent as a HID feature report over a separate settings interface
- Works in BIOS, a separate boot-protocol interface with automatic interface switching
- Remote wakeup, a key press wakes the host from sleep
- Reports sent only when something changes
- Lock-free sharing of state between `keyboard_task` and TinyUSB task using atomics

## Hardware

The schematic and PCB were designed by my teammate as part of our senior design project.

<img src="docs/images/pcb_bare.png" alt="Bare PCB" width="500">

- ESP32-S3 (specific dev board: ESP32-S3-DevKitC-1-N8)
- 17 keys in a 5 rows x 4 columns matrix, with one diode per key
- 17 WS2812B LEDs in a strip, one per key

### Pins

| Function | GPIO |
|---|---|
| LED strip DIN | 37 |
| Matrix rows 0-4 (top to bottom) | 14, 13, 12, 11, 10 |
| Matrix columns 0-3 (left to right) | 9, 46, 3, 8 |

## Build and flash

Requires [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32s3/) v6.0.2.

```
idf.py set-target esp32s3
idf.py build flash
```

Alternatively, use the ESP-IDF extension for VS Code. Set the device target to `esp32s3` before building.

## LED GUI

A small Python GUI for changing the LED visual (off, white, red, green, blue, or rainbow).

| macOS | Windows 11 | Ubuntu |
|---|---|---|
| ![LED GUI on macOS](docs/images/led_gui_macos.png) | ![LED GUI on Windows 11](docs/images/led_gui_windows.png) | ![LED GUI on Ubuntu](docs/images/led_gui_ubuntu.png) |

Requires Python 3 with tkinter ([install guide](https://tkdocs.com/tutorial/install.html)). From the root of the repo:

```
python3 -m venv .venv
source .venv/bin/activate
pip install hidapi
python tools/numpadGUI.py
```

On Windows, activate with `.venv\Scripts\activate` instead.

On Linux, install tkinter and venv first (Ubuntu: `sudo apt install python3-tk python3-venv`). The GUI also needs a udev rule, which gives the user permission to open the numpad. Create `/etc/udev/rules.d/70-numpad.rules` with:

```
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1209", ATTRS{idProduct}=="0001", TAG+="uaccess"
SUBSYSTEM=="usb", ATTR{idVendor}=="1209", ATTR{idProduct}=="0001", TAG+="uaccess"
```

Then reload the rules with `sudo udevadm control --reload-rules` and replug the numpad.

Tested on macOS 27.3.1, Windows 11, and Ubuntu 26.04 LTS.

## Configuration

- Pins: `main/board_pins.h`
- Debounce time: `DEBOUNCE_SCANS` in `main/debounce.h`
- Scan period: `KEYBOARD_SCAN_PERIOD_US` in `main/keyboard_task.c` (also changes the debounce time which is counted in scans)
- LED count, brightness, and timing: `main/leds.h`
- LED visual at power-on: `curr_visual` in `main/usb_hid.c`
- Key layout: `keymap` in `main/keymatrix.c`

## Architecture

```
gptimer -> keyboard_task: scan -> debounce -> build report -> USB
host (Num Lock, LED visual) -> TinyUSB task -> LED queue -> leds_task -> WS2812B
```

| Task | Core | Priority | Job |
|---|---|---|---|
| `keyboard_task` | 1 | 20 | Scan, debounce, build report, send |
| TinyUSB task | 0 | 20 | USB functionality and callbacks |
| `leds_task` | 0 | 2 | Display queued LED visual |

## Design notes

### Keymatrix concept

A matrix lets the firmware read 17 keys with 9 GPIOs (5 rows + 4 columns) instead of 17. The key matrix is scanned by setting a single column low at a time, then reading the voltage level of all rows to detect a press of a key on the column that's low. A row only reads low when the key connecting it to that column is pressed, as rows have pull-up resistors. This process is repeated in order from column 0 to column 3, until every key's state has been checked. This results in the raw key states, which is what `keymatrix_scan()` returns as a bitmap. For a more detailed explanation, see [How to make a keyboard - the matrix](https://komar.blog/posts/how-to-make-a-keyboard-the-matrix/).

### Three HID interfaces

| Interface | Purpose |
|---|---|
| `ITF_BOOT` | Standard boot keyboard, used in BIOS |
| `ITF_BITMAP` | N-key rollover keyboard, used by the OS |
| `ITF_SETTINGS` | LED visual, set by the GUI |

#### N-key rollover (`ITF_BITMAP`)

I wanted to support N-key rollover as the circuit was already designed for it. To do this I needed to provide an interface (`ITF_BITMAP`) that was able to send every key's state in one INPUT report. I made the choice of using a bitmap as opposed to sending the Usage ID of each key in an array which would have required 17 bytes as opposed to 17 bits. The typical modifier byte and reserved byte were also omitted as a numpad doesn't need them. These design choices resulted in the report being 3 bytes.

#### BIOS support (`ITF_BOOT`)

BIOS assumes a fixed 8-byte input report that `ITF_BITMAP` doesn't follow. I had two choices:
1. Separate Report ID for each input report (would be in `ITF_BITMAP`)
2. Separate interface for the BIOS (`ITF_BOOT`)

A USB `SET_PROTOCOL` request is how the device knows it's in BIOS. Every BIOS should send one, but not every one does. In case it's not sent, the failure mode is different depending on option 1 or 2. Using option 1, the BIOS parses an input report with a report ID (not expecting one) and reads the state offset by a byte (garbled input). Using option 2, the device keeps sending on the default interface instead of the boot interface, so the BIOS receives no input. Based on the safer failure mode, I chose option 2. The current interface being communicated on (`ITF_BOOT` or `ITF_BITMAP`) is handled with an atomic flag `boot_mode` set in TinyUSB task and read in `keyboard_task`.

#### LED settings (`ITF_SETTINGS`)

To configure the LED visual through a USB `SET_REPORT` request, I had a similar design choice of using either a Report ID on `ITF_BITMAP` or adding a third interface, `ITF_SETTINGS`. The Report ID choice was tested first, and resulted in an additional permission on macOS to seize the device (Input Monitoring permissions). This was because the macOS HID driver identifies the interface as a keyboard due to the `HID_USAGE_DESKTOP_KEYBOARD` associated with its collection and correctly assumes that it could monitor inputs. This led me to create a third interface, `ITF_SETTINGS`, with a vendor-defined usage page to allow the GUI to open the interface without the Input Monitoring permission.

### Report formats

| Report | Size | Layout |
|---|---|---|
| Boot input | 8 bytes | Modifiers byte, reserved byte, 6 keycode bytes |
| Bitmap input | 3 bytes | 17 key bits, 7 padding bits |
| Num Lock output (both keyboards) | 1 byte | Bit 0 = Num Lock |
| Settings feature | 1 byte | LED visual, 1 to 6 (`leds_visual_config_t`) |

Note: More than 6 keys on `ITF_BOOT` sends ErrorRollOver in all 6 slots.

### Core split

The ESP32-S3 has two cores. This enabled me to balance the workload across them. The scanning is done on core 1, USB and LED work on core 0. This split was chosen with the intent of preventing the scanning from being delayed by other tasks.

### Scan timing

In ESP-IDF, a FreeRTOS tick is 1 ms at its fastest. If I used `vTaskDelay()`, the scan rate could only match the USB Full Speed polling rate of 1000 Hz. I deliberately put `keyboard_task` on its own core to enable a higher scan rate. So I chose to use a hardware timer, ESP-IDF's GPTimer, to wake the `keyboard_task` up with a FreeRTOS direct-to-task notification, which FreeRTOS docs describe as a faster and lighter alternative to a binary semaphore.

I tested the runtime of an iteration of the scan loop (`keyboard_task`) and chose a scan rate with some margin for safety. The longest loop I measured was 132 µs, which fits in the 200 µs scan period I chose (see [Scan loop duration](#scan-loop-duration)).

### Debouncing

The debouncing mechanism and its timing can be a major source of input latency in keyboard firmware. I opted for eager debouncing, where a key's change is accepted immediately, followed by a 5 ms lockout, done per key. The other common approach waits for the key to settle before reporting it. With my chosen debouncing mechanism this means a user pressing a key will see their input registered faster, and not bottlenecked by whether a separate key was pressed.

The issue with eager debounce is that it's not tolerant to electrical noise. That's where good PCB design principles matter.

### Sharing state between cores

`keyboard_task` runs on core 1 and calls `usb_hid_send_keys()`, which sends the reports. The TinyUSB task runs on core 0, and its callbacks are where USB events and requests from the host are received (`SET_PROTOCOL`, mount, detach, etc). `usb_hid_send_keys()` relies on two variables written in those callbacks:

- `boot_mode`: whether the host selected the boot protocol, which decides the interface to send on
- `mount_count`: how many times the device has been mounted, so a remount can be detected

Both are atomic, written only by the TinyUSB task and only read by `keyboard_task`. Since reports are only sent on change, `keyboard_task` keeps local copies of the keys, `boot_mode`, and `mount_count` from the last report sent. If any of them differ from the current values, it sends a new report.

The issue with this approach is that the shared state could change right after `keyboard_task` reads it, so a report can be sent on the wrong interface. When that happens, the local copies hold the old values, so the next scan (`KEYBOARD_SCAN_PERIOD_US`, 0.2 ms later) detects the difference and sends the current keys on the correct interface.

I considered using a mutex to prevent this. `usb_hid_send_keys()` would have to hold the mutex from the point of reading the shared state until the send is done, including the call to `tud_hid_n_report()`, which can block. Of course the TinyUSB callbacks would need the same mutex, so the TinyUSB task can be delayed by `usb_hid_send_keys()`, and `keyboard_task` could be delayed by a callback. That goes against my reason for running scanning on its own core (to prevent another task from delaying the scan). I chose atomics because neither task has to wait for the other to access the shared state.

### LED task and queue

As resume events, suspend events, and `SET_REPORT` requests are handled in TinyUSB callbacks, I needed to change the LED visual from the TinyUSB task. Before sending a new frame, the firmware does a blocking check that the last RMT transmission has finished. To not block the TinyUSB task, I created a statically allocated FreeRTOS queue to handle LED changes in a non-blocking way. The `leds_set_*` functions send the change to the queue, and `leds_task` receives and processes it.

## Testing

### Scan loop duration

Time for one `keyboard_task` loop (scan, debounce, send) at a 5 kHz scan rate (200 µs period) and 240 MHz CPU frequency, measured with `esp_timer_get_time()` over 100 seconds:

| Loop | Loops measured | Average | Max |
|---|---|---|---|
| Keys unchanged | 499,006 | 26 µs | 132 µs |
| Keys changed | 994 | 33 µs | 91 µs |

### Correct operation checks

- Every key sends the right input
- No double presses from switch bounce
- Num Lock LED follows the host
- LEDs turn off during sleep and come back on wake
- Typing still works after going from BIOS to the OS
- Can be unplugged and replugged, even with a key held down
- macOS 27.3.1, Windows 11, and Ubuntu 26.04 LTS all enumerate it and read the correct report descriptors
- Inputs are registered in BIOS
- A key press wakes a sleeping host
- The GUI works on macOS 27.3.1, Windows 11, and Ubuntu 26.04 LTS
- All keys can be held at once (NKRO)

## Known limitations

- The USB ID `0x1209:0x0001` (VID, PID) is a [pid.codes](https://pid.codes/1209/0001/) test ID. It isn't unique to my numpad project, so it shouldn't be used outside of testing.
- BIOS functionality relies on a `SET_PROTOCOL` USB request from the BIOS. If it's never sent, the numpad doesn't work in that BIOS.
- The firmware doesn't save the LED visual to flash, so it goes back to the default after a power cycle.
- The GUI is relatively simple. It only sets the LED visual, can't read the current one, and doesn't offer key remapping.
- The numpad is limited to USB Full Speed (1 kHz polling rate). USB High Speed (up to 8 kHz) would require a different MCU with a High Speed USB controller, and a PCB redesign.

## Project structure

```
main/
  main.c                  Startup
  board_pins.h            Pin assignments
  keyboard_task.c / .h    Timer and keyboard task
  keymatrix.c / .h        Matrix scan
  debounce.c / .h         Per-key debounce
  hid_reports.c / .h      Report builders
  usb_hid.c / .h          USB setup, callbacks, sending
  usb_descriptors.c / .h  USB descriptors
  leds.c / .h             LED task
  CMakeLists.txt
  idf_component.yml
tools/
  numpadGUI.py            LED GUI
docs/
  demo.gif                Demo recording
  images/
    pcb_bare.png          Bare PCB
    led_gui_macos.png     LED GUI on macOS
    led_gui_windows.png   LED GUI on Windows 11
    led_gui_ubuntu.png    LED GUI on Ubuntu
CMakeLists.txt
dependencies.lock
sdkconfig.defaults
LICENSE
```

## References

- [USB 2.0 Specification](https://www.usb.org/document-library/usb-20-specification)
- [USB Device Class Definition for HID 1.11](https://www.usb.org/document-library/device-class-definition-hid-111)
- [HID Usage Tables 1.7](https://www.usb.org/document-library/hid-usage-tables-17)
- [USB in a NutShell](https://www.beyondlogic.org/usbnutshell/usb1.shtml)
- [WS2812B V5 datasheet](https://learn.watterott.com/kb/ws281x/WS2812B-v5.pdf)
- [ESP-IDF v6.0.2 Programming Guide](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32s3/): GPTimer, Dedicated GPIO, RMT
- [TinyUSB](https://github.com/hathach/tinyusb) 0.21.0 and [esp_tinyusb](https://components.espressif.com/components/espressif/esp_tinyusb) 2.4.0
- [How to make a keyboard - the matrix](https://komar.blog/posts/how-to-make-a-keyboard-the-matrix/) (komar's blog)
- [hidapi for Python](https://github.com/trezor/cython-hidapi)
- The HSV to RGB function in `main/leds.c` is adapted from the ESP-IDF v6.0.2 `led_strip` example (Unlicense OR CC0-1.0).

## License

The firmware and GUI are MIT licensed, see [LICENSE](LICENSE). The schematic and PCB design is my teammate's work. It isn't included in this repo or covered by this license.

## Author

Armin Samaei
