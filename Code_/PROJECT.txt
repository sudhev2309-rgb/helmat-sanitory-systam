#include <TFT_eSPI.h>
#include <FastLED.h>
#include <RTClib.h>
#include <WiFi.h>
#include <EEPROM.h>

// Pin Definitions
#define RELAY1 23
#define RELAY2 22
#define RELAY3 21
#define RELAY4 19
#define BUTTON_PIN 18
#define LED_PIN 13
#define BUZZER_PIN 15  // Changed to GPIO15
#define NUM_LEDS 24

// Timing Constants (in milliseconds)
#define RELAY1_TIME 120000    // 2 minutes
#define RELAY2_TIME 5000      // 5 seconds
#define RELAY3_TIME 120000    // 2 minutes
#define RELAY4_TIME 15000     // 15 seconds
#define BUZZER_BEEP_TIME 200  // 200ms beep
#define BUZZER_LONG_BEEP 1000 // 1 second long beep

// Colors
#define BACKGROUND_COLOR TFT_NAVY
#define TEXT_COLOR TFT_WHITE
#define HIGHLIGHT_COLOR TFT_YELLOW
#define PROGRESS_COLOR TFT_GREEN
#define RELAY_ON_COLOR TFT_GREEN
#define RELAY_OFF_COLOR TFT_RED
#define TIME_COLOR TFT_CYAN
#define DATE_COLOR TFT_MAGENTA

// Objects
TFT_eSPI tft = TFT_eSPI();
RTC_DS3231 rtc;
CRGB leds[NUM_LEDS];

// State Machine
enum MachineState {
  IDLE,
  RUNNING,
  RELAY1_ACTIVE,
  RELAY2_ACTIVE,
  RELAY3_ACTIVE,
  RELAY4_ACTIVE,
  COMPLETE,
  EMERGENCY_STOP
};

MachineState currentState = IDLE;
MachineState lastRelayState = IDLE;

// Timing Variables
unsigned long processStartTime = 0;
unsigned long relayStartTime = 0;
unsigned long buttonPressTime = 0;
unsigned long lastBuzzerTime = 0;
unsigned long lastDisplayUpdate = 0;
unsigned long totalProcessTime = 0;

// Relay States
bool relayActive[4] = {false, false, false, false};

// Statistics
int totalCycles = 0;
unsigned long lastCycleTime = 0;

// EEPROM Addresses
#define EEPROM_SIZE 64
#define ADDR_TOTAL_CYCLES 0

void setup() {
  Serial.begin(115200);
  
  // Initialize EEPROM
  EEPROM.begin(EEPROM_SIZE);
  totalCycles = EEPROM.readInt(ADDR_TOTAL_CYCLES);
  
  // Initialize components
  initPins();
  initDisplay();
  initRTC();
  initLEDs();
  
  // Startup sequence
  startupSequence();
  
  // Show Welcome Screen
  showWelcomeScreen();
  delay(3000);
  
  // Switch to main display
  drawMainScreen();
}

void loop() {
  handleButton();
  updateProcess();
  
  // Update display every 500ms to reduce flicker
  if(millis() - lastDisplayUpdate >= 500) {
    updateDisplay();
    lastDisplayUpdate = millis();
  }
  
  updateLEDs();
  delay(10);
}

// Initialize all GPIO pins
void initPins() {
  // Relay Pins
  pinMode(RELAY1, OUTPUT);
  pinMode(RELAY2, OUTPUT);
  pinMode(RELAY3, OUTPUT);
  pinMode(RELAY4, OUTPUT);
  
  // Input Pins
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  
  // Buzzer Pin
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  
  // Turn all relays OFF initially (HIGH for active LOW relays)
  digitalWrite(RELAY1, HIGH);
  digitalWrite(RELAY2, HIGH);
  digitalWrite(RELAY3, HIGH);
  digitalWrite(RELAY4, HIGH);
}

// Initialize TFT Display
void initDisplay() {
  tft.init();
  tft.setRotation(1);  // Landscape mode
  tft.fillScreen(BACKGROUND_COLOR);
  tft.setTextColor(TEXT_COLOR);
}

