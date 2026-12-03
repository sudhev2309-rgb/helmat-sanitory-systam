/*******************************************************************************
 * Helmet Sanitizer Control System with RGB LED Feedback
 * ESP32 + ILI9341 TFT + DS3231 RTC + 4-Relay + WS2811 RGB LED
 * 
 * RGB LED Colors for Each Phase:
 * - Orange = UV Light (sunlight/heat simulation)
 * - Blue   = Water washing
 * - White  = Foaming/sanitizer
 * - Green  = Fresh and ready
 *******************************************************************************/

#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <EEPROM.h>
#include <Wire.h>
#include <RTClib.h>
#include <Preferences.h>
#include <Adafruit_NeoPixel.h>

// ============================================================================
// CONFIGURATION
// ============================================================================

// Pin Definitions
#define TFT_CS     15
#define TFT_DC     2
#define TFT_RST    4
#define TFT_SCLK   18
#define TFT_MOSI   23
#define TFT_MISO   19

#define BUTTON_PIN 27      // Active LOW (pull-up)
#define RGB_LED_PIN 14     // WS2811 LED data pin
#define RGB_LED_COUNT 8    // Number of LEDs in strip/ring

// Relay pins
#define RELAY_UV        16
#define RELAY_PUMP      17
#define RELAY_SANITIZER 5
#define RELAY_FAN       13

// I2C Pins for RTC
#define I2C_SDA 21
#define I2C_SCL 22

// Timing Constants
#define DEBOUNCE_DELAY        50
#define LONG_PRESS_MS         2000
#define COMPLETE_SCREEN_MS    4000
#define RTC_UPDATE_INTERVAL   1000
#define MAX_SEQUENCE_TIME_MS  600000  // 10 minutes timeout
#define EEPROM_SIZE           512
#define SERIAL_BAUD_RATE      115200

// LED Animation Timing
#define LED_TRANSITION_MS     500     // Color transition time
#define LED_BLINK_INTERVAL    300     // Blink interval for active phase
#define LED_BREATH_INTERVAL   20      // Breathing effect interval

// ============================================================================
// GLOBAL OBJECTS
// ============================================================================

// TFT Display
Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);

// RTC
RTC_DS3231 rtc;
bool rtcAvailable = false;

// Preferences (alternative to EEPROM)
Preferences preferences;

// RGB LED
Adafruit_NeoPixel rgbLED = Adafruit_NeoPixel(RGB_LED_COUNT, RGB_LED_PIN, NEO_GRB + NEO_KHZ800);

// ============================================================================
// RGB LED COLOR DEFINITIONS
// ============================================================================

// Primary colors for each phase
const uint32_t COLOR_UV_ORANGE    = rgbLED.Color(255, 69, 0);     // Orange-red (sunlight/heat)
const uint32_t COLOR_WATER_BLUE   = rgbLED.Color(30, 144, 255);   // Deep sky blue
const uint32_t COLOR_FOAM_WHITE   = rgbLED.Color(255, 255, 255);  // Pure white
const uint32_t COLOR_READY_GREEN  = rgbLED.Color(0, 255, 127);    // Spring green
const uint32_t COLOR_IDLE_BLUE    = rgbLED.Color(0, 0, 100);      // Dim blue
const uint32_t COLOR_ERROR_RED    = rgbLED.Color(255, 0, 0);      // Bright red
const uint32_t COLOR_WARNING_YELLOW = rgbLED.Color(255, 215, 0);  // Gold/yellow
const uint32_t COLOR_OFF          = rgbLED.Color(0, 0, 0);        // Off

// ============================================================================
// DATA STRUCTURES
// ============================================================================

typedef struct {
  const char* name;
  uint8_t pin;
  uint32_t defaultTime;  // seconds
  uint32_t currentTime;  // seconds
  bool active;
  uint32_t ledColor;     // RGB color for this phase
  const char* description;
} RelayConfig;

typedef enum {
  STATE_IDLE,
  STATE_RUNNING,
  STATE_COMPLETE,
  STATE_CANCELLED,
  STATE_ERROR
} SystemState;

typedef struct {
  SystemState state;
  uint8_t currentRelay;
  uint32_t startTime;
  uint32_t sequenceStartTime;
  uint32_t lastButtonPress;
  uint32_t lastRTCUpdate;
  uint32_t lastSanitization;
  uint32_t cycleCount;
  bool buttonPressed;
  bool longPressDetected;
  uint32_t lastLEDUpdate;
  uint8_t ledBrightness;
  bool ledBreathingUp;
  uint8_t animationFrame;
} SystemStatus;

// ============================================================================
// GLOBAL VARIABLES
// ============================================================================

// Relay Configuration with LED colors
RelayConfig relays[] = {
  {"UV Light",      RELAY_UV,        120, 120, false, COLOR_UV_ORANGE,   "Sterilization Phase"},
  {"Water Pump",    RELAY_PUMP,      10,  10,  false, COLOR_WATER_BLUE,  "Washing Phase"},
  {"Sanitizer",     RELAY_SANITIZER, 180, 180, false, COLOR_FOAM_WHITE,  "Foaming Phase"},
  {"Fan",           RELAY_FAN,       10,  10,  false, COLOR_READY_GREEN, "Drying Phase"}
};
const uint8_t RELAY_COUNT = sizeof(relays) / sizeof(relays[0]);

