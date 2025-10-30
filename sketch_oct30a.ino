// white -> red -> black behavior, faster transitions, black reset by long press
// Hardware: common-anode RGB: U->5V, R->220Ω->D9, G->220Ω->D10, B->220Ω->D11
// Button: IN->D2 using INPUT_PULLUP (pressed = LOW)

const int BUTTON_PIN = 2;
const int R_PIN = 9;
const int G_PIN = 10;
const int B_PIN = 11;

// phase: 0.0 = white, 1.0 = red, 2.0 = black
float phaseVal = 0.0f;
const float PHASE_TO_RED = 1.0f;
const float PHASE_TO_BLACK = 2.0f;

// tuned faster params
const float STEP = 0.12f;                // larger step per press
const unsigned long HOLD_INTERVAL = 120; // ms between hold steps
const float RED_DECAY_PER_SEC = 0.30f;   // decay per second when idle in red region (red->white)
const unsigned long DEBOUNCE_MS = 30;

const unsigned long BLACK_LONG_RESET_MS = 1000UL; // hold 1s in black to reset to white

// internal state
unsigned long lastHoldTime = 0;
unsigned long lastBounceTime = 0;
unsigned long lastDecayTime = 0;

bool lastStablePressed = false; // debounced pressed state
bool blackPressing = false;
unsigned long blackPressStart = 0;

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP); // use pullup: pressed = LOW
  pinMode(R_PIN, OUTPUT);
  pinMode(G_PIN, OUTPUT);
  pinMode(B_PIN, OUTPUT);

  phaseVal = 0.0f; // start white
  lastDecayTime = millis();
  lastHoldTime = millis();
}

void loop() {
  unsigned long now = millis();
  int raw = digitalRead(BUTTON_PIN); // with INPUT_PULLUP: LOW when pressed

  // debounce: require stable reading for DEBOUNCE_MS
  static int lastRaw = HIGH;
  static unsigned long lastChangeTime = 0;
  if (raw != lastRaw) {
    lastChangeTime = now;
    lastRaw = raw;
  }
  if (now - lastChangeTime < DEBOUNCE_MS) {
    // still bouncing
  } else {
    bool isPressed = (raw == LOW); // pressed when LOW with INPUT_PULLUP

    // edge detection (stable)
    if (isPressed && !lastStablePressed) {
      // press edge -> advance once immediately
      handlePressEdge();
      lastHoldTime = now;
      lastStablePressed = true;
    } else if (!isPressed && lastStablePressed) {
      // release
      lastStablePressed = false;
      // cancel black hold tracking if released early
      blackPressing = false;
      blackPressStart = 0;
    }

    // while pressed, handle hold-repeat or black-long-press
    if (isPressed) {
      if (phaseVal >= PHASE_TO_BLACK - 0.0001f) {
        if (!blackPressing) {
          blackPressing = true;
          blackPressStart = now;
        } else {
          if (now - blackPressStart >= BLACK_LONG_RESET_MS) {
            phaseVal = 0.0f;
            blackPressing = false;
            blackPressStart = 0;
            lastDecayTime = now;
            Serial.println("Black long-press -> reset to white");
          }
        }
      } else {
        // normal hold repeat
        if (now - lastHoldTime >= HOLD_INTERVAL) {
          applyHoldStep();
          lastHoldTime = now;
        }
        // reset decay baseline while pressing
        lastDecayTime = now;
      }
    } else {
      // not pressed: apply decay when in red region (0 < phase <= 1)
      if (phaseVal > 0.0f && phaseVal <= PHASE_TO_RED) {
        if (now - lastDecayTime >= 80) {
          float seconds = (now - lastDecayTime) / 1000.0f;
          float dec = RED_DECAY_PER_SEC * seconds;
          phaseVal -= dec;
          if (phaseVal < 0.0f) phaseVal = 0.0f;
          lastDecayTime = now;
        }
      } else {
        lastDecayTime = now;
      }
    }
  }

  // clamp
  if (phaseVal < 0.0f) phaseVal = 0.0f;
  if (phaseVal > PHASE_TO_BLACK) phaseVal = PHASE_TO_BLACK;

  updateLedFromPhase(phaseVal);

  // debug print occasionally
  static unsigned long lastPrint = 0;
  if (now - lastPrint >= 500) {
    Serial.print("phase="); Serial.print(phaseVal, 3);
    Serial.print(" pressed="); Serial.print(lastStablePressed ? "Y" : "N");
    Serial.print(" blackPressing="); Serial.println(blackPressing ? "Y" : "N");
    lastPrint = now;
  }

  delay(6);
}

void handlePressEdge() {
  // Only advance when clear stable edge detected
  if (phaseVal >= PHASE_TO_BLACK - 0.0001f) {
    // entering/staying black: start black hold tracking
    blackPressing = true;
    blackPressStart = millis();
    return;
  }
  phaseVal += STEP;
  if (phaseVal > PHASE_TO_BLACK) phaseVal = PHASE_TO_BLACK;
  lastDecayTime = millis();
  Serial.print("Press edge -> phase=");
  Serial.println(phaseVal, 3);
}

void applyHoldStep() {
  if (phaseVal >= PHASE_TO_BLACK - 0.0001f) return;
  phaseVal += STEP;
  if (phaseVal > PHASE_TO_BLACK) phaseVal = PHASE_TO_BLACK;
  lastDecayTime = millis();
  Serial.print("Hold step -> phase=");
  Serial.println(phaseVal, 3);
}

// Map phase to RGB for white -> red -> black:
// phase 0..1 : white->red : R stays 255, G/B fade 255->0
// phase 1..2 : red->black : R fades 255->0, G/B = 0
void updateLedFromPhase(float p) {
  int r = 0, g = 0, b = 0;
  if (p <= PHASE_TO_RED) {
    float t = p / PHASE_TO_RED; // 0..1
    r = 255;
    g = (int)((1.0f - t) * 255.0f + 0.5f);
    b = (int)((1.0f - t) * 255.0f + 0.5f);
  } else {
    float t = (p - PHASE_TO_RED) / (PHASE_TO_BLACK - PHASE_TO_RED); // 0..1
    r = (int)((1.0f - t) * 255.0f + 0.5f);
    g = 0;
    b = 0;
  }
  writeCommonAnode(r, g, b);
}

void writeCommonAnode(int r, int g, int b) {
  r = constrain(r, 0, 255);
  g = constrain(g, 0, 255);
  b = constrain(b, 0, 255);
  analogWrite(R_PIN, 255 - r);
  analogWrite(G_PIN, 255 - g);
  analogWrite(B_PIN, 255 - b);
}
