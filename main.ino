#include "arduinoFFT.h"
#include <math.h>
#include <OneWire.h>
#include <avr/io.h>

#define PIN_FFT A0
#define PIN_FAN_SENSOR A2
#define PIN_PWM 11
#define ONE_WIRE_PIN 10
#define RELAY_PIN 12
#define LED_PIN 9
#define BUZZER_PIN 8

#define CLK1 22
#define DIO1 24
#define CLK2 26
#define DIO2 28
#define CLK3 30
#define DIO3 32

#define RELAY_ON LOW
#define RELAY_OFF HIGH

const uint16_t SAMPLES = 128;
double vReal[SAMPLES];
double vImag[SAMPLES];
const float ALPHA = 0.15;
float filteredFreq = 0;
bool firstFreq = true;
const unsigned long SAMPLING_INTERVAL_US = 500;

const float FREQ_EMPTY = 451.32;
const float MODEL_A = 0.0003768;
const float MODEL_B = -0.002523;
const float MODEL_C = 451.32;

const int POLES = 2;
float targetRPS = 20.0;
int sensorMax = 0;
int sensorMin = 1023;
bool fanCalibrated = false;
unsigned long fanCalibStart = 0;
const unsigned long FAN_CALIB_TIME = 3000;
unsigned long lastPulseTime = 0;
unsigned long lastPulseReceived = 0;
bool aboveThreshold = false;
float rps = 0;
float kP = 0.5;
float kI = 1.0;
float kD = 0.05;
float errorPrev = 0;
float integral = 0;
float pwmValue = 400.0;
unsigned long lastPIDTime = 0;

OneWire ds(ONE_WIRE_PIN);
float targetTemp = 0;
float currentTemp = 0;
bool heatingActive = false;
bool heatingDone = false;
float marginOn = 1.0;
float marginOff = 0.3;
unsigned long lastBeep = 0;
bool beepState = false;
unsigned long lastTempRead = 0;
const unsigned long TEMP_INTERVAL = 1000;

float measuredWeight = 0;
bool weightMeasured = false;
unsigned long weightStableStart = 0;
const unsigned long WEIGHT_STABLE_TIME = 3000;
float lastWeight = 0;
const float WEIGHT_THRESHOLD = 10.0;

enum SystemState {
  STATE_FAN_CALIB,
  STATE_WAIT_WEIGHT,
  STATE_HEATING,
  STATE_DONE
};
SystemState state = STATE_FAN_CALIB;

uint8_t seg[] = {
  0x3f, 0x06, 0x5b, 0x4f,
  0x66, 0x6d, 0x7d, 0x07,
  0x7f, 0x6f
};

uint8_t TEXT_CAL[4]  = { 0x39, 0x77, 0x38, 0x00 };
uint8_t TEXT_GO[4]   = { 0x3d, 0x3f, 0x00, 0x00 };
uint8_t TEXT_DASH[4] = { 0x40, 0x40, 0x40, 0x40 };
uint8_t TEXT_DONE[4] = { 0x5e, 0x3f, 0x54, 0x79 };
uint8_t TEXT_HEAT[4] = { 0x76, 0x79, 0x77, 0x78 };

void startTM(int clk, int dio) {
  pinMode(dio, OUTPUT);
  digitalWrite(dio, HIGH);
  digitalWrite(clk, HIGH);
  delayMicroseconds(5);
  digitalWrite(dio, LOW);
}

void stopTM(int clk, int dio) {
  digitalWrite(clk, LOW);
  digitalWrite(dio, LOW);
  delayMicroseconds(5);
  digitalWrite(clk, HIGH);
  delayMicroseconds(5);
  digitalWrite(dio, HIGH);
}

void writeByte(int clk, int dio, uint8_t b) {
  for (int i = 0; i < 8; i++) {
    digitalWrite(clk, LOW);
    delayMicroseconds(5);
    digitalWrite(dio, (b >> i) & 1);
    delayMicroseconds(5);
    digitalWrite(clk, HIGH);
    delayMicroseconds(5);
  }
  digitalWrite(clk, LOW);
  pinMode(dio, INPUT);
  delayMicroseconds(5);
  digitalWrite(clk, HIGH);
  delayMicroseconds(5);
  pinMode(dio, OUTPUT);
}