// System Status
SystemStatus systemStatus = {
  .state = STATE_IDLE,
  .currentRelay = 0,
  .startTime = 0,
  .sequenceStartTime = 0,
  .lastButtonPress = 0,
  .lastRTCUpdate = 0,
  .lastSanitization = 0,
  .cycleCount = 0,
  .buttonPressed = false,
  .longPressDetected = false,
  .lastLEDUpdate = 0,
  .ledBrightness = 50,
  .ledBreathingUp = true,
  .animationFrame = 0
};

// Days of week for RTC
const char* daysOfWeek[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// ============================================================================
// UI COLORS
// ============================================================================

const uint16_t COLOR_BG = ILI9341_BLACK;
const uint16_t COLOR_TEXT = ILI9341_WHITE;
const uint16_t COLOR_TITLE = ILI9341_CYAN;
const uint16_t COLOR_HIGHLIGHT = ILI9341_YELLOW;
const uint16_t COLOR_SUCCESS = ILI9341_GREEN;
const uint16_t COLOR_WARNING = ILI9341_ORANGE;
const uint16_t COLOR_ERROR = ILI9341_RED;
const uint16_t COLOR_PROGRESS = ILI9341_BLUE;
const uint16_t COLOR_RELAY_ON = ILI9341_GREEN;
const uint16_t COLOR_RELAY_OFF = ILI9341_RED;

// Colors matching LED phases
const uint16_t COLOR_PHASE_UV = ILI9341_ORANGE;
const uint16_t COLOR_PHASE_WATER = ILI9341_BLUE;
const uint16_t COLOR_PHASE_FOAM = ILI9341_WHITE;
const uint16_t COLOR_PHASE_DRY = ILI9341_GREEN;

// ============================================================================
// FUNCTION PROTOTYPES
// ============================================================================

// LED Functions
void initRGBLED();
void setAllLEDs(uint32_t color);
void setGradientLEDs(uint32_t startColor, uint32_t endColor);
void breatheEffect(uint32_t color, uint8_t minBrightness = 20, uint8_t maxBrightness = 100);
void blinkEffect(uint32_t color, uint32_t interval = LED_BLINK_INTERVAL);
void chaseEffect(uint32_t color, uint8_t speed = 50);
void progressEffect(uint32_t color, uint8_t progress);
void rainbowEffect(uint16_t wait);
void updateLEDsForState();
void showStartupSequence();

// Utility Functions
String formatTime(uint32_t seconds);
String formatDateTime(const DateTime& dt);
void drawCenteredText(const String& text, int y, uint16_t color, uint8_t size = 1);

// Storage Functions
void initStorage();
void loadSettings();
void saveRelaySettings();

// Hardware Initialization
void initDisplay();
void initRTC();
void initGPIO();

// Relay Control
void relayOn(uint8_t index);
void relayOff(uint8_t index);
void allRelaysOff();

// UI Screens
void showStandbyScreen();
void updateClockDisplay();
void showRunningScreen();
void updateRunningScreen();
void showCompleteScreen();

// Button Handling
void handleButton();
void handleShortPress();
void handleLongPress();

// Sequence Control
void startSanitizationSequence();
void handleSequence();
void completeSanitizationSequence();
void cancelSanitizationSequence();
void emergencyStop(const String& reason);

// Serial Commands
void handleSerialCommands();
void testLEDSequence();
void setLEDBrightness(uint8_t brightness);
void printSystemStatus();
void printCurrentTime();
void resetCycleCount();
void handleSetCommand(String command);
void printHelp();

// ============================================================================
// RGB LED FUNCTIONS
// ============================================================================

/**
 * Initialize RGB LED
 */
void initRGBLED() {
  rgbLED.begin();
  rgbLED.setBrightness(100);  // Start with medium brightness
  rgbLED.show();  // Initialize all pixels to 'off'
  Serial.println("WS2811 RGB LED initialized");
}

/**
 * Set all LEDs to a specific color
 */
void setAllLEDs(uint32_t color) {
  for (int i = 0; i < RGB_LED_COUNT; i++) {
    rgbLED.setPixelColor(i, color);
  }
  rgbLED.show();
}

/**
 * Set LEDs with gradient effect
 */
void setGradientLEDs(uint32_t startColor, uint32_t endColor) {
  for (int i = 0; i < RGB_LED_COUNT; i++) {
    // Calculate gradient between colors
    float ratio = (float)i / (RGB_LED_COUNT - 1);
    uint8_t r = ((1 - ratio) * ((startColor >> 16) & 0xFF)) + (ratio * ((endColor >> 16) & 0xFF));
    uint8_t g = ((1 - ratio) * ((startColor >> 8) & 0xFF)) + (ratio * ((endColor >> 8) & 0xFF));
    uint8_t b = ((1 - ratio) * (startColor & 0xFF)) + (ratio * (endColor & 0xFF));
    
    rgbLED.setPixelColor(i, rgbLED.Color(r, g, b));
  }
  rgbLED.show();
}

/**
 * Breathing/pulsing effect
 */
void breatheEffect(uint32_t color, uint8_t minBrightness, uint8_t maxBrightness) {
  if (millis() - systemStatus.lastLEDUpdate > LED_BREATH_INTERVAL) {
    if (systemStatus.ledBreathingUp) {
      systemStatus.ledBrightness += 2;
      if (systemStatus.ledBrightness >= maxBrightness) {
        systemStatus.ledBreathingUp = false;
      }
    } else {
      systemStatus.ledBrightness -= 2;
      if (systemStatus.ledBrightness <= minBrightness) {
        systemStatus.ledBreathingUp = true;
      }
    }
    
    rgbLED.setBrightness(systemStatus.ledBrightness);
    setAllLEDs(color);
    systemStatus.lastLEDUpdate = millis();
  }
}

/**
 * Blinking effect
 */
void blinkEffect(uint32_t color, uint32_t interval) {
  static bool blinkState = true;
  static uint32_t lastBlink = 0;
  
  if (millis() - lastBlink > interval) {
    blinkState = !blinkState;
    if (blinkState) {
      setAllLEDs(color);
    } else {
      setAllLEDs(COLOR_OFF);
    }
    lastBlink = millis();
  }
}

/**
 * Chase/loading animation
 */
void chaseEffect(uint32_t color, uint8_t speed) {
  if (millis() - systemStatus.lastLEDUpdate > speed) {
    // Clear all LEDs
    for (int i = 0; i < RGB_LED_COUNT; i++) {
      rgbLED.setPixelColor(i, COLOR_OFF);
    }
    
    // Set the current pixel
    rgbLED.setPixelColor(systemStatus.animationFrame, color);
    
    // Update frame counter
    systemStatus.animationFrame = (systemStatus.animationFrame + 1) % RGB_LED_COUNT;
    
    rgbLED.show();
    systemStatus.lastLEDUpdate = millis();
  }
}

/**
 * Progress bar animation
 */
void progressEffect(uint32_t color, uint8_t progress) {
  int litLEDs = map(progress, 0, 100, 0, RGB_LED_COUNT);
  
  for (int i = 0; i < RGB_LED_COUNT; i++) {
    if (i < litLEDs) {
      rgbLED.setPixelColor(i, color);
    } else {
      rgbLED.setPixelColor(i, COLOR_OFF);
    }
  }
  rgbLED.show();
}

/**
 * Rainbow cycle effect
 */
void rainbowEffect(uint16_t wait) {
  static uint16_t j = 0;
  if (millis() - systemStatus.lastLEDUpdate > wait) {
    for (int i = 0; i < RGB_LED_COUNT; i++) {
      int pixelHue = j + (i * 65536L / RGB_LED_COUNT);
      rgbLED.setPixelColor(i, rgbLED.gamma32(rgbLED.ColorHSV(pixelHue)));
    }
    rgbLED.show();
    j += 256;
    if (j >= 65536) j = 0;
    systemStatus.lastLEDUpdate = millis();
  }
}

/**
 * Set LED for current system state
 */
void updateLEDsForState() {
  switch (systemStatus.state) {
    case STATE_IDLE:
      // Gentle breathing blue in idle
      breatheEffect(COLOR_IDLE_BLUE, 10, 50);
      break;
      
    case STATE_RUNNING:
      // Different effects based on current phase
      switch (systemStatus.currentRelay) {
        case 0:  // UV Phase
          // Orange breathing for heat/sunlight simulation
          breatheEffect(COLOR_UV_ORANGE, 30, 100);
          break;
        case 1:  // Water Phase
          // Blue wave/chase effect for flowing water
          chaseEffect(COLOR_WATER_BLUE, 100);
          break;
        case 2:  // Foam Phase
          // White pulsating for foaming action
          breatheEffect(COLOR_FOAM_WHITE, 40, 100);
          break;
        case 3:  // Fan/Drying Phase
          // Green spinning for freshness
          chaseEffect(COLOR_READY_GREEN, 80);
          break;
      }
      break;
      
    case STATE_COMPLETE:
      // Green success pattern - alternating blink
      static uint32_t lastCompleteChange = 0;
      static bool altPattern = false;
      
      if (millis() - lastCompleteChange > 500) {
        altPattern = !altPattern;
        if (altPattern) {
          // Pattern 1: All green
          setAllLEDs(COLOR_READY_GREEN);
        } else {
          // Pattern 2: Gradient green
          setGradientLEDs(COLOR_OFF, COLOR_READY_GREEN);
        }
        lastCompleteChange = millis();
      }
      break;
      
    case STATE_CANCELLED:
      // Yellow/orange warning pattern
      blinkEffect(COLOR_WARNING_YELLOW, 500);
      break;
      
    case STATE_ERROR:
      // Red alert pattern
      blinkEffect(COLOR_ERROR_RED, 250);
      break;
  }
}

/**
 * Show startup LED sequence
 */
void showStartupSequence() {
  // Turn off all LEDs
  setAllLEDs(COLOR_OFF);
  delay(200);
  
  // Sequence through all phase colors
  uint32_t startupColors[] = {COLOR_UV_ORANGE, COLOR_WATER_BLUE, COLOR_FOAM_WHITE, COLOR_READY_GREEN};
  
  for (int colorIndex = 0; colorIndex < 4; colorIndex++) {
    for (int i = 0; i < RGB_LED_COUNT; i++) {
      rgbLED.setPixelColor(i, startupColors[colorIndex]);
      rgbLED.show();
      delay(50);
    }
    delay(200);
    setAllLEDs(COLOR_OFF);
    delay(100);
  }
  
  // End with idle blue
  setAllLEDs(COLOR_IDLE_BLUE);
}

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

String formatTime(uint32_t seconds) {
  uint32_t mins = seconds / 60;
  uint32_t secs = seconds % 60;
  char buffer[10];
  sprintf(buffer, "%02lu:%02lu", mins, secs);
  return String(buffer);
}

String formatDateTime(const DateTime& dt) {
  char buffer[20];
  sprintf(buffer, "%02d/%02d/%04d %02d:%02d", 
          dt.day(), dt.month(), dt.year(),
          dt.hour(), dt.minute());
  return String(buffer);
}

void drawCenteredText(const String& text, int y, uint16_t color, uint8_t size) {
  tft.setTextSize(size);
  int16_t textWidth = text.length() * 6 * size;
  int16_t x = (tft.width() - textWidth) / 2;
  tft.setTextColor(color);
  tft.setCursor(x, y);
  tft.print(text);
}

// ============================================================================
// STORAGE FUNCTIONS
// ============================================================================

void initStorage() {
  EEPROM.begin(EEPROM_SIZE);
  preferences.begin("sanitizer", false);
  loadSettings();
}

void loadSettings() {
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    String key = "relay" + String(i);
    relays[i].currentTime = preferences.getUInt(key.c_str(), relays[i].defaultTime);
  }
  systemStatus.cycleCount = preferences.getUInt("cycles", 0);
  systemStatus.lastSanitization = preferences.getUInt("lastSan", 0);
}

