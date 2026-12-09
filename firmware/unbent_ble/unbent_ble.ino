/*
  Unbent full dock (Arduino Nano 33 BLE Sense Rev2), WORM REEL version (v6):
  pressure sensor under the heel -> motor lift lowers the stepper into the funnel on the shoe -> stepper turns the worm
  -> motor lift raises the stepper -> shoehorn stepper lifts the shoehorn arms -> foot leaves -> shoehorn back down.
  The worm locks by itself, so nothing on the shoe needs releasing. LOOSEN = the same motor turning backward.
  The dock remembers how many turns it tightened, and loosening lets out exactly that much.

  WIRING
    Pressure sensor (FSR), NO resistor (HAVE_RESISTOR = false, the default):
                           one leg -> A0, other leg -> GND. The Nano's built-in pull-up does the resistor's job.
                           It only says pressed / not pressed, which is all the cycle needs. Press firmly.
    Pressure sensor (FSR), WITH a 10k resistor (set HAVE_RESISTOR = true): gives a 0-1023 force reading.
                           one leg -> 3.3V, other leg -> A0, and the 10k from A0 -> GND.
                           (your Nano 33 BLE is a 3.3 V board: never 5V on A0)
    Shoehorn stepper (3rd ULN2003): IN1 -> A1, IN2 -> A2, IN3 -> A3, IN4 -> A4, + -> 5V supply, - -> GND, jumper cap ON
    ULN2003 driver board   IN1 -> D4  IN2 -> D5  IN3 -> D6  IN4 -> D7
                           +  -> 5V   -  -> GND
    Stepper                white plug into the ULN2003 board
    POWER: the three steppers need a separate 5V supply (USB power bank) for the three ULN2003 boards.
    Join its GND to the Nano's GND. The Nano itself runs from the laptop USB.
    The Nano's 5V pin is only OK for testing ONE motor at a time.

  SETUP (Nano 33 BLE Sense Rev2): Arduino IDE > Boards Manager > install "Arduino Mbed OS Nano Boards",
  then Tools > Board > Arduino Nano 33 BLE. If upload fails, double-press the white reset button and upload again.

  PHONE: the dock shows up over Bluetooth as "Unbent". The Unbent Remote app sends the same commands.
         Extra commands: n = next (answers a calibrate prompt), x = stop a running cycle, p = positions,
         o = loosen now (lets out exactly what was tightened), f = take-off cycle (wait for the heel, loosen, lift away),
         g5 = motor turns to tighten (about 10 mm of lace per turn), e = "laces are loose now" (resets the count).
  USE: open Serial Monitor at 115200 baud, line ending "Newline", then type:
    k        calibrate (empty shoe, then foot in)
    r        show the sensor reading for 10 s
    s10      turn the SHOEHORN arms 10 deg up (s-10 = down)
    y        shoehorn is DOWN (blade in the shoe): call this zero
    u80      degrees from down to up (80 = about 51 mm lift)
    m0.2     wind the lift spool 0.2 turn (raise). m-0.2 unwinds (lower)
    z        carriage resting on the reel with the string just slack: call this zero
    h0.35    turns from resting to raised        l0.1   extra unwind when lowering, so the string goes slack
    MOTOR LIFT WIRING (2nd ULN2003): IN1 -> D8, IN2 -> D10, IN3 -> D11, IN4 -> D12, + -> 5V supply, - -> GND, jumper cap ON
      (L9110S instead: set LIFT_DRIVER = 0, coil blue+yellow -> MOTOR A, pink+orange -> MOTOR B, red not connected)
    t1       reel motor 1 turn (tightens about 10 mm). t-1 = loosen 1 turn. The dock keeps count.
    c10      run 10 full cycles. Lines starting with CSV are your test data
    v1200    stepper speed: time per half-step in us (800 fastest .. 4000 slow; 900 is the default)
*/

#include <ArduinoBLE.h>

