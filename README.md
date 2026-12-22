# Sticky Music

An ESPHome touchscreen remote for [Music Assistant](https://www.music-assistant.io/) on the **Seeed reTerminal Sticky** with the original SSD1677 e-paper panel. Choose speakers, manage groups, adjust volume, browse the library, switch live inputs and share a Party QR code. No Home Assistant changes required.

## Install

1. Connect the Sticky by USB data cable. Open [ESP Launchpad](https://espressif.github.io/esp-launchpad/minimal-launchpad/?flashConfigURL=https://raw.githubusercontent.com/wardmatter/sticky-music/main/launchpad.toml) in desktop Chrome or Edge and select its serial port. Flashing replaces the existing firmware.
2. Choose Wi-Fi on the touchscreen. Select **Pair with phone**, scan the code and enter your Music Assistant server URL and login on a trusted local network. Use HTTPS for the server if available.
3. Sticky opens Play with the last selected or controlled speaker, or its active group. If unavailable, the first visible speaker or group is used. Tap Speakers to switch. In **Settings**, configure the side buttons, **Wi-Fi sleep** (default 20 min) and **Deep sleep** (default 30 min). Each timer offers 5, 10, 20 or 30 minutes, or Never. Both count from your last interaction. Deep sleep takes priority. Triple-tap to wake from Wi-Fi sleep or press the top button to wake from either mode.

If Launchpad hides **USB Single Serial** on macOS, download [launchpad.py](https://raw.githubusercontent.com/wardmatter/sticky-music/main/scripts/launchpad.py) and run `python3 ~/Downloads/launchpad.py` in Terminal. It opens a temporary local copy of Launchpad in Chrome with the serial port filter removed. Select the Sticky’s port carefully, as other devices may appear. Keep Terminal open until flashing finishes, then press Control-C. This requires Python 3 and curl.

For manual installation, download `sticky-music.factory.bin` from [Releases](https://github.com/wardmatter/sticky-music/releases/latest) and use [ESPHome Web](https://web.esphome.io/). This merged ESP32-S3 image starts at address 0. The public build uses USB for updates and contains no shared OTA password or Home Assistant API key.

## ESPHome Device Builder

Use ESPHome 2026.12.1 or newer. Keep Sticky awake on the same network as Device Builder. Set both sleep timers to Never during setup. Discovery requires mDNS.

- **New public installation:** Use a trusted network. The public image offers API provisioning and has no OTA listener. Adopt it and check that your YAML matches [device-builder.yaml](device-builder.yaml). Save a unique 32-byte base64 API key as `sticky_api_key` in Device Builder secrets. Reuse the existing key if already provisioned. Install this personalized build once by USB to enable encrypted OTA.
- **Existing encrypted OTA installation:** Back up your YAML and secrets. Reuse the installed API key, hostname and any private overrides. If discovery still points to an older configuration, use [device-builder.yaml](device-builder.yaml) instead. Verify the OTA section and compile before installing wirelessly. Do not upload the merged factory file over OTA.
- **Legacy password-only OTA:** Follow [ESPHome’s migration steps](https://esphome.io/components/ota/esphome/). Keep the old OTA password during the first encrypted-API build. Only switch to the encryption-only template after confirming the device offers encryption.

The managed template uses one device-specific API key for API and encrypted OTA. Keep the key private. Wi-Fi is configured on the touchscreen. New firmware is never pushed to your device automatically.

## Playback controls

The two buttons beside **Up Next** control the selected output. Tap the mode icon to cycle through Sequence, Shuffle, Repeat one, Repeat all and Infinite (Music Assistant autoplay). Dynamic queues may restrict changes. Tap the clock to set a Music Assistant sleep timer for 15, 30, 45, 60 or 120 minutes. **Off** cancels it. The server handles playback even if Sticky sleeps. The countdown uses SNTP for clock synchronization.

## Party invitations

Music Assistant shares one Party destination. Sticky compares it with the active queue of the selected speaker or group. If they differ, tap **Switch Party here** to change the Party plugin’s player for everyone. Sticky checks both the current and selected queues first. If either is playing, paused, or cannot be verified as idle, it cancels the switch. There is no delayed retry. Once both are idle, refresh the invitation and tap again. A successful change persists on the server and needs permission to edit the Party provider. Use Venue mode and enable guest access. Sticky checks the queue again before showing the guest QR. The guest link follows Music Assistant if someone later changes the shared destination.

## External component

The [sticky_music component](components/sticky_music) contains the touch, setup, Music Assistant, display and sleep code. Import the complete package as shown in the managed template. It supplies the hardware, fonts and automations the component needs. The package loads the component from its own checkout so the YAML and C++ share one version. To upgrade, change the package tag, review the changes and compile before installing.

## Build

Clone this repository and use a Python 3.13 virtual environment.

```sh
python -m pip install --upgrade esphome
esphome compile sticky-music.yaml
python tests/check_ui.py
python tests/check_library.py
bash scripts/check-managed.sh
```

GitHub Actions resolves the latest stable release from [ESPHome](https://github.com/esphome/esphome/releases/latest) and installs that exact version from PyPI. Each commit to main must pass both test suites and both firmware builds before publication. The managed test uses disposable credentials and its binary is discarded. The daily compatibility build and manual runs provide a USB firmware artifact. Daily checks leave the published release and installer unchanged.

The [Music Assistant mark](https://github.com/music-assistant/frontend/blob/HEAD/public/favicon.svg) is adapted for monochrome. IBM Plex and Noto font licenses are included in `fonts/`.
