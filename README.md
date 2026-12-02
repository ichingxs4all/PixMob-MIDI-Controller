# PixMob-MIDI-Controller
MIDI controller for the PixMob wristband

IR led transmitter is on Pin 5

I've written PixMobMidi.ino, which changes the wristband color based on MIDI control change messages. It uses the FortySevenEffects "MIDI Library" for input and IRremote for the IR output. I checked the color encoder again against your original codes and it still matches. I couldn't compile the full sketch with the two libraries or test it on hardware.

CC map (it listens on all channels by default; the numbers are constants at the top):

CC	Function
20 / 21 / 22	Red / Green / Blue (0–127 is scaled to the wristband's 0–252 range)
23	Picks one of 16 preset colors (red, orange, yellow, cyan, purple and so on)
24	Flash: any value above 0 sends the current color once
25	Hold: 64 or higher keeps re-sending the color so it stays lit; below 64 turns that off
26	Auto-send: 64 or higher (the default) sends every color change right away; below 64 sends only on Flash or in Hold mode

Things to know:

Hold matters. A wristband only shows a color for about 0.4 seconds after each signal. For a steady color, turn Hold on (CC 25 at 127) and the sketch re-sends it every 250 ms.
Fast knob turns are throttled. Each IR signal takes about 27 ms to send. The sketch sends at most once every 40 ms and always uses the latest value.
MIDI input goes on the board's serial RX pin, which is pin 0 on an Uno or Nano. Unplug MIDI while you upload. If you'd rather send MIDI over USB from a computer, a board with native USB (Leonardo, Micro or Pro Micro) can do that with a small change. I can make that version if you want


I've made PixMobMidiUSB.ino for the Leonardo. When you plug it in, your computer sees it as a USB MIDI device called "Arduino Leonardo," so you don't need a MIDI circuit. The CC map and behavior are the same as the previous version, and the color encoder still matches your original codes. I couldn't compile the full sketch with the libraries or test it on a Leonardo.

Libraries to install (Library Manager):

MIDI Library (FortySevenEffects)
USB-MIDI by lathoub. It also installs Arduino's MIDIUSB library. It lets the MIDI Library's code run over USB instead of a serial pin.
IRremote

Using it: pick "Arduino Leonardo" as a MIDI output in your DAW or controller software. Set up knobs for CC 20, 21 and 22 (red, green, blue), or CC 23 for the 16 preset colors. Send CC 25 at 127 to keep the color lit.