void showFloat1d(int clk, int dio, float val) {
  int v = (int)(val * 10);
  if (v > 9999) v = 9999;
  if (v < 0) v = 0;
  startTM(clk, dio);
  writeByte(clk, dio, 0x40);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0xC0);
  writeByte(clk, dio, (v / 1000) % 10 > 0 ? seg[(v / 1000) % 10] : 0x00);
  writeByte(clk, dio, seg[(v / 100) % 10]);
  writeByte(clk, dio, seg[(v / 10) % 10] | 0x80);
  writeByte(clk, dio, seg[v % 10]);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0x88 | 7);
  stopTM(clk, dio);
}

void showFloat2d(int clk, int dio, float val) {
  int v = (int)(val * 100);
  if (v > 9999) v = 9999;
  if (v < 0) v = 0;
  startTM(clk, dio);
  writeByte(clk, dio, 0x40);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0xC0);
  writeByte(clk, dio, seg[(v / 1000) % 10]);
  writeByte(clk, dio, seg[(v / 100) % 10] | 0x80);
  writeByte(clk, dio, seg[(v / 10) % 10]);
  writeByte(clk, dio, seg[v % 10]);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0x88 | 7);
  stopTM(clk, dio);
}

void showInt(int clk, int dio, int val) {
  if (val > 9999) val = 9999;
  if (val < 0) val = 0;
  int d1 = (val / 1000) % 10;
  int d2 = (val / 100) % 10;
  int d3 = (val / 10) % 10;
  int d4 = val % 10;
  startTM(clk, dio);
  writeByte(clk, dio, 0x40);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0xC0);
  writeByte(clk, dio, d1 > 0 ? seg[d1] : 0x00);
  writeByte(clk, dio, (d1 > 0 || d2 > 0) ? seg[d2] : 0x00);
  writeByte(clk, dio, (d1 > 0 || d2 > 0 || d3 > 0) ? seg[d3] : 0x00);
  writeByte(clk, dio, seg[d4]);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0x88 | 7);
  stopTM(clk, dio);
}

void showText(int clk, int dio, uint8_t data[]) {
  startTM(clk, dio);
  writeByte(clk, dio, 0x40);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0xC0);
  for (int i = 0; i < 4; i++) writeByte(clk, dio, data[i]);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0x88 | 7);
  stopTM(clk, dio);
}

void clearDisplay(int clk, int dio) {
  startTM(clk, dio);
  writeByte(clk, dio, 0x40);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0xC0);
  for (int i = 0; i < 4; i++) writeByte(clk, dio, 0x00);
  stopTM(clk, dio);
  startTM(clk, dio);
  writeByte(clk, dio, 0x88 | 7);
  stopTM(clk, dio);
}

float measureFreq() {
  for (uint16_t i = 0; i < SAMPLES; i++) {
    unsigned long t = micros();
    vReal[i] = (double)analogRead(PIN_FFT);
    vImag[i] = 0.0;
    while ((micros() - t) < SAMPLING_INTERVAL_US);
  }
  float sf = 1000000.0 / (float)SAMPLING_INTERVAL_US;
  double sum = 0;
  for (uint16_t i = 0; i < SAMPLES; i++) sum += vReal[i];
  double dc = sum / SAMPLES;
  for (uint16_t i = 0; i < SAMPLES; i++) vReal[i] -= dc;

  ArduinoFFT<double> FFT = ArduinoFFT<double>(vReal, vImag, SAMPLES, sf);
  FFT.windowing(FFT_WIN_TYP_HAMMING, FFT_FORWARD);
  FFT.compute(FFT_FORWARD);
  FFT.complexToMagnitude();

  double pm = 0;
  uint16_t pb = 1;
  for (uint16_t i = 1; i < (SAMPLES / 2); i++) {
    if (vReal[i] > pm) { pm = vReal[i]; pb = i; }
  }
  float freq = (float)pb * sf / (float)SAMPLES;
  if (pb > 1 && pb < (SAMPLES / 2 - 1)) {
    double y0 = vReal[pb - 1], y1 = vReal[pb], y2 = vReal[pb + 1];
    double d = y0 - 2.0 * y1 + y2;
    if (d != 0) freq = ((float)pb + 0.5 * (y0 - y2) / d) * sf / (float)SAMPLES;
  }
  if (firstFreq) { filteredFreq = freq; firstFreq = false; }
  else { filteredFreq = ALPHA * freq + (1.0 - ALPHA) * filteredFreq; }
  return filteredFreq;
}

