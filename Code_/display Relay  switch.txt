#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <EEPROM.h>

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

int currentRelay = 0;
unsigned long relayStartTime = 0;
unsigned long completeScreenStart = 0;
unsigned long lastDebounceTime = 0;
unsigned long buttonPressStart = 0;

int cycleCount = 0;
const unsigned long MAX_SEQUENCE_TIME = 600000; // 10 minutes timeout
const unsigned long DEBOUNCE_DELAY = 50;
const unsigned long LONG_PRESS_DELAY = 2000; // 2 seconds for cancel

// =================================================
// EEPROM ADDRESSES
// =================================================
#define EEPROM_SIZE 512
#define RELAY_TIMES_START 0
#define CYCLE_COUNT_ADDR 64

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
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);

  // Initialize EEPROM
  EEPROM.begin(EEPROM_SIZE);
  loadSettings();
  loadCycleCount();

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
// STANDBY SCREEN
// =================================================
void displayStandbyScreen() {
  tft.fillScreen(ILI9341_BLACK);

  // MAIN HEADING
  drawCenteredText("HELMET SANITIZER", 30, ILI9341_CYAN, 2);

  // Instruction
  if (sequenceActive) {
    drawCenteredText("Press Button to Start", 80, ILI9341_YELLOW, 2);
  } else {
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
  
  drawRunningLayout();
}

// =================================================
void drawRunningLayout() {
  tft.fillScreen(ILI9341_BLACK);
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
}

// =================================================
void handleSequence() {
  if ((millis() - relayStartTime) / 1000 >= relayTimes[currentRelay]) {
    // Turn off current relay
    digitalWrite(relayPins[currentRelay], HIGH);
    currentRelay++;
    
    if (currentRelay < relayCount) {
      // Turn on next relay
      digitalWrite(relayPins[currentRelay], LOW);
      relayStartTime = millis();
      updateRunningScreen(); // Immediate update for new relay
    } else {
      // Sequence complete
      sequenceActive = false;
      showCompleteScreen();
    }
  }
}

// =================================================
void showCompleteScreen() {
  tft.fillScreen(ILI9341_BLACK);
  drawCenteredText("DONE", 80, ILI9341_GREEN, 3);
  drawCenteredText("HELMET READY", 130, ILI9341_YELLOW, 2);
  showingComplete = true;
  completeScreenStart = millis();
}

// =================================================
void cancelSequence() {
  // Turn off all relays
  for (int i = 0; i < relayCount; i++) {
    digitalWrite(relayPins[i], HIGH);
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