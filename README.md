# Ink Dashboard

A passive, retro-terminal e-paper desk display. Firmware runs on an ESP32; normal
operation needs USB wall power and 2.4 GHz Wi-Fi, not a connected computer.

Designed for the Waveshare e-Paper ESP32 Driver Board Rev3 and **5.83-inch
monochrome V2, 648 × 480** panel. Other panels need driver and layout changes.

## What runs where

| Component | Responsibility | Needs a computer running? |
|---|---|---|
| ESP32 | Layout, fonts, cached data, refresh, automatic weather, calendar polling | No |
| Open-Meteo | Weather service; device polls every 15 minutes | No |
| Google Apps Script | Read-only compact calendar feed per account | No |
| Tailscale-compatible MicroLink | Optional agent API connectivity | No |
| OpenClaw | Optional notes and custom screens | Only the host running that agent |
| USB setup page | Initial Wi-Fi, location, time zone, feed configuration | During setup only |

Weather/calendar rendering does not depend on the VPN. The incoming API remains
VPN-only. This experimental firmware has a small RAM budget; larger tailnets and
other panels need validation. Do not infer wall-power reliability from a build.

## Build

Prerequisites: ESP-IDF **5.3.4**, Python 3, Git. Activate ESP-IDF's environment.

```sh
python3 tools/bootstrap.py
cd firmware
idf.py set-target esp32
idf.py build
idf.py -p YOUR_SERIAL_PORT flash
```

The bootstrap pins MicroLink and applies the included bounded-memory reconnect
patch. It builds the embedded OpenClaw download from source. Third-party licenses
remain in the fetched dependency and display/font source directories.

**Never erase flash to update firmware on a configured device.** The partition
layout preserves Wi-Fi/VPN identity and dashboard data. Do not publish flash dumps
or builds generated from another project's credential-bearing configuration.

## Set up

```sh
python3 -m venv .venv
.venv/bin/pip install -r tools/requirements.txt
.venv/bin/python tools/setup.py --port YOUR_SERIAL_PORT
```

Open the printed localhost address. Choose Wi-Fi, weather location (manual or browser
geolocation), units and time zone. Browser geolocation is optional and requires
permission; it fills coordinates locally. Weather queries send coordinates to
Open-Meteo. Saving settings writes device NVS, not source files.

Set up one calendar feed per account using [calendar/SETUP.md](calendar/SETUP.md).
Then authorize the device in your tailnet if you want remote agent updates.
Close setup and move the board to a USB wall supply. A renamed Wi-Fi network must
be provisioned again; retry logic cannot discover a replacement network name.

The setup server binds only to loopback, checks Host and Origin on writes, never
logs submitted credentials, and does not write credential files. Leave it running
only during setup. Device NVS is not encrypted against physical flash extraction.

## Display and API

Built-in layout: weather, next meeting, agent note. Meetings take prominence from
30 minutes before start through their end. Information has explicit freshness;
expired content is not silently republished as fresh. Print-ready monochrome
custom screens can temporarily replace the layout.

Use `http://<device-vpn-ip>/` from an authorized tailnet client. No public/LAN API.

- `GET /api/state`: connection, diagnostics, feeds, current and shown revisions.
- `PATCH /api/dashboard`: partial `note`, `weather`, `meeting` updates.
- `POST /api/screens/custom`: 38,880 raw bytes, row-major MSB-first, 1=white.
- `POST /api/screens/default`: empty body, restore built-in dashboard.
- `GET /api/preview.pbm`: queued display preview.

When automatic weather/calendar feeds are enabled, their fields reject manual API
writes. Notes and custom screens remain agent-controlled. Calendar source labels
appear alongside locations. API acceptance queues paper refresh; it is not proof
that the panel has refreshed. Full refreshes are spaced at least 180 seconds
within a boot session. Avoid rapid power cycles.

The `openclaw/` plugin provides `ink_dashboard`, `ink_custom_screen`,
`ink_default_screen`, `ink_display_state`, and legacy `ink_update`. Configure its
address privately in OpenClaw. No personal network address is included here.

## Tests and validation

```sh
python3 tools/bootstrap.py
python3 tests/test_feeds.py
python3 tests/test_wifi_recovery.py
python3 tests/test_vpn_gate.py
python3 tests/test_coord_buffer_trim.py
python3 tests/test_bounded_netmap.py
python3 tests/test_jimmy.py  # Pillow required
node calendar/test.mjs
```

Host C tests require clang, ASan/UBSan and `IDF_PATH`. The calendar tests use only
synthetic events. Firmware build plus host tests do not establish electrical
reliability or Google-account deployment. See [VALIDATION.md](VALIDATION.md).

## Public repository hygiene

This is a source-only export. No device backups, NVS dumps, live settings,
user calendars, VPN identifiers, provisioning URLs, or diagnostic logs belong here.
Before committing:

```sh
git add <explicit-source-files>
python3 tools/privacy_check.py
```

That check scans staged bytes for common identifiers and forbidden artifacts. It
supplements review; it cannot guarantee detection of every kind of secret. Use
private local configuration and never embed secrets in code or tests.

Weather attribution: [Open-Meteo](https://open-meteo.com/) (CC BY 4.0 weather data).
Original-source license has not yet been selected; public visibility alone is not
an open-source license grant. Third-party licenses continue to apply.
