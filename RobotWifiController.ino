#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

unsigned long lct = 0;
int spd = 0;
String dir = "S";

const char* ssid = "RC_CAR_WIFI";
const char* password = "12345678";

ESP8266WebServer server(80);

// ========================
//   PIN MOTOR (OPTIMAL)
// ========================
#define IN_1 5      // D1 motor kanan maju
#define IN_2 4      // D2 motor kanan mundur
#define ENA 14      // D5 PWM kanan

#define IN_3 13     // D7 motor kiri maju
#define IN_4 15     // D8 motor kiri mundur
#define ENB 12      // D6 PWM kiri

// ========== TUNABLE PARAMETERS ==========
int correctionRight = -5;    // compensation add to base (kanan)
int correctionLeft  = +5;    // compensation add to base (kiri)
int minPWM = 40;             // minimal PWM agar motor mulai bergerak (disarankan 30-80 tergantung motor)
const unsigned long WATCHDOG_MS = 350; // waktu auto-stop (ms)

// smoothing / ramp
const int RAMP_STEP = 6;     // berapa increment per loop menuju target (nilai lebih besar = lebih responsif tapi kurang halus)
const int LOOP_DELAY_MS = 10; // delay tiap loop utama (kontrol frekuensi update)

// diagonal scale (1/sqrt(2)) agar magnitudo total tetap sama saat diagonal
const float DIAG_SCALE = 0.70710678;

// ================= runtime variables =================
int targetSpdR = 0;
int targetSpdL = 0;
int curSpdR = 0;
int curSpdL = 0;

void setup() {
  Serial.begin(115200);

  pinMode(ENA, OUTPUT);
  pinMode(IN_1, OUTPUT);
  pinMode(IN_2, OUTPUT);
  pinMode(IN_3, OUTPUT);
  pinMode(IN_4, OUTPUT);
  pinMode(ENB, OUTPUT);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, password);
  
  IPAddress myIP = WiFi.softAPIP();
  Serial.print("AP IP address : ");
  Serial.println(myIP);

  // PWM HALUS
  analogWriteRange(1023);
  analogWriteFreq(1500);

  stopRobot();

  server.on("/command", handleCommand);
  // optional: endpoint untuk set calibration via web
  server.on("/calibrate", handleCalibrate);
  server.begin();
}

void loop() {
  server.handleClient();

  // auto-stop watchdog
  if (millis() - lct > WATCHDOG_MS) {
    // set target ke 0 tapi jangan langsung mematikan pin arah (biar ramp ke 0)
    targetSpdR = 0;
    targetSpdL = 0;
  }

  // ramp motors towards target
  rampToTarget();

  // apply current speed to hardware (set direction + pwm)
  applyMotor(curSpdR, curSpdL);

  delay(LOOP_DELAY_MS);
}


void handleCommand() {
  // read command and params
  dir = server.arg("dir");
  spd = server.arg("spd").toInt();
  spd = constrain(spd, 0, 255);

  // allow optional calibration in same request (convenience)
  if (server.hasArg("corrR")) correctionRight = server.arg("corrR").toInt();
  if (server.hasArg("corrL")) correctionLeft = server.arg("corrL").toInt();
  if (server.hasArg("minPWM")) minPWM = server.arg("minPWM").toInt();

  // ensure minPWM reasonable
  minPWM = constrain(minPWM, 0, 200);

  // if speed >0 but below min, bump to min
  if (spd > 0 && spd < minPWM) spd = minPWM;

  lct = millis();

  // update targetSpdR/L depending on direction
  if (dir == "F")           setForward(spd);
  else if (dir == "B")      setBack(spd);
  else if (dir == "L")      setLeft(spd);
  else if (dir == "R")      setRight(spd);
  else if (dir == "I")      setForwardRight(spd);
  else if (dir == "G")      setForwardLeft(spd);
  else if (dir == "J")      setBackRight(spd);
  else if (dir == "H")      setBackLeft(spd);
  else                      setStop();

  server.send(200, "text/plain", "CMD OK");
}


void handleCalibrate() {
  // example: /calibrate?corrR=-3&corrL=4&minPWM=50
  if (server.hasArg("corrR")) correctionRight = server.arg("corrR").toInt();
  if (server.hasArg("corrL")) correctionLeft = server.arg("corrL").toInt();
  if (server.hasArg("minPWM")) minPWM = server.arg("minPWM").toInt();

  minPWM = constrain(minPWM, 0, 200);

  String resp = "OK corrR=" + String(correctionRight) + " corrL=" + String(correctionLeft) + " minPWM=" + String(minPWM);
  server.send(200, "text/plain", resp);
}

