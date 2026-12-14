# LOCI + USB-MIDI keyboard

*Créé le 2026-12-09 by GliouCNR©70 — English translation of [MIDI.fr.md](MIDI.fr.md) (version française)*

This `midi` branch of the LOCI 0.3.1 firmware lets you play a real Oric with
a USB-MIDI keyboard (Arturia KeyStep 32, Akai LPK25 Wireless, Yamaha
reface DX…) plugged into the LOCI's USB-C port. It is made for the
`clavier-midi` program (Programmes-Oric repository).

## What the firmware does

- LOCI already emulates a 6551 ACIA at `$0380-$0383` (data, status,
  command, control). Until now it only attached to a USB modem (CDC).
- When **no modem** is plugged in, it now attaches to the **first USB-MIDI
  keyboard** found (directly or behind a hub). The modem keeps priority.
- Keyboard → Oric: USB-MIDI packets (4 bytes) are turned back into a plain
  MIDI byte stream, read at `$0380` (bit 3 of `$0381` = byte received).
  SysEx messages go through (identity reply).
- Oric → keyboard: bytes written at `$0380` (bit 4 of `$0381` = ready) are
  grouped into messages and sent as USB-MIDI packets. A keyboard with no
  MIDI input drops them without blocking the Oric.
- As with the modem, nothing goes through until the Oric sets DTR (bit 0
  of `$0382`). The baud rate setting is ignored in MIDI mode.
- Only MIDI cable 0 of the keyboard is read.
- In the LOCI monitor, the `status` command shows the keyboard:
  `MIDI 1 in 1 out`.
- **Keyboard name.** When a keyboard is mounted, LOCI reads its USB
  "manufacturer" and "product" strings and makes an upper-case name of at
  most 29 characters (for example `AKAI LPK25 WIRELESS`), the name Logic
  shows on a Mac. When the Oric sends a MIDI Identity Request
  (`F0 7E xx 06 01 F7`), LOCI forwards it to the keyboard as before, and
  also inserts `F0 7D 4E 41 4D 45 <name> F7` into the received stream
  (`7D` = non-commercial manufacturer ID, `4E 41 4D 45` = `NAME` in ASCII).
  It waits until it is between two keyboard messages to do so. A program
  that doesn't know this message ignores it like any other SysEx. The ACIA
  receive buffer grows from 32 to 64 bytes so the name fits.

Changed files: `src/mia/oric/acia.c`, `src/mia/main.c` (calls
`midi_task()`), `src/mia/usb/midi.c|h` (new), `src/mia/tusb_config.h`,
`src/CMakeLists.txt`, and the `src/usb_midi_host/` driver (copy of
github.com/rppicomidi/usb_midi_host, MIT licence), added through TinyUSB's
`usbh_app_driver_get_cb` hook.

## Flashing LOCI (from the LOCI manual)

Any computer will do (Mac, Windows, Linux): flashing is just copying a file
onto a drive. After that, the keyboard plugs straight into LOCI, with no
computer.

1. Unplug LOCI from the Oric and from any USB device.
2. Plug the USB-C cable into the computer first.
3. Hold down LOCI's **Firmware** button (the hidden one).
4. Plug LOCI into the USB-C cable.
5. Release the button: the LOCI LED is off.
6. An `RPI-RP2` drive appears on the computer: copy the `.uf2` file onto it.
7. When the LED comes back on, it's done. Unplug the cable and put LOCI back
   on the Oric.

To go back to the official firmware, use the same steps with the official
`.uf2`.

About distribution (2026-12-14): Sodiumlightbaby, author of LOCI and of
the LOCI ROM, agreed to forks and to the distribution of builds, LOCI ROM
included. The diagnostic ROM (`test108k.rom`, booted by holding the LOCI
button) is by **Mike Brown**, who also agreed to its inclusion, unchanged,
on the condition of linking to its original home, with the project, its
source and its documentation:
https://oric.signal11.org.uk/html/diagrom.htm

The distributed `.uf2` is therefore the full one,
`loci-firmware-0.3.1-midi-name-20261214.uf2` (379 392 bytes): LOCI ROM,
Mike Brown's diagnostic ROM and USB-MIDI. See "Building" below.

## Step by step: USB stick first, then the keyboard

This is the method used for all the tests on a real Oric. It needs no USB
hub.

1. Copy `clavier-midi.tap` (or `clavier-midi-c.tap`, the C version) onto a
   USB stick.
2. Plug the stick into LOCI's USB-C port (with an adapter if the stick is
   USB-A), with no keyboard and no hub.
3. Switch the Oric on, choose the tape in the LOCI menu and load it as
   usual. The program starts by itself.
4. Once the program is on screen, **remove the stick**. Do not remove it
   while loading.