void saveRelaySettings() {
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    String key = "relay" + String(i);
    preferences.putUInt(key.c_str(), relays[i].currentTime);
  }
  preferences.putUInt("cycles", systemStatus.cycleCount);
  preferences.putUInt("lastSan", systemStatus.lastSanitization);
}

// ============================================================================
// HARDWARE INITIALIZATION
// ============================================================================

void initDisplay() {
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);
  tft.begin();
  tft.setRotation(3);
  tft.fillScreen(COLOR_BG);
  Serial.println("TFT Display initialized");
}

void initRTC() {
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);
  
  if (rtc.begin()) {
    rtcAvailable = true;
    Serial.println("DS3231 RTC initialized");
    
    if (rtc.lostPower()) {
      Serial.println("RTC lost power, setting to compile time");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    
    DateTime now = rtc.now();
    Serial.print("Current RTC time: ");
    Serial.println(formatDateTime(now));
  } else {
    rtcAvailable = false;
    Serial.println("ERROR: RTC not found!");
  }
}

void initGPIO() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    pinMode(relays[i].pin, OUTPUT);
    digitalWrite(relays[i].pin, HIGH);
    relays[i].active = false;
  }
  
  Serial.println("GPIO pins initialized");
}

// ============================================================================
// RELAY CONTROL FUNCTIONS
// ============================================================================