// Initialize RTC
void initRTC() {
  Wire.begin(21, 22);  // SDA=GPIO21, SCL=GPIO22 for ESP32
  
  if (!rtc.begin()) {
    Serial.println("❌ RTC not found! Check connections.");
    showDisplayError("RTC ERROR");
    // Continue without RTC, will use system time
  } else {
    Serial.println("✅ RTC initialized successfully!");
  }
  
  if (rtc.lostPower()) {
    Serial.println("⚠️ RTC lost power, setting time!");
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    beep(3, 100);  // Three short beeps to indicate time set
  }
  
  // Display RTC temperature (DS3231 has built-in temperature sensor)
  float temp = rtc.getTemperature();
  Serial.print("🌡️ RTC Temperature: ");
  Serial.print(temp);
  Serial.println("°C");
}

// Initialize RGB LEDs
void initLEDs() {
  FastLED.addLeds<WS2812, LED_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(50);
  setAllLEDs(CRGB::Red);
}

// Startup sequence with buzzer and LED test
void startupSequence() {
  Serial.println("\n🔧 SYSTEM STARTUP SEQUENCE");
  
  // Test buzzer
  beep(1, 100);
  delay(200);
  beep(2, 50);
  
  // LED test sequence
  Serial.println("💡 Testing LEDs...");
  testLEDSequence();
  
  // Relay test (briefly activate each)
  Serial.println("⚡ Testing Relays...");
  testRelays();
  
  Serial.println("✅ Startup complete!");
  beep(1, 200);
}

// Test LED sequence
void testLEDSequence() {
  // Red
  setAllLEDs(CRGB::Red);
  delay(300);
  
  // Green
  setAllLEDs(CRGB::Green);
  delay(300);
  
  // Blue
  setAllLEDs(CRGB::Blue);
  delay(300);
  
  // White
  setAllLEDs(CRGB::White);
  delay(300);
  
  // Back to Red
  setAllLEDs(CRGB::Red);
}

// Test all relays briefly
void testRelays() {
  for(int i = 0; i < 4; i++) {
    activateRelayTest(i);
    delay(200);
    deactivateRelay(i);
    delay(100);
  }
}

// Welcome Screen with animation
void showWelcomeScreen() {
  tft.fillScreen(TFT_BLACK);
  
  // Animated border
  for(int i = 0; i < 5; i++) {
    tft.drawRoundRect(10+i, 10+i, tft.width()-20-2*i, tft.height()-20-2*i, 10, TFT_CYAN);
    delay(50);
  }
  
  // Company/Project Name
  tft.setTextSize(3);
  tft.setTextColor(TFT_GREEN);
  tft.setTextDatum(MC_DATUM);
  
  tft.drawString("HELMET", tft.width()/2, 50);
  delay(500);
  
  tft.setTextColor(TFT_YELLOW);
  tft.drawString("SANITIZATION", tft.width()/2, 90);
  delay(500);
  
  tft.setTextSize(2);
  tft.setTextColor(TFT_CYAN);
  tft.drawString("& DISINFECTION", tft.width()/2, 130);
  delay(500);
  
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE);
  tft.drawString("SYSTEM", tft.width()/2, 160);
  
  // Version and cycle count
  tft.drawString("V1.0 | Cycles: " + String(totalCycles), tft.width()/2, 180);
  
  // Loading bar with beep
  for(int i = 0; i < tft.width()-40; i+=5) {
    tft.drawFastHLine(20, 200, i, TFT_GREEN);
    if(i % 20 == 0) beep(1, 50);
    delay(30);
  }
  
  beep(2, 100);
}

