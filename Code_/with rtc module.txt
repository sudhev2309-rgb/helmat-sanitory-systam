#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <EEPROM.h>
#include <Wire.h>
#include <RTClib.h>

// ================= DS3231 RTC =================
RTC_DS3231 rtc;
char daysOfTheWeek[7][12] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};

// ================= TFT =================
#define TFT_CS   15
#define TFT_DC   2
#define TFT_RST  4

#define TFT_SCLK 18
#define TFT_MOSI 23
#define TFT_MISO 19

Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);

// ================= BUTTON =================
#define BUTTON_PIN 27   // Active LOW

// ================= RELAYS =================
const int relayPins[] = {16, 17, 5, 21};
const int relayCount = 4;

const char* relayNames[] = {
  "UV Light",
  "Water Pump",
  "Sanitizer",
  "Fan"
};

// Default relay times (in seconds)
unsigned long relayTimes[] = {
  120,  // UV Light
  10,   // Water Pump
  180,  // Sanitizer
  10    // Fan
};

// ================= VARIABLES =================
bool sequenceActive = false;
bool showingComplete = false;
bool lastButtonState = HIGH;
bool buttonState = HIGH;
bool rtcAvailable = false;

int currentRelay = 0;
unsigned long relayStartTime = 0;
unsigned long completeScreenStart = 0;
unsigned long lastDebounceTime = 0;
unsigned long buttonPressStart = 0;
unsigned long lastRTCUpdate = 0;
unsigned long lastSanitizationTime = 0; // Epoch timestamp of last sanitization

int cycleCount = 0;
const unsigned long MAX_SEQUENCE_TIME = 600000; // 10 minutes timeout
const unsigned long DEBOUNCE_DELAY = 50;
const unsigned long LONG_PRESS_DELAY = 2000; // 2 seconds for cancel
const unsigned long RTC_UPDATE_INTERVAL = 1000; // Update RTC display every second

// =================================================
// EEPROM ADDRESSES
// =================================================
#define EEPROM_SIZE 512
#define RELAY_TIMES_START 0
#define CYCLE_COUNT_ADDR 64
#define LAST_SANITIZATION_ADDR 68  // Store last sanitization time (4 bytes)

// =================================================
// CENTER TEXT HELPER
// =================================================
void drawCenteredText(const char* text, int y, uint16_t color, uint8_t size) {
  tft.setTextSize(size);
  int16_t textWidth = strlen(text) * 6 * size;
  int16_t x = (320 - textWidth) / 2;
  tft.setTextColor(color);
  tft.setCursor(x, y);
  tft.print(text);
}

// =================================================
void setup() {
  Serial.begin(115200);
  
  // Initialize I2C for RTC
  Wire.begin();
  
  // Initialize RTC
  if (rtc.begin()) {
    rtcAvailable = true;
    Serial.println("RTC found!");
    
    // Check if RTC lost power
    if (rtc.lostPower()) {
      Serial.println("RTC lost power, setting time!");
      // Set to compile time (you can set specific time here)
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    
    // Optional: Set specific time
    // rtc.adjust(DateTime(2024, 1, 15, 12, 30, 0));
  } else {
    Serial.println("Couldn't find RTC!");
    rtcAvailable = false;
  }
  
  // Initialize SPI for TFT
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);

  // Initialize EEPROM
  EEPROM.begin(EEPROM_SIZE);
  loadSettings();
  loadCycleCount();
  loadLastSanitizationTime();

  // Initialize TFT
  tft.begin();
  tft.setRotation(3);
  tft.fillScreen(ILI9341_BLACK);

  // Initialize pins
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  for (int i = 0; i < relayCount; i++) {
    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], HIGH); // Relays OFF (HIGH state)
  }

  displayStandbyScreen();
}

