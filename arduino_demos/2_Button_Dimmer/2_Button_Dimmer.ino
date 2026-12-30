// DEMO 2: ONE-BUTTON DIMMER
//
// Works like a wall dimmer with one button:
//   short press    lamp on / off
//   hold           brightness goes up or down, release to stop.
//                  The next hold goes in the other direction
// The brightness is saved in EEPROM and kept without power.
// After power-up the lamp is off.
//
// Button: between D4 and GND
//
// Board:   Arduino Uno or Nano (ATmega328P, 16 MHz), no libraries needed
// Dimmer:  Direct MOSFET Trailing Edge AC Dimmer
// Wiring:  ZERO-CROSS -> D2, GATE -> D3, VCC -> 5V, GND -> GND
//
// 50 or 60 Hz is detected automatically. The LED on the Arduino is on
// when mains is detected. Timer1 is in use, so analogWrite() on D9 and
// D10 and the Servo library do not work together with this sketch.
//
// WARNING: dangerous mains voltage. For qualified users only.
// Use incandescent or dimmable LED bulbs. Do not connect motors.
//
// KRIDA Electronics

#include <avr/eeprom.h>

// ---------------------------------------------------------------
// Dimmer core: the same in all three demo sketches
// ---------------------------------------------------------------

#if !defined(__AVR_ATmega328P__) || F_CPU != 16000000UL
#error "This sketch is made for Arduino Uno and Nano (ATmega328P, 16 MHz)"
#endif

const byte ZERO_PIN = 2;              // ZERO-CROSS output of the dimmer
const byte GATE_PIN = 3;              // GATE input of the dimmer

// Timer1 runs at 2 ticks per microsecond
const uint16_t ZERO_DELAY = 100 * 2;    // from zero-cross pulse to gate on
const uint16_t MIN_HALF   = 7500 * 2;   // shortest valid half cycle
const uint16_t MAX_HALF   = 11000 * 2;  // longest valid half cycle
const uint16_t TIMEOUT    = 25000U * 2; // no zero cross for 25 ms = mains lost
const uint16_t END_GAP    = 300 * 2;    // gate is off this long before next zero
const uint16_t MIN_ON     = 100 * 2;    // shorter pulses are skipped

const uint16_t FULL = 255U * 256;       // brightness is 0..FULL (level x 256)

volatile uint16_t lastCross, halfCycle = 20000, onTicks;
volatile uint16_t nowLevel, goalLevel, fadeStep = 512;
volatile byte goodEdges, gateState;
volatile bool mainsOk;

// On time for equal power steps on a resistive load,
// as a part of the half cycle x 65536, for power 0/255 .. 128/255
const uint16_t powerTable[129] PROGMEM = {
      0,  5541,  7001,  8033,  8861,  9564, 10182, 10739,
  11247, 11716, 12155, 12567, 12956, 13327, 13680, 14018,
  14343, 14657, 14959, 15252, 15536, 15812, 16080, 16341,
  16596, 16845, 17089, 17327, 17560, 17789, 18013, 18234,
  18450, 18663, 18873, 19079, 19282, 19483, 19680, 19875,
  20067, 20257, 20444, 20629, 20812, 20993, 21173, 21350,
  21525, 21699, 21871, 22041, 22210, 22377, 22543, 22707,
  22870, 23032, 23192, 23352, 23510, 23667, 23823, 23977,
  24131, 24284, 24436, 24587, 24737, 24886, 25034, 25182,
  25329, 25475, 25620, 25764, 25908, 26051, 26194, 26336,
  26477, 26618, 26758, 26897, 27036, 27175, 27312, 27450,
  27587, 27723, 27860, 27995, 28131, 28265, 28400, 28534,
  28668, 28801, 28934, 29067, 29200, 29332, 29464, 29595,
  29727, 29858, 29989, 30120, 30250, 30380, 30510, 30640,
  30770, 30900, 31029, 31159, 31288, 31417, 31546, 31675,
  31804, 31932, 32061, 32190, 32318, 32447, 32575, 32704,
  32832
};

inline void gateOn()  { PORTD |=  _BV(PD3); }
inline void gateOff() { PORTD &= ~_BV(PD3); }

// brightness 0..FULL -> gate on time in timer ticks
uint16_t onTimeFor(uint16_t level) {
  if (level == 0) return 0;
  bool upper = level > FULL / 2;
  uint16_t v = upper ? FULL - level : level;
  byte i = v >> 8;
  uint16_t a = pgm_read_word(&powerTable[i]);
  uint16_t b = pgm_read_word(&powerTable[i + 1]);
  a += ((uint32_t)(b - a) * (v & 0xFF)) >> 8;
  uint16_t ticks = ((uint32_t)halfCycle * a) >> 16;
  if (upper) ticks = halfCycle - ticks;
  uint16_t longest = halfCycle - ZERO_DELAY - END_GAP;
  if (ticks > longest) ticks = longest;
  if (ticks < MIN_ON) ticks = 0;
  return ticks;
}

void outputStop() {                   // called with interrupts off
  gateOff();
  gateState = 0;
  TIMSK1 &= ~_BV(OCIE1A);
  goodEdges = 0;
  mainsOk = false;
  nowLevel = 0;                       // next start is soft
  fadeStep = 512;
}

