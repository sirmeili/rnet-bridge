# RNET Bridge

Connects a Russound multi-zone audio controller to Home Assistant. These are the words this project uses for the
equipment and for what it controls.

## Equipment

**Bridge**:
The physical device plugged into the controller's RS-232 port.
_Avoid_: using it for the firmware or for the Home Assistant integration; name those as "firmware" and "integration"

**Controller**:
The Russound multi-zone audio unit the bridge is plugged into.
_Avoid_: amplifier, using it for the bridge

**Keypad**:
A Russound control panel connected to the controller, used to control a zone by hand.
_Avoid_: remote, wall panel

**Status light**:
The light in the bridge's user button that shows the bridge's state.
_Avoid_: status LED; using it for the board's PWR, LNK and ACT lights, which are the **board LEDs**

**RNET link**:
The serial connection between the bridge and the controller. It is up while the controller answers.
_Avoid_: "link" alone, which could mean Ethernet; connection

## Audio

**Zone**:
One of the controller's separately controlled listening areas, with its own power, source, volume and tone.
_Avoid_: room, area (a Home Assistant area is something else)

**Source**:
An audio input on the controller that a zone can play. Only ever an audio input: a frame has a **sender**.
_Avoid_: input, channel, using it for where a frame came from

## Volume

**Raw volume**:
Volume on the controller's own scale, 0–50.
_Avoid_: "volume" alone where the scale isn't clear

**Keypad volume**:
Volume as a keypad shows it, 0–100. Always twice the raw volume.
_Avoid_: percent, display volume

**Turn-on volume**:
The volume a zone starts at when it is turned on. Each zone has its own.
_Avoid_: default volume, initial volume