// ---------------- set target helpers ----------------
void setForward(int speed) {
  int spdR, spdL;
  calcBaseSpeed(speed, spdR, spdL);
  // forward both same direction (positive = forward)
  targetSpdR = spdR;
  targetSpdL = spdL;
  // store direction states into digital pins will be applied in applyMotor()
}
void setBack(int speed) {
  int spdR, spdL;
  calcBaseSpeed(speed, spdR, spdL);
  targetSpdR = -spdR;
  targetSpdL = -spdL;
}
void setRight(int speed) {
  int spdR, spdL;
  calcBaseSpeed(speed, spdR, spdL);
  // right turn: left wheel faster, right wheel slower (subtract)
  targetSpdR = 0; // reduce right wheel
  targetSpdL = spdL;
}
void setLeft(int speed) {
  int spdR, spdL;
  calcBaseSpeed(speed, spdR, spdL);
  targetSpdR = spdR;
  targetSpdL = 0; // reduce left wheel
}
void setForwardRight(int speed) {
  int spdR, spdL;
  calcBaseSpeed(speed, spdR, spdL);
  // diagonal: scale both by DIAG_SCALE; to turn right, reduce right further
  int diagR = max(minPWM, (int)(spdR * DIAG_SCALE * 0.6)); // right wheel reduced to make turn
  int diagL = max(minPWM, (int)(spdL * DIAG_SCALE));
  targetSpdR = diagR;
  targetSpdL = diagL;
}
void setForwardLeft(int speed) {
  int spdR, spdL;
  calcBaseSpeed(speed, spdR, spdL);
  int diagL = max(minPWM, (int)(spdL * DIAG_SCALE * 0.6));
  int diagR = max(minPWM, (int)(spdR * DIAG_SCALE));
  targetSpdR = diagR;
  targetSpdL = diagL;
}
void setBackRight(int speed) {
  int spdR, spdL;
  calcBaseSpeed(speed, spdR, spdL);
  int diagR = -max(minPWM, (int)(spdR * DIAG_SCALE * 0.6));
  int diagL = -max(minPWM, (int)(spdL * DIAG_SCALE));
  targetSpdR = diagR;
  targetSpdL = diagL;
}
void setBackLeft(int speed) {
  int spdR, spdL;
  calcBaseSpeed(speed, spdR, spdL);
  int diagL = -max(minPWM, (int)(spdL * DIAG_SCALE * 0.6));
  int diagR = -max(minPWM, (int)(spdR * DIAG_SCALE));
  targetSpdR = diagR;
  targetSpdL = diagL;
}
void setStop() {
  targetSpdR = 0;
  targetSpdL = 0;
}


// base calculation: apply correction offsets (returns positive values)
void calcBaseSpeed(int base, int &spdR, int &spdL) {
  // apply corrections and ensure within 0..255
  int r = base + correctionRight;
  int l = base + correctionLeft;
  r = constrain(r, 0, 255);
  l = constrain(l, 0, 255);

  // ensure minimum if base>0
  if (base > 0) {
    if (r < minPWM) r = minPWM;
    if (l < minPWM) l = minPWM;
  }

  spdR = r;
  spdL = l;
}


// ramp curSpd toward targetSpd
void rampToTarget() {
  // ramp right
  if (curSpdR < targetSpdR) {
    curSpdR = min(curSpdR + RAMP_STEP, targetSpdR);
  } else if (curSpdR > targetSpdR) {
    curSpdR = max(curSpdR - RAMP_STEP, targetSpdR);
  }
  // ramp left
  if (curSpdL < targetSpdL) {
    curSpdL = min(curSpdL + RAMP_STEP, targetSpdL);
  } else if (curSpdL > targetSpdL) {
    curSpdL = max(curSpdL - RAMP_STEP, targetSpdL);
  }
}

// apply cur speeds to hardware; curSpd may be negative (meaning reverse)
void applyMotor(int curR, int curL) {
  // Right motor
  if (curR > 0) {
    digitalWrite(IN_1, LOW);
    digitalWrite(IN_2, HIGH); // forward
    int pwm = map(abs(curR), 0, 255, 0, 1023);
    analogWrite(ENA, pwm);
  } else if (curR < 0) {
    digitalWrite(IN_1, HIGH);
    digitalWrite(IN_2, LOW); // backward
    int pwm = map(abs(curR), 0, 255, 0, 1023);
    analogWrite(ENA, pwm);
  } else {
    digitalWrite(IN_1, LOW);
    digitalWrite(IN_2, LOW);
    analogWrite(ENA, 0);
  }

  // Left motor
  if (curL > 0) {
    digitalWrite(IN_3, LOW);
    digitalWrite(IN_4, HIGH); // forward
    int pwm = map(abs(curL), 0, 255, 0, 1023);
    analogWrite(ENB, pwm);
  } else if (curL < 0) {
    digitalWrite(IN_3, HIGH);
    digitalWrite(IN_4, LOW); // backward
    int pwm = map(abs(curL), 0, 255, 0, 1023);
    analogWrite(ENB, pwm);
  } else {
    digitalWrite(IN_3, LOW);
    digitalWrite(IN_4, LOW);
    analogWrite(ENB, 0);
  }

  // optional serial debug (comment out if too verbose)
  static unsigned long lastLog = 0;
  if (millis() - lastLog > 250) {
    lastLog = millis();
    Serial.printf("TgtR=%d TgtL=%d CurR=%d CurL=%d corrR=%d corrL=%d minPWM=%d\n",
                  targetSpdR, targetSpdL, curSpdR, curSpdL, correctionRight, correctionLeft, minPWM);
  }
}

void stopRobot() {
  targetSpdR = 0;
  targetSpdL = 0;
  curSpdR = 0;
  curSpdL = 0;

  digitalWrite(IN_1, LOW);
  digitalWrite(IN_2, LOW);
  analogWrite(ENA, 0);

  digitalWrite(IN_3, LOW);
  digitalWrite(IN_4, LOW);
  analogWrite(ENB, 0);
}
