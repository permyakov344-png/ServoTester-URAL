// ================================================
// 🔥 FINAL BUILD v52.0 - GHOSTING FIX
// ================================================
// ✅ Исправлено: Область очистки расширена вверх (Y=60), 
//    чтобы полностью стирать надпись "CALIBRATION MODE" (Y=61).
// ✅ "Верхушки" больше не остаются.
// ✅ Остальное: Без изменений (координаты, логика, LED, троттлинг).
// ================================================

#define USE_INA219 true

#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <Preferences.h>
#if USE_INA219
  #include <INA219_WE.h>
  #include <ESP32Servo.h>
#else
  class Servo { public: void attach(int p, int mn=544, int mx=2400){} void write(int v){} };
#endif

// ===== ПИНЫ =====
#define ENC_CLK  2
#define ENC_DT   3
#define ENC_SW   0
#define LED_PIN  16 

#define TFT_CS   14
#define TFT_DC   15
#define TFT_RST  21
#define TFT_BL   22
#define TFT_MOSI 6
#define TFT_SCLK 7

#define I2C_SDA  4
#define I2C_SCL  5
#define SERVO_PIN 9

// ===== ИНИЦИАЛИЗАЦИЯ =====
Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCLK, TFT_MOSI);
Arduino_GFX *gfx = new Arduino_ST7789(bus, TFT_RST, 1, true);
Preferences prefs;

#if USE_INA219
INA219_WE ina219 = INA219_WE();
#endif
Servo myServo;

// ===== СОСТОЯНИЕ =====
int angle = 90;
int minPwm = 920;
int maxPwm = 2120;
int centerPwm = 1520;

int lastClkState = HIGH;
unsigned long lastRead = 0;
static bool btnState = false;
unsigned long lastBtnTime = 0;
unsigned long lastINA = 0;
unsigned long btnPressStart = 0;
bool btnLongPressed = false;
unsigned long ledTimer = 0;
bool ledState = false;

int mode = 0; 
int selection = 0; 

// ===== ЦВЕТА =====
#define C_BG        0xFFFF 
#define C_BLACK     0x0000 
#define C_BLUE      0x001F 
#define C_RED       0xF800 
#define C_GREEN     0x07E0 
#define C_DIM       0xBDF7 
#define C_ORANGE    0xFD20

// 🔒 ТВОИ КОНСТАНТЫ (ЗАМОРОЖЕНЫ)
#define BRDR_X      6
#define BRDR_Y      37
#define BRDR_W      312
#define BRDR_H      170
#define BRDR_THICK  14
#define BRDR_RADIUS 24
#define INNER_RADIUS 24

#define INNER_X     (BRDR_X + BRDR_THICK)   
#define INNER_Y     (BRDR_Y + BRDR_THICK)   // 51
#define INNER_W     (BRDR_W - 2 * BRDR_THICK) 
#define INNER_H     (BRDR_H - 2 * BRDR_THICK) 
#define CENTER_X    160

#define CAL_Y_TOP   INNER_Y + 10   
#define CAL_Y_VAL   INNER_Y + 55   
#define CAL_Y_SAVE  INNER_Y + 55   

void setup() {
  Serial.begin(115200);
  delay(500);
  
  if (!gfx->begin()) { Serial.println("TFT FAIL"); while(1); }
  
  gfx->fillScreen(C_BG);
  gfx->setRotation(1); 
  gfx->setTextWrap(false);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  Wire.begin(I2C_SDA, I2C_SCL, 400000);
  #if USE_INA219
    Wire.beginTransmission(0x40);
    if(Wire.endTransmission() == 0) ina219.init();
  #endif

  prefs.begin("servo_cfg", false);
  minPwm = prefs.getInt("min_pwm", 920);
  maxPwm = prefs.getInt("max_pwm", 2120);
  centerPwm = prefs.getInt("center_pwm", 1520);
  
  myServo.attach(SERVO_PIN, minPwm, maxPwm);
  myServo.write(angle);

  pinMode(ENC_SW, INPUT_PULLUP);
  lastClkState = digitalRead(ENC_CLK);

  drawUI(); 
  updateLED();
  Serial.println("READY v52.0");
}

void loop() {
  bool btnNow = (digitalRead(ENC_SW) == LOW);
  
  if (btnNow && !btnState) {
    btnPressStart = millis();
    btnLongPressed = false;
  }
  
  if (btnNow && !btnLongPressed && (millis() - btnPressStart > 3000)) {
    btnLongPressed = true;
    if (mode == 0) {
      myServo.detach();
      mode = 1;
      selection = 0;
      Serial.println("MODE: CALIBRATION");
    } else {
      myServo.attach(SERVO_PIN, minPwm, maxPwm);
      myServo.writeMicroseconds(centerPwm);
      angle = 90;
      mode = 0;
      Serial.println("MODE: NORMAL");
    }
    drawUI();
    updateLED();
  }
  
  if (!btnNow && btnState && !btnLongPressed) {
    unsigned long clickDuration = millis() - btnPressStart;
    if (clickDuration < 1000) {
      if (mode == 0) {
        angle = 90;
        myServo.writeMicroseconds(centerPwm);
        drawUI();
        updateLED();
      } else if (mode == 1) {
        selection++;
        if (selection > 3) selection = 0;
        drawUI();
      }
    }
    lastBtnTime = millis();
  }
  btnState = btnNow;

  if (millis() - lastRead > 1) {
    lastRead = millis();
    int clk = digitalRead(ENC_CLK);
    
    if (clk == HIGH && lastClkState == LOW) {
      int dt = digitalRead(ENC_DT);
      bool dir = (dt == LOW);
      
      if (mode == 0) {
        if (dir) { if (angle < 180) angle++; }
        else     { if (angle > 0)   angle--; }
        int currentPwm = calculatePWM(angle);
        myServo.writeMicroseconds(currentPwm);
        
        drawUI();
        updateLED();
        
      } else if (mode == 1) {
        if (selection == 0) { 
           if (dir) { if (minPwm < centerPwm - 1) minPwm += 1; }
           else     { if (minPwm > 500) minPwm -= 1; }
        } else if (selection == 1) { 
           if (dir) { if (centerPwm < maxPwm - 1) centerPwm += 1; }
           else     { if (centerPwm > minPwm + 1) centerPwm -= 1; }
        } else if (selection == 2) { 
           if (dir) { if (maxPwm < 2500) maxPwm += 1; }
           else     { if (maxPwm > centerPwm + 1) maxPwm -= 1; }
        }
        drawUI();
      }
    }
    lastClkState = clk;
  }

  if (millis() - lastINA > 1000) {
    drawINA();
    lastINA = millis();
  }
}

