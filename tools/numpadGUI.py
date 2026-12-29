"""
numpadGUI.py
Small GUI to change the numpad's LED visual (sends a feature report to ITF_SETTINGS)
Requires: hidapi, tkinter
Author: Armin Samaei
"""
import tkinter as tk
import hid

VID = 0x1209
PID = 0x0001
ITF_SETTINGS = 2

# Same numbers as leds_visual_config_t in leds.h
VISUALS = {
    "Off": 1,
    "White": 2,
    "Red": 3,
    "Green": 4,
    "Blue": 5,
    "Rainbow": 6,
}

def find_numpad():
    """Return the path of the settings interface, or None if it isn't plugged in."""
    for d in hid.enumerate(VID, PID):
        if d["interface_number"] == ITF_SETTINGS:
            return d["path"]
    return None

def send_visual(visual):
    """Open the numpad, send one feature report, and close it."""
    path = find_numpad()
    if path is None:
        raise OSError("Numpad not found")

    h = hid.device()
    h.open_path(path)
    try:
        if h.send_feature_report([0x00, visual]) < 0:
            raise OSError(h.error())
    finally:
        h.close()

def on_click(name, visual):
    try:
        send_visual(visual)
        status.set(f"Set to {name}")
    except OSError as e:
        status.set(f"Error: {e}")

root = tk.Tk()
root.title("Numpad LEDs")

for name, visual in VISUALS.items():
    button = tk.Button(root, text=name, width=20, pady=5,
                       command=lambda n=name, v=visual: on_click(n, v))
    button.pack(padx=20, pady=1)

status = tk.StringVar(value="Pick a visual")
tk.Label(root, textvariable=status).pack(pady=10)

# Center window
root.update_idletasks()
x = (root.winfo_screenwidth() - root.winfo_reqwidth()) // 2
y = (root.winfo_screenheight() - root.winfo_reqheight()) // 2
root.geometry(f"+{x}+{y}")

root.mainloop()