float freqToWeight(float freq) {
  float discriminant = MODEL_B * MODEL_B - 4.0 * MODEL_A * (MODEL_C - freq);
  if (discriminant < 0) return 0;
  float w = (-MODEL_B + sqrt(discriminant)) / (2.0 * MODEL_A);
  if (w < 0) return 0;
  return w;
}

float readTemp() {
  byte d[2];
  ds.reset();
  ds.skip();
  ds.write(0x44);
  delay(750);
  ds.reset();
  ds.skip();
  ds.write(0xBE);
  d[0] = ds.read();
  d[1] = ds.read();
  int raw = (d[1] << 8) | d[0];
  return raw / 16.0;
}

void setupPWM10bit() {
  pinMode(PIN_PWM, OUTPUT);
  TCCR1A = _BV(COM1A1) | _BV(WGM11) | _BV(WGM10);
  TCCR1B = _BV(WGM12) | _BV(CS10);
  OCR1A = 400;
}

void writePWM10bit(int value) {
  OCR1A = constrain(value, 0, 1023);
}

void updateFanPID(unsigned long nowMillis) {
  if (nowMillis - lastPIDTime >= 20) {
    float dt = (nowMillis - lastPIDTime) / 1000.0;
    lastPIDTime = nowMillis;
    float error = targetRPS - rps;
    integral += error * dt;
    integral = constrain(integral, -200, 200);
    float derivative = (error - errorPrev) / dt;
    errorPrev = error;
    float output = (kP * error) + (kI * integral) + (kD * derivative);
    pwmValue = constrain(pwmValue + output * 4.0, 0, 1023);
    writePWM10bit((int)pwmValue);
  }
}

void updateFanSensor() {
  int val = analogRead(PIN_FAN_SENSOR);
  unsigned long nowMicros = micros();

  if (!fanCalibrated) {
    if (val > sensorMax) sensorMax = val;
    if (val < sensorMin) sensorMin = val;
    if (millis() - fanCalibStart >= FAN_CALIB_TIME) {
      fanCalibrated = true;
    }
    return;
  }

  int threshold = (sensorMax + sensorMin) / 2;
  int hysteresis = (sensorMax - sensorMin) / 6;

  if (!aboveThreshold && val > threshold + hysteresis) {
    aboveThreshold = true;
    if (lastPulseTime > 0) {
      unsigned long interval = nowMicros - lastPulseTime;
      rps = 1000000.0 / (interval * POLES);
    }
    lastPulseTime = nowMicros;
    lastPulseReceived = nowMicros;
  }
  if (aboveThreshold && val < threshold - hysteresis) {
    aboveThreshold = false;
  }

  if (nowMicros - lastPulseReceived > 500000) rps = 0;

  if (val > sensorMax) sensorMax = val;
  if (val < sensorMin) sensorMin = val;
}

void setup() {
  Serial.begin(115200);

  pinMode(CLK1, OUTPUT);
  pinMode(DIO1, OUTPUT);
  pinMode(CLK2, OUTPUT);
  pinMode(DIO2, OUTPUT);
  pinMode(CLK3, OUTPUT);
  pinMode(DIO3, OUTPUT);

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, RELAY_OFF);

  setupPWM10bit();
  fanCalibStart = millis();

  showText(CLK1, DIO1, TEXT_CAL);
  showText(CLK2, DIO2, TEXT_DASH);
  showText(CLK3, DIO3, TEXT_DASH);

  state = STATE_FAN_CALIB;
}

