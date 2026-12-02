#include <Adafruit_NeoPixel.h>

// ===== CONFIGURATION =====
const int buttonPin = 4;                    // Button on GPIO 4

// Relay pins (Active LOW)
const int relayPins[] = {16, 17, 18, 19};   // GPIO 16, 17, 18, 19
const int relayCount = 4;
const int relayTime = 5000;                 // 5 seconds per relay

// RGB Strip configuration
#define LED_PIN 23                          // Data pin for LED strip
#define LED_COUNT 60                        // Adjust to your strip length
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// System variables
bool sequenceActive = false;
unsigned long relayStartTime;
int currentRelay = 0;

// ===== SETUP =====
void setup() {
  Serial.begin(115200);
  Serial.println("Fountain Control System Starting...");
  
  // Initialize button
  pinMode(buttonPin, INPUT_PULLUP);
  
  // Initialize relays (Active LOW logic)
  for (int i = 0; i < relayCount; i++) {
    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], HIGH); // Start with relays OFF
  }
  
  // Initialize LED strip
  strip.begin();
  strip.setBrightness(100); // Start at 100/255 brightness
  strip.show();
  
  // Show READY state (GREEN pulse)
  Serial.println("System READY (Green Pulsing)");
  theaterChase(strip.Color(0, 30, 0), 50, 3); // Green chase effect
  setAllLEDs(0, 50, 0); // Solid dim green
}

// ===== MAIN LOOP =====
void loop() {
  if (!sequenceActive) {
    // System ready - pulsing green effect
    if (millis() % 2000 < 1000) {
      // Breathe effect for ready state
      int brightness = (sin(millis() * 0.003) * 25) + 30;
      setAllLEDs(0, brightness, 0);
    }
    
    // Check for button press
    if (digitalRead(buttonPin) == LOW) {
      delay(50); // Debounce
      if (digitalRead(buttonPin) == LOW) {
        startSequence();
      }
    }
  } else {
    // Sequence active - running effects
    runSequence();
    updateSequenceLighting();
  }
}

// ===== SEQUENCE CONTROL =====
void startSequence() {
  sequenceActive = true;
  currentRelay = 0;
  
  // Turn on first relay
  digitalWrite(relayPins[currentRelay], LOW);
  relayStartTime = millis();
  
  // Visual effect: Red flash then solid red
  colorWipe(strip.Color(255, 0, 0), 50); // Red wipe across strip
  Serial.println("=== SEQUENCE STARTED (RED) ===");
}

void runSequence() {
  unsigned long currentTime = millis();
  unsigned long elapsed = currentTime - relayStartTime;
  
  if (elapsed >= relayTime) {
    // Turn off current relay
    digitalWrite(relayPins[currentRelay], HIGH);
    Serial.print("Relay ");
    Serial.print(currentRelay + 1);
    Serial.println(" OFF");
    
    // Move to next relay
    currentRelay++;
    
    if (currentRelay < relayCount) {
      // Turn on next relay
      digitalWrite(relayPins[currentRelay], LOW);
      relayStartTime = currentTime;
      
      // Visual feedback for relay change
      theaterChase(strip.Color(255, 100, 0), 100, 2); // Orange chase
      
      Serial.print("Relay ");
      Serial.print(currentRelay + 1);
      Serial.println(" ON");
    } else {
      // Sequence completed
      sequenceActive = false;
      
      // Celebration effect
      rainbowCycle(10); // Rainbow effect
      colorWipe(strip.Color(0, 255, 0), 50); // Green wipe
      
      Serial.println("=== SEQUENCE COMPLETED (GREEN) ===");
      Serial.println("Ready for next press...");
    }
  }
}

// ===== LIGHTING EFFECTS =====
void updateSequenceLighting() {
  if (!sequenceActive) return;
  
  // Calculate progress through current relay
  unsigned long elapsed = millis() - relayStartTime;
  float progress = (float)elapsed / relayTime; // 0.0 to 1.0
  
  // Red with pulsing brightness during sequence
  int pulse = (sin(millis() * 0.01) * 30) + 100;
  int r = pulse;
  int g = 20; // Slight orange tint
  int b = 0;
  
  // Add "flowing" effect from start to end of strip
  for (int i = 0; i < LED_COUNT; i++) {
    // Create flowing pattern
    int pos = (i + millis() / 50) % LED_COUNT;
    int brightness = (sin(pos * 0.3 + progress * 6.28) * 50) + pulse;
    
    strip.setPixelColor(i, strip.Color(
      constrain(brightness, 50, 200),
      g,
      b
    ));
  }
  strip.show();
}

// ===== HELPER FUNCTIONS =====
void setAllLEDs(uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < LED_COUNT; i++) {
    strip.setPixelColor(i, strip.Color(r, g, b));
  }
  strip.show();
}

void colorWipe(uint32_t color, int wait) {
  for (int i = 0; i < LED_COUNT; i++) {
    strip.setPixelColor(i, color);
    strip.show();
    delay(wait);
  }
}

void theaterChase(uint32_t color, int wait, int cycles) {
  for (int j = 0; j < cycles; j++) {
    for (int q = 0; q < 3; q++) {
      for (int i = 0; i < LED_COUNT; i += 3) {
        strip.setPixelColor(i + q, color);
      }
      strip.show();
      delay(wait);
      for (int i = 0; i < LED_COUNT; i += 3) {
        strip.setPixelColor(i + q, 0);
      }
    }
  }
}

void rainbowCycle(uint8_t wait) {
  for (int j = 0; j < 256; j++) {
    for (int i = 0; i < LED_COUNT; i++) {
      strip.setPixelColor(i, Wheel(((i * 256 / LED_COUNT) + j) & 255));
    }
    strip.show();
    delay(wait);
  }
}

uint32_t Wheel(byte WheelPos) {
  WheelPos = 255 - WheelPos;
  if (WheelPos < 85) {
    return strip.Color(255 - WheelPos * 3, 0, WheelPos * 3);
  }
  if (WheelPos < 170) {
    WheelPos -= 85;
    return strip.Color(0, WheelPos * 3, 255 - WheelPos * 3);
  }
  WheelPos -= 170;
  return strip.Color(WheelPos * 3, 255 - WheelPos * 3, 0);
}