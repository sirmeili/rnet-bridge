# Only confirmed state is shown

The controller doesn't acknowledge events such as power, source and volume, so sending a command doesn't show that
it worked. The bridge therefore polls the controller and treats the answers as the truth, and Home Assistant shows
only what the bridge has polled, with no optimistic updates. The bridge polls a zone again about 150 ms after a
command to it, so confirmed state still arrives quickly.

## Consequences

- A command's `ok` means its frame was **sent**. The `zone_state` that follows is the confirmation.
- Commands aren't retried blindly. The poll after the command shows the real state either way.
- The controller's RS-232 port also repeats keypad traffic. The bridge accepts and discards it, and doesn't update
  state from it.
- Mute is the exception. RNET has no mute, so the bridge emulates it and there is nothing to poll: `muted` changes
  when the bridge sends the volume change.
- A change made at a keypad shows up at the next poll of that zone, within about 3 s. A state that lasts less than
  one poll cycle can be missed, which is acceptable.