// Main display screen
void drawMainScreen() {
  tft.fillScreen(BACKGROUND_COLOR);
  
  // Draw header with gradient effect
  for(int i = 0; i < 30; i++) {
    tft.drawFastHLine(0, i, tft.width(), tft.color565(0, 0, 50 + i*2));
  }
  
  tft.setTextSize(2);
  tft.setTextColor(TFT_YELLOW);
  tft.setCursor(10, 5);
  tft.print("🧼 HELMET SANITIZER");
  
  // Draw time/date area with boxes
  drawDateTimeArea();
  
  // Draw process status area
  tft.fillRoundRect(5, 65, tft.width()-10, 40, 5, TFT_DARKGREY);
  
  // Draw relay status area
  drawRelayStatusArea();
  
  // Draw progress bar area
  tft.fillRoundRect(10, 150, tft.width()-20, 20, 5, TFT_BLACK);
  tft.drawRoundRect(10, 150, tft.width()-20, 20, 5, TFT_WHITE);
  
  // Draw time remaining area
  tft.fillRect(0, 175, tft.width(), 25, TFT_BLACK);
  
  // Draw button prompt area
  tft.fillRoundRect(5, 205, tft.width()-10, 30, 5, TFT_DARKGREEN);
  
  // Draw statistics area
  tft.fillRect(0, 235, tft.width(), 25, TFT_BLACK);
  
  // Update initial display
  updateButtonPrompt();
  updateStatistics();
}

// Draw date/time area
void drawDateTimeArea() {
  tft.fillRect(0, 35, tft.width(), 25, TFT_BLACK);
  tft.drawFastHLine(0, 34, tft.width(), TFT_WHITE);
  tft.drawFastHLine(0, 60, tft.width(), TFT_WHITE);
}

// Draw relay status area
void drawRelayStatusArea() {
  String relayNames[] = {"UV STERIL", "SPRAY", "DRYING", "FINAL"};
  String relayTimes[] = {"2:00", "0:05", "2:00", "0:15"};
  
  for(int i = 0; i < 4; i++) {
    int x = 5 + (i % 2) * 117;
    int y = 110 + (i / 2) * 35;
    
    // Relay box
    tft.fillRoundRect(x, y, 112, 30, 3, TFT_BLACK);
    tft.drawRoundRect(x, y, 112, 30, 3, TFT_WHITE);
    
    // Relay name
    tft.setTextSize(1);
    tft.setTextColor(TFT_WHITE);
    tft.setCursor(x + 5, y + 3);
    tft.print("RELAY " + String(i+1));
    
    // Relay function
    tft.setTextSize(1);
    tft.setCursor(x + 5, y + 12);
    tft.print(relayNames[i]);
    
    // Time duration
    tft.setTextSize(1);
    tft.setTextColor(TFT_CYAN);
    tft.setCursor(x + 5, y + 21);
    tft.print("Time: " + relayTimes[i]);
    
    // Status indicator (will be updated dynamically)
    tft.fillCircle(x + 95, y + 15, 8, TFT_RED);
  }
}

// Update button prompt based on state
void updateButtonPrompt() {
  tft.fillRoundRect(5, 205, tft.width()-10, 30, 5, TFT_DARKGREEN);
  tft.setTextSize(2);
  tft.setTextColor(TFT_WHITE);
  tft.setTextDatum(MC_DATUM);
  
  if(currentState == IDLE) {
    tft.drawString("▶️ PRESS TO START", tft.width()/2, 220);
  } else if(currentState == COMPLETE) {
    tft.drawString("🔄 READY FOR NEXT", tft.width()/2, 220);
  } else if(currentState == EMERGENCY_STOP) {
    tft.drawString("⏹️ EMERGENCY STOP", tft.width()/2, 220);
  } else {
    tft.drawString("⏸️ PROCESS RUNNING", tft.width()/2, 220);
  }
}

// Update statistics display
void updateStatistics() {
  tft.fillRect(0, 235, tft.width(), 25, TFT_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE);
  tft.setCursor(5, 237);
  
  tft.print("Cycles: " + String(totalCycles));
  
  // Show RTC temperature if available
  if(rtc.isrunning()) {
    float temp = rtc.getTemperature();
    tft.setCursor(120, 237);
    tft.print("Temp: " + String(temp, 1) + "°C");
  }
  
  // Show last cycle time
  if(lastCycleTime > 0) {
    tft.setCursor(200, 237);
    tft.print("Last: " + formatTimeShort(millis() - lastCycleTime));
  }
}