void relayOn(uint8_t index) {
  if (index < RELAY_COUNT) {
    digitalWrite(relays[index].pin, LOW);
    relays[index].active = true;
    Serial.printf("Relay %d ON: %s\n", index, relays[index].name);
    
    // Update LED for this phase
    setAllLEDs(relays[index].ledColor);
    rgbLED.setBrightness(100);
    rgbLED.show();
  }
}

void relayOff(uint8_t index) {
  if (index < RELAY_COUNT) {
    digitalWrite(relays[index].pin, HIGH);
    relays[index].active = false;
    Serial.printf("Relay %d OFF: %s\n", index, relays[index].name);
  }
}

void allRelaysOff() {
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    relayOff(i);
  }
  Serial.println("All relays turned OFF");
}

// ============================================================================
// UI SCREENS WITH LED MATCHING COLORS
// ============================================================================

void showStandbyScreen() {
  tft.fillScreen(COLOR_BG);
  
  // Title with LED-themed design
  drawCenteredText("HELMET SANITIZER", 20, COLOR_TITLE, 2);
  
  // LED status indicator
  tft.fillRect(10, 45, 300, 3, COLOR_IDLE_BLUE);
  
  // RTC Status
  tft.setTextSize(1);
  tft.setTextColor(rtcAvailable ? COLOR_SUCCESS : COLOR_ERROR);
  tft.setCursor(10, 5);
  tft.print("RTC: ");
  tft.print(rtcAvailable ? "OK" : "N/A");
  
  // LED Status
  tft.setCursor(100, 5);
  tft.print("LED: READY");
  
  // Instructions
  drawCenteredText("Press to Start", 60, COLOR_HIGHLIGHT, 2);
  drawCenteredText("Long press to cancel", 85, COLOR_TEXT, 1);
  
  // Phase Indicators with matching LED colors
  tft.drawFastHLine(20, 110, 280, COLOR_TEXT);
  
  tft.setTextSize(1);
  int y = 130;
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    // Phase color indicator
    uint16_t phaseColor;
    switch(i) {
      case 0: phaseColor = COLOR_PHASE_UV; break;
      case 1: phaseColor = COLOR_PHASE_WATER; break;
      case 2: phaseColor = COLOR_PHASE_FOAM; break;
      case 3: phaseColor = COLOR_PHASE_DRY; break;
      default: phaseColor = COLOR_TEXT;
    }
    
    tft.fillRect(30, y-2, 8, 8, phaseColor);
    tft.drawRect(30, y-2, 8, 8, COLOR_TEXT);
    
    tft.setCursor(45, y);
    tft.setTextColor(COLOR_TEXT);
    tft.printf("%-12s:", relays[i].name);
    
    tft.setTextColor(phaseColor);
    tft.printf(" %s", formatTime(relays[i].currentTime).c_str());
    
    tft.setCursor(180, y);
    tft.setTextColor(COLOR_HIGHLIGHT);
    tft.print(relays[i].description);
    
    y += 20;
  }
  
  // Cycle Counter
  tft.setTextColor(COLOR_TEXT);
  tft.setCursor(30, 210);
  tft.printf("Cycles: %lu", systemStatus.cycleCount);
  
  // LED Brightness
  tft.setCursor(150, 210);
  tft.printf("LED Bright: %d%%", systemStatus.ledBrightness);
  
  updateClockDisplay();
}