// =================================================
void loop() {
  handleButton();

  // Update RTC display every second
  if (millis() - lastRTCUpdate >= RTC_UPDATE_INTERVAL) {
    updateDateTimeDisplay();
    lastRTCUpdate = millis();
  }

  if (showingComplete) {
    if (millis() - completeScreenStart >= 4000) {
      showingComplete = false;
      displayStandbyScreen();
    }
    return;
  }

  if (sequenceActive) {
    // Safety timeout check
    if (millis() - relayStartTime > MAX_SEQUENCE_TIME) {
      emergencyStop();
      return;
    }
    
    updateRunningScreen();
    handleSequence();
  }
}

// =================================================
// RTC FUNCTIONS
// =================================================
void updateDateTimeDisplay() {
  if (!rtcAvailable) return;
  
  DateTime now = rtc.now();
  
  // Update only time area (top right corner)
  tft.fillRect(200, 5, 115, 20, ILI9341_BLACK);
  tft.setTextColor(ILI9341_YELLOW);
  tft.setTextSize(1);
  
  // Display time
  tft.setCursor(200, 5);
  if (now.hour() < 10) tft.print('0');
  tft.print(now.hour());
  tft.print(':');
  if (now.minute() < 10) tft.print('0');
  tft.print(now.minute());
  tft.print(':');
  if (now.second() < 10) tft.print('0');
  tft.print(now.second());
  
  // Display date on second line
  tft.setCursor(200, 15);
  tft.print(now.day());
  tft.print('/');
  tft.print(now.month());
  tft.print('/');
  tft.print(now.year() % 100); // Last two digits of year
}

// =================================================
void displayLastSanitizationTime() {
  if (lastSanitizationTime == 0) return;
  
  DateTime lastTime(lastSanitizationTime);
  
  tft.setTextColor(ILI9341_CYAN);
  tft.setTextSize(1);
  tft.setCursor(10, 240);
  tft.print("Last: ");
  
  if (lastTime.day() < 10) tft.print('0');
  tft.print(lastTime.day());
  tft.print('/');
  if (lastTime.month() < 10) tft.print('0');
  tft.print(lastTime.month());
  tft.print(' ');
  
  if (lastTime.hour() < 10) tft.print('0');
  tft.print(lastTime.hour());
  tft.print(':');
  if (lastTime.minute() < 10) tft.print('0');
  tft.print(lastTime.minute());
}

// =================================================
void handleButton() {
  bool reading = digitalRead(BUTTON_PIN);
  
  // Debounce logic
  if (reading != lastButtonState) {
    lastDebounceTime = millis();
  }
  
  if ((millis() - lastDebounceTime) > DEBOUNCE_DELAY) {
    if (reading != buttonState) {
      buttonState = reading;
      
      if (buttonState == LOW) {
        buttonPressStart = millis();
      } else {
        // Button released
        unsigned long pressDuration = millis() - buttonPressStart;
        
        if (pressDuration < LONG_PRESS_DELAY) {
          // Short press
          if (!sequenceActive && !showingComplete) {
            startSequence();
          }
        } else {
          // Long press - cancel if sequence is active
          if (sequenceActive) {
            cancelSequence();
          }
        }
      }
    }
  }
  
  lastButtonState = reading;
}

