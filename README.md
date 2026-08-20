# RP2350 AMOLED

Clean Pico SDK base for the Waveshare **RP2350-Touch-AMOLED-2.41**.

Current hardware baseline:
- RP2350 / Pico SDK 2.3.0
- 450x600 AMOLED initialized over Waveshare QSPI PIO driver
- FT6336U touch controller initialized
- Waveshare power-button handling retained on core 1
- Demo GUI, fonts, image assets, IMU, RTC and PSRAM demo code removed

The screen is intentionally cleared to black. This is the baseline for the next step: LVGL integration.