// Handle push button with long press for emergency stop
void handleButton() {
  static bool lastButtonState = HIGH;
  static unsigned long pressStartTime = 0;
  bool buttonState = digitalRead(BUTTON_PIN);
  
  // Button pressed (LOW)
  if (buttonState == LOW && lastButtonState == HIGH) {
    pressStartTime = millis();
    beep(1, 50);  // Short click feedback
  }
  
  // Button released (HIGH)
  if (buttonState == HIGH && lastButtonState == LOW) {
    unsigned long pressDuration = millis() - pressStartTime;
    
    // Short press (less than 500ms)
    if (pressDuration < 500) {
      if (currentState == IDLE) {
        startProcess();
      } else if (currentState == COMPLETE) {
        resetProcess();
      }
    }
  }
  
  // Long press detection (for emergency stop)
  if (buttonState == LOW && millis() - pressStartTime > 2000) {
    if(currentState >= RELAY1_ACTIVE && currentState <= RELAY4_ACTIVE) {
      emergencyStop();
    }
  }
  
  lastButtonState = buttonState;
}

// Start the sanitization process
void startProcess() {
  currentState = RUNNING;
  processStartTime = millis();
  totalProcessTime = RELAY1_TIME + RELAY2_TIME + RELAY3_TIME + RELAY4_TIME;
  
  // Start beep sequence
  beep(3, 100);
  
  // Set LEDs to RED
  setAllLEDs(CRGB::Red);
  
  // Update display
  tft.fillRoundRect(5, 65, tft.width()-10, 40, 5, TFT_DARKGREY);
  tft.setTextSize(2);
  tft.setTextColor(TFT_YELLOW);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("PROCESS STARTED", tft.width()/2, 85);
  
  // Start with Relay 1
  delay(500);
  activateRelay(0, RELAY1_TIME);
  currentState = RELAY1_ACTIVE;
  beep(1, 200);
}

// Update the running process
void updateProcess() {
  if (currentState == IDLE || currentState == COMPLETE || currentState == EMERGENCY_STOP) return;
  
  unsigned long currentTime = millis();
  unsigned long elapsedTime = currentTime - relayStartTime;
  
  switch(currentState) {
    case RELAY1_ACTIVE:
      if (elapsedTime >= RELAY1_TIME) {
        deactivateRelay(0);
        beep(2, 100);  // Double beep for stage change
        activateRelay(1, RELAY2_TIME);
        currentState = RELAY2_ACTIVE;
      }
      break;
      
    case RELAY2_ACTIVE:
      if (elapsedTime >= RELAY2_TIME) {
        deactivateRelay(1);
        beep(2, 100);
        activateRelay(2, RELAY3_TIME);
        currentState = RELAY3_ACTIVE;
      }
      break;
      
    case RELAY3_ACTIVE:
      if (elapsedTime >= RELAY3_TIME) {
        deactivateRelay(2);
        beep(2, 100);
        activateRelay(3, RELAY4_TIME);
        currentState = RELAY4_ACTIVE;
      }
      break;
      
    case RELAY4_ACTIVE:
      if (elapsedTime >= RELAY4_TIME) {
        deactivateRelay(3);
        currentState = COMPLETE;
        processComplete();
      } else if (elapsedTime >= RELAY4_TIME - 3000) {
        // Last 3 seconds - fast blinking LEDs
        unsigned long timeLeft = RELAY4_TIME - elapsedTime;
        if(timeLeft % 500 < 250) {
          setAllLEDs(CRGB::Red);
        } else {
          setAllLEDs(CRGB::Yellow);
        }
      }
      break;
      
    default:
      break;
  }
}