// Bluetooth: one "UART-like" service. Phone writes commands to RX, dock notifies text lines on TX.
BLEService uartService("6E400001-B5A3-F393-E0A9-E50E24DCCA9E");
BLECharacteristic rxChar("6E400002-B5A3-F393-E0A9-E50E24DCCA9E", BLEWrite | BLEWriteWithoutResponse, 64);
BLECharacteristic txChar("6E400003-B5A3-F393-E0A9-E50E24DCCA9E", BLENotify | BLERead, 100);
String bleCmd = "";
bool bleCmdReady = false;
bool stopRequested = false;

void pollBle() {
  BLE.poll();
  if (Serial.available() && Serial.peek() == 'x') {   // stop from the Serial Monitor or the web page (USB)
    while (Serial.available()) { Serial.read(); delay(1); }
    stopRequested = true;
  }
  if (rxChar.written()) {
    int n = rxChar.valueLength();
    char buf[65];
    memcpy(buf, rxChar.value(), n); buf[n] = 0;
    String c = String(buf); c.trim();
    if (c == "x") { stopRequested = true; return; }
    bleCmd = c; bleCmdReady = true;
  }
}

void say(const String &line) {
  Serial.println(line);
  if (BLE.connected()) {
    String t = line.substring(0, 99);
    txChar.writeValue((const uint8_t *)t.c_str(), t.length());
  }
}

const int FSR_PIN = A0;
const bool HAVE_RESISTOR = false;     // no 10k resistor yet: use the built-in pull-up
const int SHOE[4] = {A1, A2, A3, A4};   // shoehorn stepper, 3rd ULN2003 IN1..IN4
// Motor lift = second 28BYJ-48 stepper winding the string on a spool.
// LIFT_DRIVER: 0 = L9110S board (red motor wire not connected), 1 = a second ULN2003 board
const int LIFT_DRIVER = 1;
const int LIFT[4] = {8, 10, 11, 12};    // L9110S: A-1A, A-1B, B-1A, B-1B   ULN2003: IN1..IN4
const int COIL[4] = {4, 5, 6, 7};

float shoeUpDeg = 80.0;                  // arms swing from 40 deg down to 40 deg up
int shoeDir = 1;                         // if s10 lowers the shoehorn, change to -1
unsigned int shoeUs = 1500;              // time per shoehorn half-step
long shoePos = 0;                        // half-steps from DOWN
int shoePhase = 0;
float raiseTurns = 0.75;                // lift spool turns from resting to raised. The funnel is taller now, so the bit
                                        // must lift ~40 mm. S6b small spool: 0.75. Big S6 spool: 0.45. Tune with h.
float slackTurns = 0.30;                // extra unwind when lowering, so the string is fully slack and the bit can drop
                                        // all the way into the socket (needs ~10 mm). Was 0.10, too little for the worm reel.
int liftDir = 1;                        // if m0.2 lowers instead of raising, change to -1
unsigned int liftUs = 1200;             // time per lift step. Bigger = slower but stronger
long liftPos = 0;                       // lift steps from resting (0 = carriage resting, string just slack)
float tightenTurns = 7.0;                // reel MOTOR turns to tighten. Worm is 5:1. Deep-groove wheel (W3c, for a real lace):
                                         // ~6 to 8 mm of lace per motor turn, more as the lace piles up. 7 turns = ~45 mm, ~26 s.
float wound = 0;                         // motor turns currently wound in. Loosening lets out exactly this.
int direction = 1;                       // if t1 LOOSENS the laces, change to -1
const long HALF_STEPS_PER_TURN = 4096;
unsigned int stepUs = 900;               // time per half-step. Smaller = faster but weaker. Try v1000..v2000
const unsigned long HOLD_MS = 1500;      // heel pressed this long = foot is in
const unsigned long CLEAR_MS = 2000;     // released this long = foot is out
const unsigned long TIMEOUT_MS = 60000;

const uint8_t SEQ[8][4] = {{1,0,0,0},{1,1,0,0},{0,1,0,0},{0,1,1,0},
                           {0,0,1,0},{0,0,1,1},{0,0,0,1},{1,0,0,1}};
int phase = 0;
int baseline = -1, footLevel = -1, threshold = -1;