void updateClockDisplay() {
  if (!rtcAvailable) return;
  
  DateTime now = rtc.now();
  
  tft.fillRect(200, 5, 115, 20, COLOR_BG);
  tft.setTextColor(COLOR_HIGHLIGHT);
  tft.setTextSize(1);
  tft.setCursor(200, 5);
  tft.printf("%02d:%02d:%02d", now.hour(), now.minute(), now.second());
  
  tft.setCursor(200, 15);
  tft.printf("%02d/%02d/%04d %s", 
             now.day(), now.month(), now.year(),
             daysOfWeek[now.dayOfTheWeek()]);
}

void showRunningScreen() {
  tft.fillScreen(COLOR_BG);
  
  // Title with phase-specific color
  uint16_t titleColor;
  switch(systemStatus.currentRelay) {
    case 0: titleColor = COLOR_PHASE_UV; break;
    case 1: titleColor = COLOR_PHASE_WATER; break;
    case 2: titleColor = COLOR_PHASE_FOAM; break;
    case 3: titleColor = COLOR_PHASE_DRY; break;
    default: titleColor = COLOR_TITLE;
  }
  
  drawCenteredText("SANITIZING IN PROGRESS", 20, titleColor, 2);
  
  // Current phase indicator
  tft.setTextSize(1);
  tft.setTextColor(COLOR_TEXT);
  tft.setCursor(10, 5);
  tft.printf("Phase: %d/4", systemStatus.currentRelay + 1);
  
  // LED status
  tft.setCursor(100, 5);
  tft.print("LED: ACTIVE");
  
  // Cancel instruction
  drawCenteredText("Long press to cancel", 220, COLOR_WARNING, 1);
  
  // Progress bar outline
  tft.drawRect(30, 60, 260, 20, COLOR_TEXT);
}

void updateRunningScreen() {
  if (systemStatus.state != STATE_RUNNING) return;
  
  uint32_t elapsed = (millis() - systemStatus.startTime) / 1000;
  uint32_t duration = relays[systemStatus.currentRelay].currentTime;
  
  if (elapsed > duration) elapsed = duration;
  
  // Progress bar with phase color
  uint16_t phaseColor;
  switch(systemStatus.currentRelay) {
    case 0: phaseColor = COLOR_PHASE_UV; break;
    case 1: phaseColor = COLOR_PHASE_WATER; break;
    case 2: phaseColor = COLOR_PHASE_FOAM; break;
    case 3: phaseColor = COLOR_PHASE_DRY; break;
    default: phaseColor = COLOR_PROGRESS;
  }
  
  int progressWidth = map(elapsed, 0, duration, 0, 258);
  tft.fillRect(31, 61, 258, 18, COLOR_BG);
  tft.fillRect(31, 61, progressWidth, 18, phaseColor);
  
  // Current relay info
  tft.fillRect(30, 90, 260, 100, COLOR_BG);
  
  // Phase name and description
  tft.setTextColor(phaseColor);
  tft.setTextSize(2);
  tft.setCursor(50, 95);
  tft.print(relays[systemStatus.currentRelay].name);
  
  tft.setTextColor(COLOR_TEXT);
  tft.setTextSize(1);
  tft.setCursor(50, 115);
  tft.print(relays[systemStatus.currentRelay].description);
  
  // Time remaining
  uint32_t remaining = duration - elapsed;
  tft.setTextColor(COLOR_HIGHLIGHT);
  tft.setTextSize(2);
  tft.setCursor(50, 135);
  tft.printf("Time: %s", formatTime(remaining).c_str());
  
  // Progress percentage
  uint8_t percent = (elapsed * 100) / duration;
  tft.setCursor(50, 165);
  tft.printf("Progress: %d%%", percent);
  
  // LED visual indicator on screen
  tft.setTextSize(1);
  tft.setTextColor(COLOR_TEXT);
  tft.setCursor(50, 185);
  tft.print("LED Status: ");
  
  // Show LED pattern representation
  for (int i = 0; i < 8; i++) {
    int x = 120 + (i * 12);
    if (i < map(percent, 0, 100, 0, 8)) {
      tft.fillRect(x, 185, 10, 10, phaseColor);
    } else {
      tft.drawRect(x, 185, 10, 10, COLOR_TEXT);
    }
  }
  
  updateClockDisplay();
}