// =================================================
// STANDBY SCREEN WITH RTC
// =================================================
void displayStandbyScreen() {
  tft.fillScreen(ILI9341_BLACK);

  // Display RTC status
  tft.setTextSize(1);
  if (rtcAvailable) {
    tft.setTextColor(ILI9341_GREEN);
    tft.setCursor(5, 5);
    tft.print("RTC: OK");
  } else {
    tft.setTextColor(ILI9341_RED);
    tft.setCursor(5, 5);
    tft.print("RTC: NOT FOUND");
  }

  // MAIN HEADING
  drawCenteredText("HELMET SANITIZER", 30, ILI9341_CYAN, 2);

  // Instruction
  if (!sequenceActive) {
    drawCenteredText("Press Button to Start", 80, ILI9341_YELLOW, 2);
    drawCenteredText("Long press to cancel", 105, ILI9341_YELLOW, 1);
  }

  // Divider
  tft.drawFastHLine(30, 115, 260, ILI9341_WHITE);

  // Relay timings info
  tft.setTextSize(1);
  tft.setTextColor(ILI9341_WHITE);

  int y = 135;
  for (int i = 0; i < relayCount; i++) {
    tft.setCursor(50, y);
    tft.print(relayNames[i]);
    tft.print(": ");
    tft.setTextColor(ILI9341_GREEN);
    
    if (relayTimes[i] >= 60) {
      tft.print(relayTimes[i] / 60);
      tft.print(" min");
      if (relayTimes[i] % 60 > 0) {
        tft.print(" ");
        tft.print(relayTimes[i] % 60);
        tft.print(" sec");
      }
    } else {
      tft.print(relayTimes[i]);
      tft.print(" sec");
    }
    
    tft.setTextColor(ILI9341_WHITE);
    y += 20;
  }

  // Cycle counter
  tft.setCursor(10, 220);
  tft.print("Cycles: ");
  tft.print(cycleCount);
  
  // Last sanitization time
  displayLastSanitizationTime();
  
  // Initial RTC display
  updateDateTimeDisplay();
}

// =================================================
void startSequence() {
  if (sequenceActive) return;
  
  sequenceActive = true;
  currentRelay = 0;
  digitalWrite(relayPins[0], LOW); // Turn on first relay
  relayStartTime = millis();
  cycleCount++;
  saveCycleCount();
  
  // Record start time for logging
  if (rtcAvailable) {
    DateTime now = rtc.now();
    Serial.print("Sequence started at: ");
    Serial.print(now.timestamp());
    Serial.println();
  }
  
  drawRunningLayout();
}

// =================================================
void drawRunningLayout() {
  tft.fillScreen(ILI9341_BLACK);
  
  // Show current time
  if (rtcAvailable) {
    DateTime now = rtc.now();
    tft.setTextColor(ILI9341_WHITE);
    tft.setTextSize(1);
    tft.setCursor(10, 5);
    tft.print("Started: ");
    tft.print(now.hour());
    tft.print(':');
    if (now.minute() < 10) tft.print('0');
    tft.print(now.minute());
  }
  
  drawCenteredText("SANITIZING", 20, ILI9341_CYAN, 2);
  tft.drawRect(30, 55, 260, 16, ILI9341_WHITE);
  
  // Display cancel instruction
  drawCenteredText("Long press to cancel", 200, ILI9341_YELLOW, 1);
}

// =================================================
void updateRunningScreen() {
  unsigned long elapsed = (millis() - relayStartTime) / 1000;
  unsigned long duration = relayTimes[currentRelay];
  
  // Safety bounds
  if (elapsed > duration) elapsed = duration;
  
  // Progress bar
  int bar = map(elapsed, 0, duration, 0, 258);
  int percent = map(elapsed, 0, duration, 0, 100);
  
  tft.fillRect(31, 56, 258, 14, ILI9341_BLACK);
  tft.fillRect(31, 56, bar, 14, ILI9341_GREEN);
  
  // Clear previous text area
  tft.fillRect(30, 80, 260, 100, ILI9341_BLACK);
  
  // Current relay name
  drawCenteredText(relayNames[currentRelay], 85, ILI9341_GREEN, 2);
  
  // Time remaining
  unsigned long remaining = duration - elapsed;
  int minutes = remaining / 60;
  int seconds = remaining % 60;
  
  tft.setTextColor(ILI9341_YELLOW);
  tft.setTextSize(2);
  tft.setCursor(60, 120);
  tft.print("Time: ");
  if (minutes > 0) {
    tft.print(minutes);
    tft.print("m ");
  }
  tft.print(seconds);
  tft.print("s");
  
  // Progress percentage
  tft.setCursor(60, 150);
  tft.print("Progress: ");
  tft.print(percent);
  tft.print("%");
  
  // Update RTC time during sequence
  updateDateTimeDisplay();
}