int readFsr() {
  long s = 0;
  if (HAVE_RESISTOR) {
    for (int i = 0; i < 16; i++) s += analogRead(FSR_PIN);
    return (int)(s / 16);
  }
  // built-in pull-up: pin reads LOW when the sensor is pressed. 16 samples -> 0 (free) .. 1000 (pressed)
  for (int i = 0; i < 16; i++) { if (digitalRead(FSR_PIN) == LOW) s++; delayMicroseconds(200); }
  return (int)(s * 1000 / 16);
}

void shoeSteps(long n) {
  int d = (n >= 0 ? 1 : -1) * shoeDir;
  for (long k = 0; k < labs(n); k++) {
    if ((k & 255) == 0) pollBle();
    shoePhase = (shoePhase + d + 8) % 8;
    for (int c = 0; c < 4; c++) digitalWrite(SHOE[c], SEQ[shoePhase][c]);
    delayMicroseconds(shoeUs);
  }
  for (int c = 0; c < 4; c++) digitalWrite(SHOE[c], LOW);   // gearbox holds the arms
  shoePos += n;
}
long shoeTarget(float deg) { return (long)(deg / 360.0 * HALF_STEPS_PER_TURN); }
void shoeDown() { shoeSteps(-shoePos); }
void shoeUp() { shoeSteps(shoeTarget(shoeUpDeg) - shoePos); }

// Motor lift stepper. Turns > 0 wind the string (raise), < 0 unwind (lower).
// Coils switch off after each move: the gearbox holds the carriage up.
const uint8_t FULL_BIPOLAR[4][4] = {{1,0,1,0},{0,1,1,0},{0,1,0,1},{1,0,0,1}};   // L9110S, coil A = blue+yellow, coil B = pink+orange
int liftPhase = 0;
long liftStepsPerTurn() { return LIFT_DRIVER == 0 ? 2048 : 4096; }
void liftSteps(long n) {
  int d = (n >= 0 ? 1 : -1) * liftDir;
  for (long k = 0; k < labs(n); k++) {
    if ((k & 255) == 0) pollBle();
    if (LIFT_DRIVER == 0) {
      liftPhase = (liftPhase + d + 4) % 4;
      for (int c = 0; c < 4; c++) digitalWrite(LIFT[c], FULL_BIPOLAR[liftPhase][c]);
    } else {
      liftPhase = (liftPhase + d + 8) % 8;
      for (int c = 0; c < 4; c++) digitalWrite(LIFT[c], SEQ[liftPhase][c]);
    }
    delayMicroseconds(liftUs);
  }
  for (int c = 0; c < 4; c++) digitalWrite(LIFT[c], LOW);
  liftPos += n;
}
void liftTurns(float turns) { liftSteps((long)(turns * liftStepsPerTurn())); }
long target(float turns) { return (long)(turns * liftStepsPerTurn()); }
void liftRaise() { liftSteps(target(raiseTurns) - liftPos); }
void liftLower() { liftSteps(-target(slackTurns) - liftPos); }

// SEAT THE BIT: turn the reel slowly for a bit more than 1/4 turn so the hex lines up with the socket,
// pausing so the head has time to drop in under its own weight. At full speed it spins past the
// lined-up spot before the head can fall, and the bit just rides on top of the socket.
unsigned long turnReel(float turns);
void seatBit(int dirSign) {
  unsigned int keep = stepUs;
  stepUs = 3000;
  for (int i = 0; i < 5; i++) { turnReel(dirSign * 0.06); delay(250); }   // 5 x 0.06 turn = 108 deg, more than the 60 deg the hex needs
  stepUs = keep;
}

unsigned long turnReel(float turns) {
  wound += turns;
  long n = (long)(fabs(turns) * HALF_STEPS_PER_TURN);
  int d = (turns >= 0) ? direction : -direction;
  unsigned long t0 = millis();
  for (long k = 0; k < n; k++) {
    if ((k & 255) == 0) pollBle();
    phase = (phase + d + 8) % 8;
    for (int c = 0; c < 4; c++) digitalWrite(COIL[c], SEQ[phase][c]);
    delayMicroseconds(stepUs);
  }
  for (int c = 0; c < 4; c++) digitalWrite(COIL[c], LOW);   // coils off: the worm locks and holds the lace
  return millis() - t0;
}