void showCompleteScreen() {
  tft.fillScreen(COLOR_BG);
  
  drawCenteredText("SANITIZATION", 70, COLOR_PHASE_DRY, 3);
  drawCenteredText("COMPLETE", 110, COLOR_PHASE_DRY, 3);
  
  // LED success indicator
  tft.fillRect(100, 140, 120, 3, COLOR_READY_GREEN);
  
  drawCenteredText("Helmet is Fresh & Ready", 150, COLOR_HIGHLIGHT, 2);
  
  // LED status
  tft.setTextColor(COLOR_TEXT);
  tft.setTextSize(1);
  tft.setCursor(10, 5);
  tft.print("LED: SUCCESS");
  
  if (rtcAvailable) {
    DateTime now = rtc.now();
    tft.setCursor(80, 190);
    tft.printf("Completed: %02d:%02d:%02d", 
               now.hour(), now.minute(), now.second());
  }
  
  tft.setCursor(100, 210);
  tft.printf("Total Cycles: %lu", systemStatus.cycleCount);
}

// ============================================================================
// BUTTON HANDLING
// ============================================================================

void handleButton() {
  static bool lastButtonState = HIGH;
  static uint32_t pressStartTime = 0;
  
  bool currentState = digitalRead(BUTTON_PIN);
  
  if (lastButtonState == HIGH && currentState == LOW) {
    pressStartTime = millis();
    systemStatus.buttonPressed = true;
    
    // Visual LED feedback on button press
    if (systemStatus.state == STATE_IDLE) {
      // Quick white flash on button press
      setAllLEDs(COLOR_FOAM_WHITE);
      rgbLED.show();
      delay(100);
    }
  }
  
  if (lastButtonState == LOW && currentState == HIGH) {
    uint32_t pressDuration = millis() - pressStartTime;
    
    if (pressDuration > DEBOUNCE_DELAY) {
      if (pressDuration < LONG_PRESS_MS) {
        handleShortPress();
      } else {
        handleLongPress();
      }
    }
    
    systemStatus.buttonPressed = false;
    systemStatus.longPressDetected = false;
  }
  
  if (systemStatus.buttonPressed && !systemStatus.longPressDetected) {
    if (millis() - pressStartTime >= LONG_PRESS_MS) {
      systemStatus.longPressDetected = true;
      
      // LED feedback for long press detection
      if (systemStatus.state == STATE_RUNNING) {
        // Flash yellow warning
        setAllLEDs(COLOR_WARNING_YELLOW);
        rgbLED.show();
        delay(200);
        setAllLEDs(relays[systemStatus.currentRelay].ledColor);
        rgbLED.show();
      }
    }
  }
  
  lastButtonState = currentState;
}

void handleShortPress() {
  Serial.println("Short press detected");
  
  switch (systemStatus.state) {
    case STATE_IDLE:
      startSanitizationSequence();
      break;
      
    case STATE_COMPLETE:
    case STATE_CANCELLED:
    case STATE_ERROR:
      systemStatus.state = STATE_IDLE;
      showStandbyScreen();
      break;
      
    default:
      break;
  }
}

void handleLongPress() {
  Serial.println("Long press detected");
  
  if (systemStatus.state == STATE_RUNNING) {
    cancelSanitizationSequence();
  }
}

// ============================================================================
// SEQUENCE CONTROL
// ============================================================================

void startSanitizationSequence() {
  if (systemStatus.state != STATE_IDLE) return;
  
  Serial.println("Starting sanitization sequence");
  
  // LED startup sequence
  showStartupSequence();
  delay(500);
  
  // Initialize sequence
  systemStatus.state = STATE_RUNNING;
  systemStatus.currentRelay = 0;
  systemStatus.sequenceStartTime = millis();
  systemStatus.startTime = millis();
  
  // Increment cycle count
  systemStatus.cycleCount++;
  preferences.putUInt("cycles", systemStatus.cycleCount);
  
  // Turn on first relay with UV Orange LED
  relayOn(systemStatus.currentRelay);
  
  // Log start time
  if (rtcAvailable) {
    DateTime now = rtc.now();
    systemStatus.lastSanitization = now.unixtime();
    preferences.putUInt("lastSan", systemStatus.lastSanitization);
    
    Serial.print("Sequence started at: ");
    Serial.println(formatDateTime(now));
  }
  
  // Show running screen
  showRunningScreen();
}

