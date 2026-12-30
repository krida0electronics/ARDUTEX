KRIDA Electronics: Arduino demos for the Direct MOSFET Trailing Edge AC Dimmer
==============================================================================

Board:   Arduino Uno or Nano (ATmega328P, 16 MHz). No libraries needed.
Wiring:  ZERO-CROSS -> D2,  GATE -> D3,  VCC -> 5V,  GND -> GND

1_Knob_Dimmer     Potentiometer (10k, middle pin to A0) sets the brightness
2_Button_Dimmer   Button (D4 to GND): press = on/off, hold = brightness, saved in EEPROM
3_Light_Effects   Button (D4 to GND): off, full, candle, breathing, sunrise

All three sketches:
- 50 or 60 Hz detected automatically
- linear power control on resistive loads
- soft start
- output off when mains is lost, soft start when it returns
- filter against noise on the zero-cross signal

The LED on the Arduino is on when mains is detected.

WARNING: dangerous mains voltage. For qualified users only. Mount the dimmer
in a closed, insulated enclosure. Disconnect the mains before you touch the
wiring or the Arduino. Do not connect motors or non-dimmable bulbs.
