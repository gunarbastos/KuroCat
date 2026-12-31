# Comparing the fork with KuroCat v1.10.0

Open **Settings → Compare** to switch implementations. New profiles and upgrades from v1.6.3 use **Fork with pauses** for purring and **Fork** for gamepad selection. Linux uses **Upstream** for the Wayland cursor and **Fork** for device reconnection, the system tray and multi-monitor positioning. Explicitly saved choices take precedence.

**Restore defaults** returns to that combination. **Reset to Fork** selects the original fork implementations, including continuous purring. **Reset to Upstream** selects all upstream implementations. These actions only change implementation choices. Selections are saved immediately and take effect without restarting. Positioning applies on the next move and gamepad selection on the next input poll.

| Setting | Fork | Upstream | Try it |
| --- | --- | --- | --- |
| Purring | Continuous petting loop or **Fork with pauses** | Procedural purr on petting and sleep, or ambient mode | Choose a sound, use **Preview purr**, then stroke the head for a few seconds. |
| Wayland cursor | Relative motion with local and XWayland window anchors | Accepts updated X11 root coordinates over desktop surfaces and bounds relative motion | Move between a native Wayland window, the desktop and an XWayland window. Pet the cat and move away. |
| Device reconnection | Rescans for new mouse and keyboard nodes every half second | Scans at startup or when explicitly reopened | Switch a mouse between wireless, Bluetooth and USB. Switching back to Fork enables hot-plug detection again. |
| Gamepad selection | Tracks the most recently active supported pad and excludes flight pedals | Linux takes the first device it can open | Connect two controllers and alternate button presses. Combined keyboard mode is independent. |
| System tray | AppIndicator with GTK fallback | GtkStatusIcon | Right-click the tray icon. Check **Active tray** to see whether AppIndicator was available. |
| Multi-monitor positioning | Sends exact window coordinates to KWin on X11/XWayland | Uses GTK window positioning | Drag from the center screen to the bottom of a taller neighboring screen. |

**Fork with pauses** uses the fork sound with a quiet turn between breaths every 2.45 seconds. Both fork choices use the same petting sensitivity as Upstream. The two fork choices share their on/off setting. Upstream remembers its own mode.

For a listening test, enable purring in **Appearance** and set the volume above zero. **Preview purr** plays a short sample even when game mode or media auto-mute is active. During normal petting, game mode silences purring. The auto-mute option also silences it during media playback or when the foreground app is fullscreen. On Linux, the fork uses the **KuroCat Purr** audio stream and Upstream uses the keyboard sound stream.

Windows and macOS offer the two shared choices, purring and gamepad selection. macOS upstream keeps the selected controller until it disconnects. Windows already selects by activity upstream, so the comparison changes the fork’s HID exclusion for flight pedals. Linux-specific options appear only on Linux.

**Keyboard Shape** in the right-click menu still offers the compact and Kinesis Advantage 360 layouts. The combined controller option and KDE desktop assignment are separate controls under Compare and survive all three resets.

## Optional isolated Linux profile

Quit the running cat and run `./linux/compare.sh` from the checkout after building with `bash linux/build.sh`. The launcher copies your configuration and keyboard themes once, then keeps its settings under `$XDG_CONFIG_HOME/kurocat-comparison/kurocat` (normally `~/.config/kurocat-comparison/kurocat`). Skin and plugin libraries remain shared. Quit the test instance and use your normal launcher to return to your regular profile. The in-app updater downloads the official upstream build, which lacks the fork controls.

## Regression checks

With the Linux build dependencies, Xvfb, xauth and dbus-run-session installed, run `bash tests/comparison/check.sh`. It tests all 96 combinations through the GTK controls in a temporary profile on a headless display, without opening input devices or playing audio. Pass a PNG path to capture the Compare tab.
