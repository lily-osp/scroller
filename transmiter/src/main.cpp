#include <Arduino.h>
#include <BleMouse.h>

// Pins for Rotary Encoder
const int PIN_A = 4;
const int PIN_B = 5;
const int PIN_SW = 2; // Encoder button

BleMouse bleMouse("Scroller-C3", "Espressif", 100);

// Operating Modes
enum ScrollMode {
  MODE_VERTICAL,
  MODE_HORIZONTAL,
  MODE_RESOLUTION
};

ScrollMode currentMode = MODE_VERTICAL;
int scrollResolution = 1; // Sensitivity multiplier

// Encoder/Button State
volatile int scrollCount = 0;
volatile int lastA = -1;
volatile bool buttonPressed = false;

void IRAM_ATTR handleEncoder() {
  int a = digitalRead(PIN_A);
  int b = digitalRead(PIN_B);
  
  if (a != lastA) {
    if (b != a) scrollCount++;
    else scrollCount--;
    lastA = a;
  }
}

void IRAM_ATTR handleButton() {
  buttonPressed = true;
}

void setup() {
  Serial.begin(115200);
  
  pinMode(PIN_A, INPUT_PULLUP);
  pinMode(PIN_B, INPUT_PULLUP);
  pinMode(PIN_SW, INPUT_PULLUP);
  
  lastA = digitalRead(PIN_A);
  
  attachInterrupt(digitalPinToInterrupt(PIN_A), handleEncoder, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_SW), handleButton, FALLING);

  Serial.println("Starting Scroller-C3 Multi-Mode...");
  bleMouse.begin();
}

void loop() {
  if (bleMouse.isConnected()) {
    // Handle Mode Switching
    if (buttonPressed) {
      delay(50); // Debounce
      if (digitalRead(PIN_SW) == LOW) {
        currentMode = (ScrollMode)((currentMode + 1) % 3);
        Serial.print("Mode Switched to: ");
        if (currentMode == MODE_VERTICAL) Serial.println("VERTICAL SCROLL");
        else if (currentMode == MODE_HORIZONTAL) Serial.println("HORIZONTAL SCROLL");
        else if (currentMode == MODE_RESOLUTION) Serial.printf("RESOLUTION (Current: %d)\n", scrollResolution);
      }
      while(digitalRead(PIN_SW) == LOW) delay(10); // Wait for release
      buttonPressed = false;
    }

    // Handle Rotation Logic
    if (scrollCount != 0) {
      int pulses = scrollCount;
      scrollCount = 0;

      switch (currentMode) {
        case MODE_VERTICAL:
          bleMouse.move(0, 0, pulses * scrollResolution);
          break;
        
        case MODE_HORIZONTAL:
          bleMouse.move(0, 0, 0, pulses * scrollResolution);
          break;

        case MODE_RESOLUTION:
          scrollResolution += pulses;
          if (scrollResolution < 1) scrollResolution = 1;
          if (scrollResolution > 10) scrollResolution = 10;
          Serial.printf("Sensitivity: %d\n", scrollResolution);
          break;
      }
    }
  }
  delay(10); 
}
