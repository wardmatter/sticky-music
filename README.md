# Sticky Music

An ESPHome touchscreen remote for [Music Assistant](https://www.music-assistant.io/) on the **Seeed reTerminal Sticky** with the original SSD1677 e-paper panel. Choose speakers, manage groups, adjust volume, browse the library, switch live inputs and share a Party QR code. No Home Assistant changes required.

## Install

1. Connect the Sticky by USB data cable. Open [ESP Launchpad](https://espressif.github.io/esp-launchpad/minimal-launchpad/?flashConfigURL=https://raw.githubusercontent.com/wardmatter/sticky-music/main/launchpad.toml) in desktop Chrome or Edge and select its serial port. Flashing replaces the existing firmware.
2. Choose Wi-Fi on the touchscreen. Select **Pair with phone**, scan the code and enter your Music Assistant server URL and login on a trusted local network. Use HTTPS for the server if available.
3. Sticky opens Play with the last selected or controlled speaker, or its active group. If unavailable, the first visible speaker or group is used. Tap Speakers to switch. In **Settings**, configure the side buttons, **Wi-Fi sleep** (default 20 min) and **Deep sleep** (default 30 min). Each timer offers 5, 10, 20 or 30 minutes, or Never. Both count from your last interaction. Deep sleep takes priority. Triple-tap to wake from Wi-Fi sleep or press the top button to wake from either mode.

For manual installation, download `sticky-music.factory.bin` from [Releases](https://github.com/wardmatter/sticky-music/releases/latest) and use [ESPHome Web](https://web.esphome.io/). This merged ESP32-S3 image starts at address 0. The public build uses USB for updates and contains no shared OTA password or Home Assistant API key.

## ESPHome Device Builder

Keep Sticky awake on the same local network as Device Builder. Look for **Sticky Music** under discovered devices and adopt it. Discovery requires mDNS. If the device runs an older build without dashboard discovery, update it first. Use a trusted network during setup because the factory API accepts unencrypted connections until provisioned. Enable encryption when adopting and install the personalized build over USB. Set both timers to Never for continuous connectivity.

## Build

Clone this repo and run these commands with Python 3.12 in a virtual environment.

```sh
python -m pip install esphome==2026.11.0
esphome compile sticky-music.yaml
```

GitHub Actions tests and releases each new commit pushed to `main` with a SHA-256 checksum. The installer follows the latest successful head build.

The [Music Assistant mark](https://github.com/music-assistant/frontend/blob/HEAD/public/favicon.svg) is adapted for monochrome. IBM Plex and Noto font licenses are included in `fonts/`.