// =================================================
void handleSequence() {
  if ((millis() - relayStartTime) / 1000 >= relayTimes[currentRelay]) {
    // Turn off current relay
    digitalWrite(relayPins[currentRelay], HIGH);
    
    // Log relay completion
    if (rtcAvailable) {
      DateTime now = rtc.now();
      Serial.print(relayNames[currentRelay]);
      Serial.print(" completed at: ");
      Serial.println(now.timestamp());
    }
    
    currentRelay++;
    
    if (currentRelay < relayCount) {
      // Turn on next relay
      digitalWrite(relayPins[currentRelay], LOW);
      relayStartTime = millis();
      updateRunningScreen(); // Immediate update for new relay
    } else {
      // Sequence complete
      sequenceActive = false;
      
      // Save completion time
      if (rtcAvailable) {
        DateTime now = rtc.now();
        lastSanitizationTime = now.unixtime();
        saveLastSanitizationTime();
        
        Serial.print("Sequence completed at: ");
        Serial.println(now.timestamp());
      }
      
      showCompleteScreen();
    }
  }
}

// =================================================
void showCompleteScreen() {
  tft.fillScreen(ILI9341_BLACK);
  drawCenteredText("DONE", 80, ILI9341_GREEN, 3);
  drawCenteredText("HELMET READY", 130, ILI9341_YELLOW, 2);
  
  // Show completion time
  if (rtcAvailable) {
    DateTime now = rtc.now();
    tft.setTextColor(ILI9341_WHITE);
    tft.setTextSize(1);
    tft.setCursor(80, 170);
    tft.print("Completed: ");
    tft.print(now.hour());
    tft.print(':');
    if (now.minute() < 10) tft.print('0');
    tft.print(now.minute());
    tft.print(':');
    if (now.second() < 10) tft.print('0');
    tft.print(now.second());
  }
  
  showingComplete = true;
  completeScreenStart = millis();
}

// =================================================
void cancelSequence() {
  // Turn off all relays
  for (int i = 0; i < relayCount; i++) {
    digitalWrite(relayPins[i], HIGH);
  }
  
  // Log cancellation
  if (rtcAvailable) {
    DateTime now = rtc.now();
    Serial.print("Sequence cancelled at: ");
    Serial.println(now.timestamp());
  }
  
  sequenceActive = false;
  
  tft.fillScreen(ILI9341_ORANGE);
  drawCenteredText("CANCELLED", 80, ILI9341_WHITE, 3);
  drawCenteredText("Sequence stopped", 130, ILI9341_WHITE, 2);
  
  delay(2000);
  displayStandbyScreen();
}

// =================================================
void emergencyStop() {
  // Turn off all relays
  for (int i = 0; i < relayCount; i++) {
    digitalWrite(relayPins[i], HIGH);
  }
  
  // Log emergency stop
  if (rtcAvailable) {
    DateTime now = rtc.now();
    Serial.print("EMERGENCY STOP at: ");
    Serial.println(now.timestamp());
  }
  
  sequenceActive = false;
  
  tft.fillScreen(ILI9341_RED);
  drawCenteredText("ERROR", 80, ILI9341_WHITE, 3);
  drawCenteredText("Timeout occurred", 130, ILI9341_WHITE, 2);
  
  delay(3000);
  displayStandbyScreen();
}

// =================================================
// EEPROM FUNCTIONS
// =================================================
void saveSettings() {
  for (int i = 0; i < relayCount; i++) {
    EEPROM.put(RELAY_TIMES_START + (i * sizeof(unsigned long)), relayTimes[i]);
  }
  EEPROM.commit();
}

void loadSettings() {
  for (int i = 0; i < relayCount; i++) {
    unsigned long savedTime;
    EEPROM.get(RELAY_TIMES_START + (i * sizeof(unsigned long)), savedTime);
    
    // Validate loaded time (0-600 seconds range)
    if (savedTime > 0 && savedTime <= 600) {
      relayTimes[i] = savedTime;
    }
  }
}