bool footIn() {
  bool on = readFsr() > threshold;
  digitalWrite(LED_BUILTIN, on ? HIGH : LOW);
  return on;
}

// wait until the foot is in (wantFoot = true) or out (false) for holdMs. Returns ms taken, or 0 on timeout / stop.
unsigned long waitFoot(bool wantFoot, unsigned long holdMs) {
  unsigned long t0 = millis(), since = 0;
  while (millis() - t0 < TIMEOUT_MS) {
    pollBle();
    if (stopRequested) return 0;
    if (footIn() == wantFoot) {
      if (since == 0) since = millis();
      if (millis() - since >= holdMs) return millis() - t0;
    } else {
      since = 0;
    }
    delay(20);
  }
  return 0;
}

// waits for Enter in the Serial Monitor or "n" from the phone
void waitEnter(const String &msg) {
  say(msg);
  while (Serial.available()) Serial.read();
  bleCmdReady = false;
  while (true) {
    pollBle();
    if (bleCmdReady) { bleCmdReady = false; break; }
    if (Serial.available()) { while (Serial.available()) { Serial.read(); delay(2); } break; }
    delay(10);
  }
}

void calibrate() {
  waitEnter("Put the EMPTY shoe on the sensor, then press Next.");
  baseline = readFsr();
  waitEnter("Now put your foot in, press down with your heel, then press Next.");
  footLevel = readFsr();
  threshold = baseline + (footLevel - baseline) / 2;
  say("empty=" + String(baseline) + " foot=" + String(footLevel) + " threshold=" + String(threshold));
  if (footLevel - baseline < 40) say("WARNING: small difference. Press harder or check the sensor wiring.");
  waitEnter("Take your foot out, then press Next.");
  say("Calibrated.");
}

void runCycles(int n) {
  stopRequested = false;
  if (threshold < 0) calibrate();
  shoeDown();
  liftRaise();
  say("CSV,cycle,foot_detected,seconds_to_detect,tighten_seconds,foot_left");
  for (int k = 1; k <= n; k++) {
    if (stopRequested) break;
    say("Cycle " + String(k) + ": put your foot in.");
    unsigned long tIn = waitFoot(true, HOLD_MS);
    if (stopRequested) break;
    if (tIn == 0) { say("CSV," + String(k) + ",false,,,"); continue; }
    say("Foot in. Lowering the motor onto the reel.");
    liftLower();
    delay(400);                          // funnel guides the bit down onto the worm socket
    say("Tightening.");
    seatBit(1);                                      // slow turn so the hex drops into the socket
    unsigned long tTight = turnReel(tightenTurns);
    say("Raising the motor.");
    liftRaise();
    say("Lifting the shoehorn. Step out.");
    shoeUp();
    unsigned long tOut = waitFoot(false, CLEAR_MS);
    shoeDown();
    say("CSV," + String(k) + ",true," + String(tIn / 1000.0, 2) + "," + String(tTight / 1000.0, 2) + "," + (tOut > 0 ? "true" : "false"));
  }
  if (stopRequested) { say("Stopped."); stopRequested = false; }
  else say("Done.");
}

// LOOSEN: drop into the funnel, run the worm backward by exactly what was wound in, lift away.
// (Unwinding more than that would start winding the cord the other way and tighten it again.)
void untie() {
  stopRequested = false;
  if (wound <= 0.05) { say("Nothing to loosen (count is 0). Use t-1 to loosen by hand, or e to reset."); return; }
  say("Loosening: lowering the motor onto the reel.");
  liftLower();
  delay(400);
  say("Letting the laces out (" + String(wound, 1) + " turns).");
  seatBit(-1);
  turnReel(-wound);
  wound = 0;
  liftRaise();
  say("Loose. Step out.");
}