void handleSequence() {
  if (systemStatus.state != STATE_RUNNING) return;
  
  // Check for timeout
  if (millis() - systemStatus.sequenceStartTime > MAX_SEQUENCE_TIME_MS) {
    emergencyStop("Sequence timeout");
    return;
  }
  
  // Update LEDs for current phase
  updateLEDsForState();
  
  // Check current relay duration
  uint32_t elapsed = (millis() - systemStatus.startTime) / 1000;
  
  if (elapsed >= relays[systemStatus.currentRelay].currentTime) {
    // Turn off current relay
    relayOff(systemStatus.currentRelay);
    
    // Log completion
    if (rtcAvailable) {
      DateTime now = rtc.now();
      Serial.printf("%s completed at %02d:%02d:%02d\n", 
                   relays[systemStatus.currentRelay].name,
                   now.hour(), now.minute(), now.second());
    }
    
    // Move to next relay
    systemStatus.currentRelay++;
    
    if (systemStatus.currentRelay < RELAY_COUNT) {
      // Smooth transition between LED colors
      uint32_t currentColor = relays[systemStatus.currentRelay - 1].ledColor;
      uint32_t nextColor = relays[systemStatus.currentRelay].ledColor;
      
      // Fade transition
      for (int i = 0; i <= 100; i += 5) {
        uint8_t r = ((100 - i) * ((currentColor >> 16) & 0xFF) + i * ((nextColor >> 16) & 0xFF)) / 100;
        uint8_t g = ((100 - i) * ((currentColor >> 8) & 0xFF) + i * ((nextColor >> 8) & 0xFF)) / 100;
        uint8_t b = ((100 - i) * (currentColor & 0xFF) + i * (nextColor & 0xFF)) / 100;
        
        setAllLEDs(rgbLED.Color(r, g, b));
        rgbLED.show();
        delay(10);
      }
      
      // Start next relay
      relayOn(systemStatus.currentRelay);
      systemStatus.startTime = millis();
      
      // Update screen for new phase
      showRunningScreen();
    } else {
      // Sequence complete
      completeSanitizationSequence();
    }
  }
  
  // Update display
  updateRunningScreen();
}

void completeSanitizationSequence() {
  Serial.println("Sanitization sequence completed");
  
  systemStatus.state = STATE_COMPLETE;
  allRelaysOff();
  
  // Success LED pattern
  for (int i = 0; i < 3; i++) {
    setAllLEDs(COLOR_READY_GREEN);
    rgbLED.show();
    delay(300);
    setAllLEDs(COLOR_OFF);
    rgbLED.show();
    delay(300);
  }
  
  // Final green display
  setAllLEDs(COLOR_READY_GREEN);
  rgbLED.setBrightness(80);
  rgbLED.show();
  
  // Log completion
  if (rtcAvailable) {
    DateTime now = rtc.now();
    Serial.print("Sequence completed at: ");
    Serial.println(formatDateTime(now));
  }
  
  showCompleteScreen();
  systemStatus.lastButtonPress = millis();
}

void cancelSanitizationSequence() {
  Serial.println("Cancelling sanitization sequence");
  
  systemStatus.state = STATE_CANCELLED;
  allRelaysOff();
  
  // Warning LED pattern
  for (int i = 0; i < 5; i++) {
    setAllLEDs(COLOR_WARNING_YELLOW);
    rgbLED.show();
    delay(200);
    setAllLEDs(COLOR_OFF);
    rgbLED.show();
    delay(200);
  }
  
  // Return to idle blue
  setAllLEDs(COLOR_IDLE_BLUE);
  rgbLED.setBrightness(50);
  rgbLED.show();
  
  // Log cancellation
  if (rtcAvailable) {
    DateTime now = rtc.now();
    Serial.print("Sequence cancelled at: ");
    Serial.println(formatDateTime(now));
  }
  
  // Show cancelled screen
  tft.fillScreen(COLOR_WARNING);
  drawCenteredText("CANCELLED", 80, COLOR_TEXT, 3);
  drawCenteredText("Sequence stopped", 130, COLOR_TEXT, 2);
  drawCenteredText("Returning to main...", 180, COLOR_TEXT, 1);
  
  systemStatus.lastButtonPress = millis();
}

void emergencyStop(const String& reason) {
  Serial.print("EMERGENCY STOP: ");
  Serial.println(reason);
  
  systemStatus.state = STATE_ERROR;
  allRelaysOff();
  
  // Emergency red LED pattern
  for (int i = 0; i < 10; i++) {
    setAllLEDs(COLOR_ERROR_RED);
    rgbLED.show();
    delay(100);
    setAllLEDs(COLOR_OFF);
    rgbLED.show();
    delay(100);
  }
  
  setAllLEDs(COLOR_ERROR_RED);
  rgbLED.show();
  
  tft.fillScreen(COLOR_ERROR);
  drawCenteredText("ERROR", 80, COLOR_TEXT, 3);
  drawCenteredText(reason, 130, COLOR_TEXT, 2);
  drawCenteredText("Restarting...", 180, COLOR_TEXT, 1);
  
  delay(3000);
  systemStatus.state = STATE_IDLE;
  
  // Return to idle
  setAllLEDs(COLOR_IDLE_BLUE);
  rgbLED.setBrightness(50);
  rgbLED.show();
  
  showStandbyScreen();
}

// ============================================================================
// SERIAL COMMAND FUNCTIONS
// ============================================================================

/**
 * Handle serial commands for debugging and configuration
 */
void handleSerialCommands() {
  if (Serial.available()) {
    String command = Serial.readStringUntil('\n');
    command.trim();
    
    if (command == "status") {
      printSystemStatus();
    }
    else if (command == "ledtest") {
      testLEDSequence();
    }
    else if (command == "ledbright") {
      setLEDBrightness(100);
    }
    else if (command == "leddim") {
      setLEDBrightness(30);
    }
    else if (command == "time") {
      printCurrentTime();
    }
    else if (command == "reset") {
      resetCycleCount();
    }
    else if (command == "save") {
      saveRelaySettings();
      Serial.println("Settings saved");
    }
    else if (command == "load") {
      loadSettings();
      Serial.println("Settings loaded");
    }
    else if (command.startsWith("set")) {
      handleSetCommand(command);
    }
    else if (command == "help") {
      printHelp();
    }
  }
}

