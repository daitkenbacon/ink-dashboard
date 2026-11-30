# Third-party sources

- ESP-IDF v5.3.4: https://github.com/espressif/esp-idf (Apache-2.0 and component notices).
- MicroLink: https://github.com/CamM2325/microlink at
  `1cb8d1c8a8408ad1b9a339b18bed3e970b71dafe` (MIT, bundled WireGuard BSD-3-Clause).
  Local changes in `patches/` reduce allocation during reconnect; no configured
  network map or private device identity is included.
- Waveshare 5.83-inch V2 display/drawing sources: permission notices retained in
  `firmware/main/display/`. Board glue adapted for ESP-IDF.
  https://www.waveshare.com/wiki/E-Paper_ESP32_Driver_Board
- Outfit and Barlow Condensed fonts: SIL Open Font License copies in
  `firmware/main/assets/`; generated bitmap fonts preserve this attribution.
- Open-Meteo weather data: https://open-meteo.com/ (CC BY 4.0).