void loop() {
  unsigned long nowMillis = millis();

  updateFanSensor();

  switch (state) {

    case STATE_FAN_CALIB: {
      if (fanCalibrated) {
        state = STATE_WAIT_WEIGHT;
        showText(CLK1, DIO1, TEXT_GO);
        clearDisplay(CLK2, DIO2);
        clearDisplay(CLK3, DIO3);
      }
      break;
    }

    case STATE_WAIT_WEIGHT: {
      float freq = measureFreq();
      float weight = freqToWeight(freq);
      if (weight < 0) weight = 0;
      if (weight > 800) weight = 800;
      int wr = ((int)(weight + 5)) / 10 * 10;

      showFloat1d(CLK1, DIO1, freq);
      showInt(CLK2, DIO2, wr);
      clearDisplay(CLK3, DIO3);

      if (abs(weight - lastWeight) < WEIGHT_THRESHOLD) {
        if (weightStableStart == 0) weightStableStart = nowMillis;
        if (nowMillis - weightStableStart >= WEIGHT_STABLE_TIME && weight > 20) {
          measuredWeight = weight;
          weightMeasured = true;
          targetTemp = 0.025 * measuredWeight + 30.0;
          heatingActive = true;
          heatingDone = false;
          state = STATE_HEATING;
          lastTempRead = 0;
          showText(CLK1, DIO1, TEXT_HEAT);
        }
      } else {
        weightStableStart = 0;
      }
      lastWeight = weight;

      updateFanPID(nowMillis);
      break;
    }

    case STATE_HEATING: {
      updateFanPID(nowMillis);

      if (nowMillis - lastTempRead >= TEMP_INTERVAL) {
        lastTempRead = nowMillis;
        currentTemp = readTemp();

        if (currentTemp < targetTemp - marginOn) {
          digitalWrite(RELAY_PIN, RELAY_ON);
          digitalWrite(LED_PIN, HIGH);
        } else if (currentTemp >= targetTemp - marginOff) {
          digitalWrite(RELAY_PIN, RELAY_OFF);
          digitalWrite(LED_PIN, LOW);
        }

        showFloat2d(CLK1, DIO1, targetTemp);
        showInt(CLK2, DIO2, (int)measuredWeight);
        showFloat2d(CLK3, DIO3, currentTemp);

        if (currentTemp >= targetTemp) {
          state = STATE_DONE;
          digitalWrite(RELAY_PIN, RELAY_OFF);
          digitalWrite(LED_PIN, LOW);
          digitalWrite(BUZZER_PIN, HIGH);
          delay(3000);
          digitalWrite(BUZZER_PIN, LOW);
          showFloat2d(CLK1, DIO1, targetTemp);
          showText(CLK2, DIO2, TEXT_DONE);
          showFloat2d(CLK3, DIO3, currentTemp);
          Serial.print("DONE W=");
          Serial.print(measuredWeight, 0);
          Serial.print(" T=");
          Serial.println(currentTemp, 2);
        }
      }

      if (state == STATE_HEATING) {
        if (nowMillis - lastBeep > 300) {
          lastBeep = nowMillis;
          beepState = !beepState;
          digitalWrite(BUZZER_PIN, beepState);
        }
      }
      break;
    }

    case STATE_DONE: {
      updateFanPID(nowMillis);
      delay(5000);
      weightMeasured = false;
      weightStableStart = 0;
      lastWeight = 0;
      heatingActive = false;
      heatingDone = false;
      state = STATE_WAIT_WEIGHT;
      showText(CLK1, DIO1, TEXT_GO);
      clearDisplay(CLK2, DIO2);
      clearDisplay(CLK3, DIO3);
      break;
    }
  }

  delay(2);
}