/**
 * Test LED sequence
 */
void testLEDSequence() {
  Serial.println("Testing LED sequence...");
  
  uint32_t testColors[] = {COLOR_UV_ORANGE, COLOR_WATER_BLUE, COLOR_FOAM_WHITE, COLOR_READY_GREEN};
  const char* colorNames[] = {"UV Orange", "Water Blue", "Foam White", "Ready Green"};
  
  for (int i = 0; i < 4; i++) {
    Serial.printf("Showing: %s\n", colorNames[i]);
    setAllLEDs(testColors[i]);
    rgbLED.show();
    delay(1000);
  }
  
  // Return to current state
  updateLEDsForState();
  Serial.println("LED test complete");
}

/**
 * Set LED brightness
 */
void setLEDBrightness(uint8_t brightness) {
  rgbLED.setBrightness(brightness);
  rgbLED.show();
  systemStatus.ledBrightness = brightness;
  Serial.printf("LED brightness set to %d%%\n", brightness);
}

/**
 * Print system status to serial
 */
void printSystemStatus() {
  Serial.println("\n=== SYSTEM STATUS ===");
  Serial.printf("State: %d\n", systemStatus.state);
  Serial.printf("Current Relay: %d\n", systemStatus.currentRelay);
  Serial.printf("Cycle Count: %lu\n", systemStatus.cycleCount);
  Serial.printf("Last Sanitization: %lu\n", systemStatus.lastSanitization);
  
  Serial.println("\nRelay Configurations:");
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    Serial.printf("  %d. %-12s: %s (Pin: %d, Active: %s)\n",
                 i, relays[i].name, 
                 formatTime(relays[i].currentTime).c_str(),
                 relays[i].pin,
                 relays[i].active ? "ON" : "OFF");
  }
  
  printCurrentTime();
}

/**
 * Print current RTC time
 */
void printCurrentTime() {
  if (rtcAvailable) {
    DateTime now = rtc.now();
    Serial.print("RTC Time: ");
    Serial.println(formatDateTime(now));
    
    float temp = rtc.getTemperature();
    Serial.printf("Temperature: %.1f°C\n", temp);
  } else {
    Serial.println("RTC not available");
  }
}

/**
 * Reset cycle count
 */
void resetCycleCount() {
  systemStatus.cycleCount = 0;
  preferences.putUInt("cycles", 0);
  Serial.println("Cycle count reset to 0");
  showStandbyScreen();
}

/**
 * Handle set commands
 */
void handleSetCommand(String command) {
  // Format: "set relay time" e.g., "set 0 120" sets relay 0 to 120 seconds
  int relayIndex = command.substring(4, 5).toInt();
  int timeValue = command.substring(6).toInt();
  
  if (relayIndex >= 0 && relayIndex < RELAY_COUNT && timeValue > 0 && timeValue <= 600) {
    relays[relayIndex].currentTime = timeValue;
    Serial.printf("Set relay %d to %d seconds\n", relayIndex, timeValue);
  } else {
    Serial.println("Invalid set command. Use: set [0-3] [1-600]");
  }
}

/**
 * Print help information
 */
void printHelp() {
  Serial.println("\n=== SERIAL COMMANDS ===");
  Serial.println("status     - Show system status");
  Serial.println("time       - Show current RTC time");
  Serial.println("ledtest    - Test LED sequence");
  Serial.println("ledbright  - Set LED to 100% brightness");
  Serial.println("leddim     - Set LED to 30% brightness");
  Serial.println("set X Y    - Set relay X (0-3) to Y seconds (1-600)");
  Serial.println("save       - Save settings to storage");
  Serial.println("load       - Load settings from storage");
  Serial.println("reset      - Reset cycle count");
  Serial.println("help       - Show this help");
  Serial.println("=========================");
}

// ============================================================================
// MAIN SETUP AND LOOP
// ============================================================================

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(1000);
  Serial.println("\n\nHelmet Sanitizer System with RGB LED Starting...");
  
  initDisplay();
  initRTC();
  initGPIO();
  initRGBLED();
  initStorage();
  
  // Show startup sequence
  showStartupSequence();
  delay(1000);
  
  showStandbyScreen();
  
  Serial.println("System ready. Press button to start sanitization.");
  Serial.println("Type 'help' for serial commands.");
}

void loop() {
  handleButton();
  handleSerialCommands();
  
  // Update RTC display
  if (millis() - systemStatus.lastRTCUpdate >= RTC_UPDATE_INTERVAL) {
    if (systemStatus.state == STATE_IDLE) {
      updateClockDisplay();
    }
    systemStatus.lastRTCUpdate = millis();
  }
  
  // Handle sequence and LED updates
  if (systemStatus.state == STATE_RUNNING) {
    handleSequence();
  } else {
    // Update LED animations for current state
    updateLEDsForState();
  }
  
  // Auto-return from complete/cancelled/error states
  if ((systemStatus.state == STATE_COMPLETE || 
       systemStatus.state == STATE_CANCELLED ||
       systemStatus.state == STATE_ERROR) &&
      (millis() - systemStatus.lastButtonPress >= COMPLETE_SCREEN_MS)) {
    systemStatus.state = STATE_IDLE;
    showStandbyScreen();
  }
  
  delay(10);
}