// TAKE-OFF cycle: wait for the heel, then loosen.
void takeOff() {
  stopRequested = false;
  if (threshold < 0) calibrate();
  liftRaise();
  say("Put your heel on the sensor to take the shoe off.");
  if (waitFoot(true, HOLD_MS) == 0) { say(stopRequested ? "Stopped." : "No foot. Cancelled."); stopRequested = false; return; }
  untie();
}

void positions() {
  say("lift " + String((float)liftPos / liftStepsPerTurn(), 2) + " turns, shoehorn " +
      String(shoePos * 360.0 / HALF_STEPS_PER_TURN, 1) + " deg, threshold " + String(threshold) +
      ", laces wound in " + String(wound, 2) + " turns");
}

void handleCommand(String line) {
  line.trim();
  if (line.length() == 0) return;
  char cmd = line.charAt(0);
  float val = line.substring(1).toFloat();
  switch (cmd) {
    case 'k': calibrate(); break;
    case 'r': {
      unsigned long t0 = millis();
      while (millis() - t0 < 10000) { pollBle(); say(String(readFsr())); delay(250); }
      break;
    }
    case 's': shoeSteps(shoeTarget(val)); say("shoehorn " + String(shoePos * 360.0 / HALF_STEPS_PER_TURN, 1) + " deg above down"); break;
    case 'y': shoePos = 0; say("shoehorn zero set (down)"); break;
    case 'u': shoeUpDeg = val; say("UP = " + String(shoeUpDeg, 1) + " deg"); break;
    case 'm': liftTurns(val); say("lift " + String((float)liftPos / liftStepsPerTurn(), 2) + " turns from resting"); break;
    case 'z': liftPos = 0; say("lift zero set (resting on the reel)"); break;
    case 'h': raiseTurns = val; say("RAISE = " + String(raiseTurns, 2) + " turns"); break;
    case 'l': slackTurns = val; say("SLACK = " + String(slackTurns, 2) + " turns"); break;
    case 't': say("reel turn took " + String(turnReel(val) / 1000.0, 1) + " s, wound in " + String(wound, 2)); break;
    case 'v': stepUs = constrain((int)val, 800, 4000); say("step time = " + String(stepUs) + " us"); break;
    case 'c': runCycles(val > 0 ? (int)val : 5); break;
    case 'p': positions(); break;
    case 'o': untie(); break;
    case 'g': tightenTurns = val; say("TIGHTEN = " + String(tightenTurns, 2) + " motor turns"); break;
    case 'f': takeOff(); break;
    case 'e': wound = 0; say("count reset: laces loose"); break;
    case 'n': break;
    default: say("unknown command: " + line);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  if (!HAVE_RESISTOR) pinMode(FSR_PIN, INPUT_PULLUP);
  for (int c = 0; c < 4; c++) { pinMode(COIL[c], OUTPUT); digitalWrite(COIL[c], LOW); }
  for (int c = 0; c < 4; c++) { pinMode(LIFT[c], OUTPUT); digitalWrite(LIFT[c], LOW); }
  for (int c = 0; c < 4; c++) { pinMode(SHOE[c], OUTPUT); digitalWrite(SHOE[c], LOW); }
  delay(1500);
  if (BLE.begin()) {
    BLE.setLocalName("Unbent");
    BLE.setDeviceName("Unbent");
    BLE.setAdvertisedService(uartService);
    uartService.addCharacteristic(rxChar);
    uartService.addCharacteristic(txChar);
    BLE.addService(uartService);
    BLE.advertise();
    Serial.println("Bluetooth on: look for Unbent");
  } else {
    Serial.println("Bluetooth failed to start (Serial still works)");
  }
  say("Unbent dock ready. Commands: k r s y u m z h l t v c o f g e p n x");
}

void loop() {
  pollBle();
  if (stopRequested) stopRequested = false;            // x when nothing is running: ignore
  if (bleCmdReady) { bleCmdReady = false; handleCommand(bleCmd); }
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line == "x") return;
    handleCommand(line);
  }
}
