// ===== DS3231 time setter: Wire only, no RTClib =====
// Serial 115200. Commands:
//   "Tyyyy-mm-dd hh:mm:ss\n"  -> store time (ARMED)
//   "!"                       -> write stored time to RTC NOW
//   "?"                       -> print READY + RTC status
#include <Wire.h>

const uint8_t RTC_ADDR = 0x68;
char     lineBuf[24];
uint8_t  lineLen = 0;
bool     armed = false;
uint16_t pY;
uint8_t  pMo, pD, pH, pMi, pS;

uint8_t toBcd(uint8_t v)   { return ((v / 10) << 4) | (v % 10); }
uint8_t fromBcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

// Day of week: 1 = Sunday ... 7 = Saturday
uint8_t dowSun1(uint16_t y, uint8_t m, uint8_t d) {
  static const uint8_t t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y--;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7 + 1;
}

uint8_t readReg(uint8_t reg) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return 0xFF;
  if (Wire.requestFrom((int)RTC_ADDR, 1) != 1) return 0xFF;
  return Wire.read();
}

void writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

bool rtcWriteTime() {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write((uint8_t)0x00);
  Wire.write(toBcd(pS));
  Wire.write(toBcd(pMi));
  Wire.write(toBcd(pH));                    // bit6 = 0 -> 24 h mode
  Wire.write(dowSun1(pY, pMo, pD));
  Wire.write(toBcd(pD));
  Wire.write(toBcd(pMo));                   // century bit = 0
  Wire.write(toBcd((uint8_t)(pY - 2000)));
  if (Wire.endTransmission() != 0) return false;

  uint8_t st = readReg(0x0F);               // clear Oscillator Stop Flag
  if (st != 0xFF) writeReg(0x0F, st & ~0x80);
  return true;
}

bool rtcReadTime(uint16_t &y, uint8_t &mo, uint8_t &d,
                 uint8_t &h, uint8_t &mi, uint8_t &s) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write((uint8_t)0x00);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)RTC_ADDR, 7) != 7) return false;

  s  = fromBcd(Wire.read() & 0x7F);
  mi = fromBcd(Wire.read() & 0x7F);
  uint8_t hr = Wire.read();
  Wire.read();                              // day of week (unused)
  d  = fromBcd(Wire.read() & 0x3F);
  mo = fromBcd(Wire.read() & 0x1F);
  y  = 2000 + fromBcd(Wire.read());

  if (hr & 0x40) {                          // RTC was in 12 h mode
    h = fromBcd(hr & 0x1F);
    if (h == 12) h = 0;
    if (hr & 0x20) h += 12;
  } else {
    h = fromBcd(hr & 0x3F);
  }
  return true;
}

void printStatus() {
  uint8_t st = readReg(0x0F);
  Serial.print(F("READY  RTC "));
  if (st == 0xFF) Serial.println(F("NOT FOUND (check SDA=A4, SCL=A5, VCC, GND)"));
  else if (st & 0x80) Serial.println(F("found, OSF=1 (time was lost / never set)"));
  else Serial.println(F("found, OSF=0"));
}

uint16_t num(const char *p, uint8_t n) {
  uint16_t v = 0;
  for (uint8_t i = 0; i < n; i++) {
    if (p[i] < '0' || p[i] > '9') return 0xFFFF;
    v = v * 10 + (p[i] - '0');
  }
  return v;
}

// "Tyyyy-mm-dd hh:mm:ss" = 20 chars
void parseLine() {
  if (lineLen == 1 && lineBuf[0] == '!') {
    if (!armed) { Serial.println(F("ERR not armed")); return; }
    bool ok = rtcWriteTime();
    armed = false;
    Serial.println(ok ? F("SET OK") : F("ERR RTC write failed"));
    return;
  }
  if (lineLen == 1 && lineBuf[0] == '?') {
    printStatus();
    return;
  }

  armed = false;
  if (lineLen != 20 || lineBuf[0] != 'T' ||
      lineBuf[5] != '-' || lineBuf[8] != '-' ||
      lineBuf[11] != ' ' || lineBuf[14] != ':' || lineBuf[17] != ':') {
    Serial.println(F("ERR format"));
    return;
  }

  const char *p = lineBuf + 1;
  uint16_t y  = num(p, 4);
  uint16_t mo = num(p + 5, 2);
  uint16_t d  = num(p + 8, 2);
  uint16_t h  = num(p + 11, 2);
  uint16_t mi = num(p + 14, 2);
  uint16_t s  = num(p + 17, 2);

  if (y < 2000 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 ||
      h > 23 || mi > 59 || s > 59) {
    Serial.println(F("ERR range"));
    return;
  }

  pY = y; pMo = mo; pD = d; pH = h; pMi = mi; pS = s;
  armed = true;
  Serial.println(F("ARMED"));
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (lineLen > 0) parseLine();
      lineLen = 0;
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    } else {
      lineLen = 0; // overflow discard
    }
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  printStatus();
}

void loop() {
  handleSerial();

  static uint32_t lastPoll = 0, lastErr = 0;
  static uint8_t  lastSec = 255;

  if (millis() - lastPoll >= 50) {
    lastPoll = millis();
    uint16_t y; uint8_t mo, d, h, mi, s;
    if (rtcReadTime(y, mo, d, h, mi, s)) {
      if (s != lastSec) {
        lastSec = s;
        char b[24];
        snprintf(b, sizeof(b), "%04u-%02u-%02u %02u:%02u:%02u", y, mo, d, h, mi, s);
        Serial.println(b);
      }
    } else if (millis() - lastErr >= 1000) {
      lastErr = millis();
      Serial.println(F("RTC NOT FOUND"));
    }
  }
}