5. **Plug the USB-MIDI keyboard** into the same LOCI port. Its name appears
   within a few seconds.
6. Play. ESC returns to BASIC; `CALL#800` restarts the program without
   reloading anything.

### Why remove the stick instead of using a hub

- **The power comes from the Oric.** LOCI's USB-C port has no power supply
  of its own: its 5 V comes from the Oric's power supply, through the
  expansion port and LOCI. This current is limited.
- **With an unpowered hub**, the stick, the hub and the keyboard share that
  same current. A power-hungry keyboard (many LEDs, a display, a battery to
  charge…) asks for too much: the voltage drops, and the USB devices
  disconnect or are not recognised. This is what happened during the tests:
  with an old hub, it only worked once, and the stick was not always seen.
- **The stick is only needed for loading.** Once the tape is loaded, the
  whole program is in the Oric's memory: the stick can be removed, leaving
  all the current to the keyboard.
- **The swap needs no restart.** LOCI sees a keyboard plugged in or removed
  at any time and tells the program (the ACIA's DSR line): the name is
  displayed as soon as the keyboard is mounted.
- **To keep stick and keyboard together** (for example for the `.dsk`
  disk), you need a **powered hub** with its own mains adapter: it supplies
  the current itself. Simple hubs work better with LOCI than recent
  many-port hubs.
- **A keyboard with its own power** (mains adapter or batteries, like the
  reface DX) also eases the load on LOCI.

## Plugging in the keyboard

- LOCI's USB-C port is a USB 2.0 Full Speed host port. You need a USB-C →
  USB-A adapter, then the keyboard's USB cable.
- USB stick **and** keyboard at the same time: you need a small USB hub,
  preferably powered (recent multi-port hubs work badly with LOCI, simple
  ones work better). Without a hub: load `clavier-midi.tap` from the stick,
  unplug the stick and plug in the keyboard once the program is running.
- Power: without a powered hub, the keyboard is powered by the Oric through
  LOCI. The KeyStep 32 draws little; the reface DX can run on its own
  power supply or batteries.

## Testing

1. Start `clavier-midi` (Sedoric disk or `.tap`).
2. Plug in the keyboard (before or after): its name should appear within a
   few seconds (identity request every 2 s, and straight away when LOCI
   sees a keyboard plugged in).
3. Play: 3 voices, Pitch and Mod wheels, arrow keys for volume, ESC to
   quit.

## Tests on a real Oric

| Keyboard | Result |
|---|---|
| Akai LPK25 Wireless | works: `.tap` loaded from the stick, then the keyboard plugged alone into LOCI |
| Yamaha reface DX | works, same way |
| Arturia KeyStep 32 | works, same way |

The keyboard name was tested on a real Oric on 2026-12-08 with the Akai
LPK25 Wireless: `AKAI LPK25 WIRELESS` is displayed (with the first version
of the message, `NOM`). The final `NAME` message was tested on a real Oric
on 2026-12-09: the name is displayed.

With an old unpowered hub (stick + keyboard), it only worked once and the
stick was not always seen: not enough power, or a hub too old. Safe method:
load `clavier-midi.tap`, remove the stick, plug in the keyboard. For the
`.dsk` disk, you need a powered hub that works with LOCI (switched on
before the Oric).

## Building

First fetch the submodules, at the recorded versions. The `src/pico-extras`
submodule points to a repository that no longer exists: use the same
commit from Raspberry Pi.

```
git checkout midi
git config submodule.src/pico-extras.url https://github.com/raspberrypi/pico-extras.git
git submodule update --init --checkout
(cd src/pico-sdk && git submodule update --init --checkout lib/tinyusb)
```

```
./compiler-mac.sh          # or: ./compiler-mac.sh propre   (clean build)
./compiler-mac.sh sansdiag # without the diagnostic ROM
```

The script (macOS) explains what it needs: Arm GNU Toolchain 14.2.rel1 in
`~/opt`, the "nano" libc (`-DLOCI_NANO_LIBC=ON`; the full newlib pulls in
27 KB of Unicode tables and the RAM overflows), and the `locirom` ROM in
`src/roms/` (not tracked by git). By default it also embeds Mike Brown's
diagnostic ROM, which must then be in `src/roms/test108k.rom` (extracted
from the official `.uf2`; original project: https://oric.signal11.org.uk/html/diagrom.htm).
`sansdiag` builds without it (`-DLOCI_DIAG_ROM=OFF`). The result is
`build/src/loci-firmware.uf2`.

Note: the bus loop (`act_loop`) is known to be sensitive to how the
firmware is built. This build is made on macOS, not with the official
Linux toolchain; feedback from other LOCI owners is welcome.
