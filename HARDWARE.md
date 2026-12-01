# Hardware & Project Specification: ESP32-8048S043C (4.3" 800x480 IPS Capacitive)

## 1. MCU, Power & Backlight
- Board: ESP32-S3-WROOM-1-N16R8 (16MB Flash, 8MB Octal PSRAM, 800x480 IPS Capacitive).
- Power note: USB-C port lacks 5.1k CC resistors; power via USB-A to USB-C cable.
- Backlight PWM pin: `GPIO 2` (`ledcAttach(2, 5000, 8); ledcWrite(2, brightness);`). Auto-dim between 10:00 PM and 7:00 AM using NTP time (`America/New_York`).

## 2. Display (800x480 16-Bit Parallel RGB via Arduino_GFX)
- `Arduino_ESP32RGBPanel` + `Arduino_RGB_Display` pins:
  - `DE = 40`, `VSYNC = 41`, `HSYNC = 39`, `PCLK = 42`
  - `R0 = 45`, `R1 = 48`, `R2 = 47`, `R3 = 21`, `R4 = 14`
  - `G0 = 5`, `G1 = 6`, `G2 = 7`, `G3 = 15`, `G4 = 16`, `G5 = 4`
  - `B0 = 8`, `B1 = 3`, `B2 = 46`, `B3 = 9`, `B4 = 1`
  - Timings: `hsync_polarity = 0, hsync_front_porch = 8, hsync_pulse_width = 4, hsync_back_porch = 8, vsync_polarity = 0, vsync_front_porch = 8, vsync_pulse_width = 4, vsync_back_porch = 8, pclk_active_neg = 1, prefer_speed = 16000000`

## 3. Capacitive Touchscreen (GT911 via I2C - TAMC_GT911)
- Pins: `TOUCH_SDA = 19`, `TOUCH_SCL = 20`, `TOUCH_INT = -1`, `TOUCH_RST = 38`, Resolution `800 x 480`.

## 4. Target 1: Yamaha YAS-209 Soundbar (Verified Local IP: 192.168.1.100)
- Transport Control URL: `http://192.168.1.100:49152/upnp/control/rendertransport1`
  - Service: `urn:schemas-upnp-org:service:AVTransport:1`
  - Actions: `Play`, `Pause`, `Next`, `GetTransportInfo`, `GetPositionInfo`.
  - XML Parsing Note: `<TrackMetaData>` contains HTML-entity-escaped DIDL-Lite XML (`&lt;dc:title&gt;`, `&lt;upnp:artist&gt;`, `&lt;upnp:album&gt;`). Unescape `&lt;`, `&gt;`, `&amp;`, `&quot;` before parsing tags. If `<TrackURI>` is `OPTICAL` or `BLUETOOTH` with empty metadata, treat as non-streaming idle.
  - Live Radio Fallback (e.g., WXPN 88.5): If `<upnp:artist>` is empty, split `<dc:title>` on `" - "` if present; otherwise show `<dc:title>` as headline and `<upnp:album>` (or `"Live Radio"`) on subtitle line.
- Volume Control URL: `http://192.168.1.100:49152/upnp/control/rendercontrol1`
  - Service: `urn:schemas-upnp-org:service:RenderingControl:1`
  - Actions: `GetVolume`, `SetVolume` (Channel `Master`, `DesiredVolume` `0..100`).

## 5. Target 2: Local Weather API (Open-Meteo - Southampton, NJ)
- Endpoint (poll every 15 min via `WiFiClientSecure` + `client.setInsecure()`):
  `https://://open-meteo.com`

## 6. Target 3: Local Victron GX MQTT (Verified IP: 192.168.1.101, Portal ID: YOUR_PORTAL_ID)
- Connect via `PubSubClient` to `192.168.1.101` port `1883` (plaintext).
- Mandatory Keepalive: Publish `""` to `R/YOUR_PORTAL_ID/keepalive` every 30 seconds.
- Subscribe to:
  - `N/YOUR_PORTAL_ID/system/0/Batteries` -> JSON array `doc["value"]`: `soc` (%), `voltage` (V), `current` (A), `power` (W), `state` (0=idle, 1=charging, 2=discharging).
  - `N/YOUR_PORTAL_ID/system/0/Ac/Consumption/L1/Power` -> `doc["value"]` (AC Loads W).
  - `N/YOUR_PORTAL_ID/system/0/Dc/Pv/Power` -> `doc["value"]` (Solar PV W).
  - `N/YOUR_PORTAL_ID/system/0/Ac/Grid/L1/Power` -> `doc["value"]` (Grid/Shore W).

## 7. 3-Tab UI Layout & Behavior (800x480 Landscape)
- Top Navigation Bar on all views: 3 touch tab pills `[Music]`, `[Weather]`, `[Victron]` (`x: 440..795`) + NTP Clock on top-left.
- Auto-switch rule (when not manually locked): Show `SCREEN_MUSIC` when YAS-209 state is `PLAYING` on a Wi-Fi stream; switch to `SCREEN_WEATHER` after 15s of `STOPPED`, `PAUSED_PLAYBACK`, or `OPTICAL` input.
- `SCREEN_MUSIC`: Track Title, Artist/Station, 0-100 Volume bar, touch buttons for `Play/Pause`, `Next`, `Vol-`, `Vol+`.
- `SCREEN_WEATHER`: Top summary (Current Temp, Feels Like, Condition); lower 5-column area (`160px` wide each) defaults to **Next 5 Hours**; vertical touch swipe or `[5-Day]`/`[Hourly]` button switches to **5-Day Forecast**. Tapping any column (`col = touchX / 160` when `touchY >= 160`) opens a full detail overlay card (Temp/High-Low, Condition, Rain/Snow %, Precip in, Wind mph, Humidity %). Tap card or `[Back]` to dismiss.
- `SCREEN_VICTRON`: Left card shows Battery SoC (%) with color bar, Voltage (V), Current (A), and State; right side shows 3 stacked cards for Solar PV (W), AC Loads (W), and Grid/Shore (W).

## 8. Automatic mDNS Hostname Resolution (T-Mobile Gateway Workaround)
- Because the T-Mobile Sagemcom Fast 5688W gateway does not support DHCP reservations, use `ESPmDNS.h` (`MDNS.begin("esp32-display")`) after Wi-Fi connects to resolve:
  - Yamaha YAS-209 hostname: `SoundBarSetup_XXXX` (`MDNS.queryHost("SoundBarSetup_XXXX")`), falling back to `192.168.1.100` if `0.0.0.0` is returned.
  - Victron GX hostname: `venus` (`MDNS.queryHost("venus")`), falling back to `192.168.1.101` if `0.0.0.0` is returned.
