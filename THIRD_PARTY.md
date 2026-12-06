# Reused components

- uRemote Arduino library and desktop Python client: copied from the user's
  `line_sensor/firmware/i2c_ur_web`, authored by Anton Vanhoucke and Ste7an;
  https://github.com/AntonsMindstorms/uRemote . Original attribution retained.
  The Python source declares GPL. Local server parser is incremental so partial
  frames do not stall acquisition.
- USART1 DMA driver and bootloader-offset linker script: adapted from that same
  reference project. Linker now reserves a 4 KiB settings erase page and 4 KiB stack.
- Adafruit NeoPixel 1.15.5 and Adafruit TinyUSB Library 3.7.7 are vendored from the
  local reference project's dependency cache. License files are retained inside
  each library (LGPL and MIT / component-specific notices respectively).
  NeoPixel has a local clock hook so its latch timer uses the corrected
  CH32 SysTick reader when COLOR_SENSOR_MONOTONIC_CLOCK is enabled.
- UF2 converter and family list: copied from the reference project's bootloader
  tools. Original source notices retained.

NeoPixel timing/latch behavior was checked against the official library reference:
https://adafruit.github.io/Adafruit_NeoPixel/html/class_adafruit___neo_pixel.html .
