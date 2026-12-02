// Button pin
const int buttonPin = 4;

// Relay pins - Updated to GPIO 16, 17, 18, 19
const int relayPins[] = {16, 17, 18, 19}; // Relay1, Relay2, Relay3, Relay4
const int relayCount = 4;
const int relayTime = 5000; // 5 seconds per relay

// Variables
bool sequenceActive = false;
unsigned long relayStartTime;
int currentRelay = 0;                                                                                                                                                                                  

void setup() {
  Serial.begin(115200);
  
  // Button setup
  pinMode(buttonPin, INPUT_PULLUP);
  
  // Relay setup - START WITH ALL RELAYS OFF (HIGH for Active LOW modules)
  for (int i = 0; i < relayCount; i++) {
    pinMode(relayPins[i], OUTPUT);
    digitalWrite(relayPins[i], HIGH); // HIGH = Relay OFF (for Active LOW)
  }
  
  Serial.println("System Ready. Press button to start sequence.");
  Serial.println("Relay Pins: GPIO 16, 17, 18, 19 (Active LOW logic)");
}

void loop() {
  // Check button only if sequence is not active
  if (!sequenceActive) {
    if (digitalRead(buttonPin) == LOW) {
      delay(50); // Simple debounce
      if (digitalRead(buttonPin) == LOW) {
        startSequence();
      }
    }
  } else {
    // Sequence is active
    runSequence();
  }
}

void startSequence() {
  sequenceActive = true;
  currentRelay = 0;
  digitalWrite(relayPins[currentRelay], LOW); // LOW = Relay ON (for Active LOW)
  relayStartTime = millis();
  
  Serial.println("Sequence started!");
  Serial.print("Relay ");
  Serial.print(currentRelay + 1);
  Serial.println(" ON (GPIO " + String(relayPins[currentRelay]) + " = LOW)");
}

void runSequence() {
  unsigned long currentTime = millis();
  
  if (currentTime - relayStartTime >= relayTime) {
    // Turn off current relay
    digitalWrite(relayPins[currentRelay], HIGH); // HIGH = Relay OFF
    Serial.print("Relay ");
    Serial.print(currentRelay + 1);
    Serial.println(" OFF");
    
    // Move to next relay
    currentRelay++;
    
    if (currentRelay < relayCount) {
      // Turn on next relay
      digitalWrite(relayPins[currentRelay], LOW); // LOW = Relay ON
      relayStartTime = currentTime;
      
      Serial.print("Relay ");
      Serial.print(currentRelay + 1);
      Serial.println(" ON (GPIO " + String(relayPins[currentRelay]) + " = LOW)");
    } else {
      // Sequence completed
      sequenceActive = false;
      Serial.println("Sequence completed. Waiting for next button press.");
    }
  }
}