// Zero-cross pulse, once per mains half cycle
void zeroCross() {
  uint16_t now = TCNT1;
  uint16_t dt = now - lastCross;

  if (goodEdges > 0) {
    uint16_t shortest = mainsOk ? halfCycle - halfCycle / 8 : MIN_HALF;
    if (dt < shortest) return;        // too early: noise
  }
  lastCross = now;
  OCR1B = now + TIMEOUT;
  TIFR1 = _BV(OCF1B);

  if (goodEdges == 0) { goodEdges = 1; return; }
  if (dt > MAX_HALF) { outputStop(); return; }

  if (goodEdges == 1) halfCycle = dt;
  else halfCycle += (int16_t)(dt - halfCycle) / 8;
  if (goodEdges < 9) { goodEdges++; return; }
  mainsOk = true;

  // move the brightness one step towards the goal
  if (nowLevel < goalLevel) {
    if (goalLevel - nowLevel > fadeStep) nowLevel += fadeStep;
    else nowLevel = goalLevel;
  } else {
    if (nowLevel - goalLevel > fadeStep) nowLevel -= fadeStep;
    else nowLevel = goalLevel;
  }

  onTicks = onTimeFor(nowLevel);
  if (onTicks == 0) {
    gateOff();
    gateState = 0;
    TIMSK1 &= ~_BV(OCIE1A);
    return;
  }
  OCR1A = now + ZERO_DELAY;
  gateState = 1;
  TIFR1 = _BV(OCF1A);
  TIMSK1 |= _BV(OCIE1A);
}

// First match: gate on. Second match: gate off.
ISR(TIMER1_COMPA_vect) {
  if (gateState == 1) {
    gateOn();
    OCR1A += onTicks;
    gateState = 2;
  } else {
    gateOff();
    gateState = 0;
    TIMSK1 &= ~_BV(OCIE1A);
  }
}

// Mains lost
ISR(TIMER1_COMPB_vect) {
  outputStop();
}

void dimmerBegin() {
  digitalWrite(GATE_PIN, LOW);
  pinMode(GATE_PIN, OUTPUT);
  pinMode(ZERO_PIN, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
  noInterrupts();
  TCCR1A = 0;
  TCCR1B = _BV(CS11);                 // 16 MHz / 8, free running
  TIMSK1 = _BV(OCIE1B);
  interrupts();
  attachInterrupt(digitalPinToInterrupt(ZERO_PIN), zeroCross, FALLING);
}

// Go to a brightness (0..FULL) in fadeMs milliseconds
void lightTo(uint16_t level, uint32_t fadeMs) {
  if (level > FULL) level = FULL;
  noInterrupts();
  uint16_t from = nowLevel;
  uint16_t half = halfCycle;
  interrupts();
  uint32_t cycles = fadeMs * 2000UL / half;
  if (cycles == 0) cycles = 1;
  uint32_t distance = level > from ? level - from : from - level;
  uint16_t step = (distance + cycles - 1) / cycles;
  if (step == 0) step = 1;
  noInterrupts();
  goalLevel = level;
  fadeStep = step;
  interrupts();
}

bool mainsDetected() { return mainsOk; }

// ---------------------------------------------------------------
// Demo
// ---------------------------------------------------------------

const byte BUTTON_PIN = 4;
const byte LOWEST  = 13;              // lowest brightness when holding (0..255)
const byte HIGHEST = 255;             // highest brightness
const uint16_t HOLD_MS = 400;         // longer than this is a hold
const uint16_t FADE_MS = 500;         // fade time for on and off
const uint16_t RAMP_MS = 4000;        // from lowest to highest when holding
const uint16_t SAVE_AFTER_MS = 3000;  // save when unchanged for this time

uint8_t *const SAVED = (uint8_t *)0;  // EEPROM address

byte brightness = HIGHEST;            // level used when the lamp is on
bool lampOn = false;
bool goUp = false;                    // direction of the next hold
bool holding = false;
bool notSaved = false;
uint32_t changedAt;

// button state with debounce, true = pressed
bool buttonDown() {
  static bool stable = false, last = false;
  static uint32_t since;
  bool now = digitalRead(BUTTON_PIN) == LOW;
  if (now != last) { last = now; since = millis(); }
  if (now != stable && millis() - since > 30) stable = now;
  return stable;
}

void onShortPress() {
  lampOn = !lampOn;
  lightTo(lampOn ? brightness * 256U : 0, FADE_MS);
}

void onHoldStart() {
  byte from = brightness;
  if (!lampOn) {                      // hold with the lamp off: start dark
    lampOn = true;
    from = LOWEST;
    goUp = true;
  }
  if (from >= HIGHEST) goUp = false;
  if (from <= LOWEST)  goUp = true;
  byte target = goUp ? HIGHEST : LOWEST;
  byte distance = goUp ? HIGHEST - from : from - LOWEST;
  lightTo(target * 256U, (uint32_t)RAMP_MS * distance / (HIGHEST - LOWEST));
}

void onHoldEnd() {
  noInterrupts();
  int level = nowLevel >> 8;
  interrupts();
  if (mainsDetected()) {              // keep the old value if mains was lost
    brightness = constrain(level, LOWEST, HIGHEST);
    notSaved = true;
    changedAt = millis();
  }
  goUp = !goUp;
  lightTo(brightness * 256U, 50);
}

void setup() {
  dimmerBegin();
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  int saved = eeprom_read_byte(SAVED);
  if (saved >= LOWEST && saved <= HIGHEST) brightness = saved;
}

void loop() {
  digitalWrite(LED_BUILTIN, mainsDetected());

  static bool wasDown = false;
  static uint32_t downAt;
  bool down = buttonDown();

  if (down && !wasDown) downAt = millis();
  if (down && !holding && millis() - downAt >= HOLD_MS) {
    holding = true;
    onHoldStart();
  }
  if (!down && wasDown) {
    if (holding) onHoldEnd();
    else onShortPress();
    holding = false;
  }
  wasDown = down;

  // one EEPROM write after the brightness has settled, not on every step
  if (notSaved && !holding && millis() - changedAt > SAVE_AFTER_MS) {
    eeprom_update_byte(SAVED, brightness);
    notSaved = false;
  }
}