void saveCycleCount() {
  EEPROM.put(CYCLE_COUNT_ADDR, cycleCount);
  EEPROM.commit();
}

void loadCycleCount() {
  int savedCount;
  EEPROM.get(CYCLE_COUNT_ADDR, savedCount);
  
  if (savedCount >= 0) {
    cycleCount = savedCount;
  }
}

void saveLastSanitizationTime() {
  EEPROM.put(LAST_SANITIZATION_ADDR, lastSanitizationTime);
  EEPROM.commit();
}

void loadLastSanitizationTime() {
  unsigned long savedTime;
  EEPROM.get(LAST_SANITIZATION_ADDR, savedTime);
  
  if (savedTime > 0) {
    lastSanitizationTime = savedTime;
  }
}

// =================================================
// RTC UTILITY FUNCTIONS
// =================================================
void setRTCTime(int year, int month, int day, int hour, int minute, int second) {
  if (!rtcAvailable) return;
  
  rtc.adjust(DateTime(year, month, day, hour, minute, second));
  Serial.println("RTC time set!");
}

void printRTCTime() {
  if (!rtcAvailable) {
    Serial.println("RTC not available!");
    return;
  }
  
  DateTime now = rtc.now();
  
  Serial.print("Current RTC time: ");
  Serial.print(now.year());
  Serial.print('/');
  Serial.print(now.month());
  Serial.print('/');
  Serial.print(now.day());
  Serial.print(" (");
  Serial.print(daysOfTheWeek[now.dayOfTheWeek()]);
  Serial.print(") ");
  Serial.print(now.hour());
  Serial.print(':');
  Serial.print(now.minute());
  Serial.print(':');
  Serial.println(now.second());
}

String getCurrentTimeString() {
  if (!rtcAvailable) return "RTC N/A";
  
  DateTime now = rtc.now();
  String timeStr = "";
  
  if (now.hour() < 10) timeStr += "0";
  timeStr += now.hour();
  timeStr += ":";
  if (now.minute() < 10) timeStr += "0";
  timeStr += now.minute();
  timeStr += ":";
  if (now.second() < 10) timeStr += "0";
  timeStr += now.second();
  
  return timeStr;
}

String getCurrentDateString() {
  if (!rtcAvailable) return "RTC N/A";
  
  DateTime now = rtc.now();
  String dateStr = "";
  
  if (now.day() < 10) dateStr += "0";
  dateStr += now.day();
  dateStr += "/";
  if (now.month() < 10) dateStr += "0";
  dateStr += now.month();
  dateStr += "/";
  dateStr += now.year();
  
  return dateStr;
}

// =================================================
// ADVANCED FEATURE: SCHEDULED SANITIZATION
// =================================================
/*
bool checkScheduledSanitization() {
  if (!rtcAvailable) return false;
  
  DateTime now = rtc.now();
  
  // Example: Schedule at 8:00 AM and 8:00 PM daily
  if ((now.hour() == 8 && now.minute() == 0 && now.second() == 0) ||
      (now.hour() == 20 && now.minute() == 0 && now.second() == 0)) {
    
    // Check if already sanitized recently (within 1 hour)
    if (lastSanitizationTime > 0) {
      DateTime lastTime(lastSanitizationTime);
      unsigned long timeDiff = now.unixtime() - lastSanitizationTime;
      
      if (timeDiff > 3600) { // More than 1 hour ago
        return true;
      }
    } else {
      return true; // Never sanitized before
    }
  }
  
  return false;
}
*/

// =================================================
// UTILITY FUNCTIONS
// =================================================
void updateRelayTime(int relayIndex, unsigned long newTime) {
  if (relayIndex >= 0 && relayIndex < relayCount) {
    relayTimes[relayIndex] = newTime;
    saveSettings();
  }
}

void resetCycleCount() {
  cycleCount = 0;
  saveCycleCount();
  displayStandbyScreen();
}