int calculatePWM(int ang) {
  if (ang <= 90) return map(ang, 0, 90, minPwm, centerPwm);
  else return map(ang, 90, 180, centerPwm, maxPwm);
}

void updateLED() {
  if (mode == 1) {
    if (millis() - ledTimer > 500) {
      ledTimer = millis();
      ledState = !ledState;
    }
    if (ledState) setLEDColor(255, 255, 0);
    else setLEDColor(0, 0, 0);
  } 
  else {
    if (angle == 0 || angle == 180) {
      if (millis() - ledTimer > 200) {
        ledTimer = millis();
        ledState = !ledState;
      }
      if (ledState) setLEDColor(255, 0, 0);
      else setLEDColor(0, 0, 0);
    } else {
      setLEDColor(0, 255, 0);
      ledState = true;
    }
  }
}

void setLEDColor(uint8_t r, uint8_t g, uint8_t b) {
  if (r > 0 || g > 0 || b > 0) digitalWrite(LED_PIN, HIGH);
  else digitalWrite(LED_PIN, LOW);
}

// ==========================================
// 🎨 ОТРИСОВКА
// ==========================================

unsigned long lastDrawUI = 0;

void drawUI() {
  // ✅ СТРОГИЙ ТРОТТЛИНГ (убирает мерцание при быстром вращении)
  if (millis() - lastDrawUI < 40) return;
  lastDrawUI = millis();

  // Очищаем верхнюю зону (чтобы не оставалось "хвостов" при переключении режимов)
  gfx->fillRect(0, 36, 320, 25, C_BG);

  // ✅ НАДПИСЬ РИСУЕТСЯ ТОЛЬКО В ОБЫЧНОМ РЕЖИМЕ
  if (mode == 0) {
    gfx->setTextSize(3);
    gfx->setTextColor(C_BLACK);
    gfx->setCursor(20, 38); 
    gfx->print("servotester ural");
  }

  // ✅ Очищаем основную рабочую зону
  // ИСПРАВЛЕНО: Начало с Y=60 (было 65), чтобы захватить и затереть "CALIBRATION MODE" (Y=61)
  // Теперь "верхушки" не остаются.
  gfx->fillRect(INNER_X, 60, INNER_W, INNER_H, C_BG);

  if (mode == 0) {
    gfx->setTextSize(7);
    gfx->setTextColor(C_BLUE);
    gfx->setCursor(CENTER_X - 120, INNER_Y + 30); 
    gfx->print(angle);

    int currentPwm = calculatePWM(angle);
    gfx->fillRect(CENTER_X + 10, INNER_Y + 48, 110, 40, C_BG);
    gfx->setTextSize(4);
    gfx->setTextColor(C_BLACK);
    gfx->setCursor(CENTER_X + 15, INNER_Y + 53); 
    gfx->print(currentPwm);
    
  } else if (mode == 1) {
    gfx->setTextSize(2);
    gfx->setTextColor(C_BLACK);
    gfx->setCursor(INNER_X + 60, CAL_Y_TOP); 
    gfx->print("CALIBRATION MODE");

    gfx->setTextSize(4);
    gfx->setCursor(INNER_X + 40, CAL_Y_VAL); 
    
    if (selection == 0) {
      gfx->setTextColor(C_BLUE);
      gfx->print("MIN: "); gfx->print(minPwm);
    } else if (selection == 1) {
      gfx->setTextColor(C_BLUE);
      gfx->print("CTR: "); gfx->print(centerPwm);
    } else if (selection == 2) {
      gfx->setTextColor(C_BLUE);
      gfx->print("MAX: "); gfx->print(maxPwm);
    } 
    else if (selection == 3) {
      gfx->setTextSize(3);
      gfx->setTextColor(C_ORANGE);
      gfx->setCursor(INNER_X + 30, CAL_Y_SAVE);
      gfx->print("PRESS TO SAVE");
    }
  }
  
  drawINA();
}

void drawINA() {
  gfx->fillRect(INNER_X, INNER_Y + 100, INNER_W, 30, C_BG);
  
  gfx->setTextSize(3);
  gfx->setTextColor(C_RED);
  gfx->setCursor(INNER_X + 10, INNER_Y + 105); 
  
  #if USE_INA219
    float v = ina219.getBusVoltage_V();
    float i = ina219.getCurrent_mA();
    if (v > 0.5) {
      gfx->printf("V:%.1fV", v);
      gfx->setCursor(INNER_X + 160, INNER_Y + 105);
      gfx->printf("I:%.0fmA", i);
    } else {
      gfx->print("V:0.0V");
      gfx->setCursor(INNER_X + 160, INNER_Y + 105);
      gfx->print("I:0mA");
    }
  #else
    gfx->print("INA:OFF");
  #endif
}