// Activate a specific relay
void activateRelay(int relayNum, unsigned long duration) {
  relayActive[relayNum] = true;
  relayStartTime = millis();
  
  // Turn relay ON
  switch(relayNum) {
    case 0: digitalWrite(RELAY1, LOW); break;
    case 1: digitalWrite(RELAY2, LOW); break;
    case 2: digitalWrite(RELAY3, LOW); break;
    case 3: digitalWrite(RELAY4, LOW); break;
  }
  
  updateRelayIndicator(relayNum, true);
  
  // Update status display
  tft.fillRoundRect(5, 65, tft.width()-10, 40, 5, TFT_DARKGREY);
  tft.setTextSize(2);
  tft.setTextColor(TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  
  String statusMessages[] = {
    "UV STERILIZATION ACTIVE",
    "SPRAYING DISINFECTANT",
    "DRYING CYCLE IN PROGRESS",
    "FINAL SANITIZATION"
  };
  tft.drawString(statusMessages[relayNum], tft.width()/2, 85);
}

// Test relay activation (brief)
void activateRelayTest(int relayNum) {
  switch(relayNum) {
    case 0: digitalWrite(RELAY1, LOW); break;
    case 1: digitalWrite(RELAY2, LOW); break;
    case 2: digitalWrite(RELAY3, LOW); break;
    case 3: digitalWrite(RELAY4, LOW); break;
  }
}

// Deactivate a specific relay
void deactivateRelay(int relayNum) {
  relayActive[relayNum] = false;
  
  // Turn relay OFF
  switch(relayNum) {
    case 0: digitalWrite(RELAY1, HIGH); break;
    case 1: digitalWrite(RELAY2, HIGH); break;
    case 2: digitalWrite(RELAY3, HIGH); break;
    case 3: digitalWrite(RELAY4, HIGH); break;
  }
  
  updateRelayIndicator(relayNum, false);
}

// Update relay indicator on display
void updateRelayIndicator(int relayNum, bool active) {
  int x = 5 + (relayNum % 2) * 117 + 95;
  int y = 110 + (relayNum / 2) * 35 + 15;
  
  if(active) {
    tft.fillCircle(x, y, 8, TFT_GREEN);
    // Blink effect
    delay(100);
    tft.fillCircle(x, y, 8, TFT_YELLOW);
    delay(100);
    tft.fillCircle(x, y, 8, TFT_GREEN);
  } else {
    tft.fillCircle(x, y, 8, TFT_RED);
  }
}

// Process complete handler
void processComplete() {
  // Increment cycle count
  totalCycles++;
  lastCycleTime = millis();
  
  // Save to EEPROM
  EEPROM.writeInt(ADDR_TOTAL_CYCLES, totalCycles);
  EEPROM.commit();
  
  // Set LEDs to GREEN
  setAllLEDs(CRGB::Green);
  
  // Success beep sequence
  beepSuccess();
  
  // Update display
  tft.fillRoundRect(5, 65, tft.width()-10, 40, 5, TFT_DARKGREY);
  tft.setTextSize(2);
  tft.setTextColor(TFT_GREEN);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("✅ PROCESS COMPLETE!", tft.width()/2, 85);
  
  // Update statistics
  updateStatistics();
  
  // Update button prompt
  updateButtonPrompt();
  
  Serial.println("✅ Sanitization cycle completed!");
  Serial.println("📊 Total cycles: " + String(totalCycles));
}

// Emergency stop function
void emergencyStop() {
  beep(3, 300);  // Long emergency beeps
  
  // Turn off all relays
  for(int i = 0; i < 4; i++) {
    deactivateRelay(i);
  }
  
  currentState = EMERGENCY_STOP;
  
  // Set LEDs to blinking RED
  for(int i = 0; i < 5; i++) {
    setAllLEDs(CRGB::Red);
    delay(200);
    setAllLEDs(CRGB::Black);
    delay(200);
  }
  setAllLEDs(CRGB::Red);
  
  // Update display
  tft.fillRoundRect(5, 65, tft.width()-10, 40, 5, TFT_DARKGREY);
  tft.setTextSize(2);
  tft.setTextColor(TFT_RED);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("⚠️ EMERGENCY STOPPED", tft.width()/2, 85);
  
  updateButtonPrompt();
  
  Serial.println("⚠️ EMERGENCY STOP ACTIVATED!");
}

// Reset process for next cycle
void resetProcess() {
  currentState = IDLE;
  
  // Reset LEDs to RED
  setAllLEDs(CRGB::Red);
  
  // Reset display
  tft.fillRoundRect(5, 65, tft.width()-10, 40, 5, TFT_DARKGREY);
  tft.setTextSize(2);
  tft.setTextColor(TFT_YELLOW);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("READY FOR NEXT HELMET", tft.width()/2, 85);
  
  // Reset progress bar
  tft.fillRoundRect(12, 152, tft.width()-24, 16, 5, TFT_BLACK);
  
  // Clear remaining time
  tft.fillRect(0, 175, tft.width(), 25, TFT_BLACK);
  
  updateButtonPrompt();
  
  beep(1, 100);
}

// Update main display
void updateDisplay() {
  static int lastSecond = -1;
  
  // Update time and date
  DateTime now;
  if(rtc.isrunning()) {
    now = rtc.now();
  } else {
    // Use system time if RTC fails
    now = DateTime(millis() / 1000);
  }
  
  // Only update time display every second
  if(now.second() != lastSecond) {
    lastSecond = now.second();
    
    tft.fillRect(0, 35, tft.width(), 25, TFT_BLACK);
    
    // Time (left side)
    tft.setTextSize(2);
    tft.setTextColor(TIME_COLOR);
    
    char timeStr[20];
    sprintf(timeStr, "🕐 %02d:%02d:%02d", now.hour(), now.minute(), now.second());
    tft.setCursor(10, 37);
    tft.print(timeStr);
    
    // Date (right side)
    tft.setTextColor(DATE_COLOR);
    
    char dateStr[20];
    sprintf(dateStr, "📅 %02d/%02d/%04d", now.day(), now.month(), now.year());
    tft.setCursor(150, 37);
    tft.print(dateStr);
  }
  
  // Update progress and remaining time if process is running
  if(currentState >= RELAY1_ACTIVE && currentState <= RELAY4_ACTIVE) {
    unsigned long totalElapsed = millis() - processStartTime;
    unsigned long remaining = totalProcessTime - totalElapsed;
    
    // Update progress bar
    int progressWidth = map(totalElapsed, 0, totalProcessTime, 0, tft.width()-24);
    tft.fillRoundRect(12, 152, progressWidth, 16, 5, PROGRESS_COLOR);
    
    // Update remaining time
    tft.fillRect(0, 175, tft.width(), 25, TFT_BLACK);
    tft.setTextSize(2);
    tft.setTextColor(TFT_YELLOW);
    tft.setTextDatum(MC_DATUM);
    
    int minutes = remaining / 60000;
    int seconds = (remaining % 60000) / 1000;
    
    char timeLeft[20];
    sprintf(timeLeft, "⏳ %02d:%02d remaining", minutes, seconds);
    tft.drawString(timeLeft, tft.width()/2, 187);
  }
}

// Update RGB LEDs based on state
void updateLEDs() {
  static unsigned long lastLEDUpdate = 0;
  
  if(millis() - lastLEDUpdate < 100) return;
  lastLEDUpdate = millis();
  
  if(currentState == IDLE) {
    // Slow breathing RED
    int brightness = 100 + 50 * sin(millis() * 0.002);
    setAllLEDs(CRGB(brightness, 0, 0));
  }
  else if(currentState == COMPLETE) {
    // Slow pulsing GREEN
    int brightness = 100 + 50 * sin(millis() * 0.001);
    setAllLEDs(CRGB(0, brightness, 0));
  }
  else if(currentState == EMERGENCY_STOP) {
    // Fast blinking RED
    if(millis() % 400 < 200) {
      setAllLEDs(CRGB::Red);
    } else {
      setAllLEDs(CRGB::Black);
    }
  }
}

// Buzzer functions
void beep(int count, int duration) {
  for(int i = 0; i < count; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(duration);
    digitalWrite(BUZZER_PIN, LOW);
    if(i < count - 1) delay(50);
  }
}

void beepSuccess() {
  // Success melody
  digitalWrite(BUZZER_PIN, HIGH);
  delay(200);
  digitalWrite(BUZZER_PIN, LOW);
  delay(50);
  digitalWrite(BUZZER_PIN, HIGH);
  delay(100);
  digitalWrite(BUZZER_PIN, LOW);
  delay(50);
  digitalWrite(BUZZER_PIN, HIGH);
  delay(300);
  digitalWrite(BUZZER_PIN, LOW);
}

// Helper functions
void setAllLEDs(CRGB color) {
  fill_solid(leds, NUM_LEDS, color);
  FastLED.show();
}

String formatTimeShort(unsigned long ms) {
  if(ms < 60000) return String(ms/1000) + "s";
  return String(ms/60000) + "m";
}

void showDisplayError(String error) {
  tft.fillScreen(TFT_RED);
  tft.setTextSize(2);
  tft.setTextColor(TFT_WHITE);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("ERROR", tft.width()/2, 100);
  tft.drawString(error, tft.width()/2, 130);
}