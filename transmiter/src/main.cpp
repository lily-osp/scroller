#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include "esp_sleep.h"
#include "esp_pm.h"
#include <nvs_flash.h>
#include "driver/gpio.h"

// PIN MAPPING
const int PIN_CLK = 2; 
const int PIN_DT  = 3; 
const int PIN_SW  = 4; 
const int PIN_LED = 8; 

enum ScrollMode { MODE_VERTICAL, MODE_HORIZONTAL };
ScrollMode currentMode = MODE_VERTICAL;

// INACTIVITY TRACKING
unsigned long lastActivityTime = 0;
const unsigned long DEEP_SLEEP_TIMEOUT = 300000; // 5 minutes

void updateActivity() {
    lastActivityTime = millis();
}

// PREMIUM SCROLL ENGINE
float subStepBank = 0;    
float momentumBank = 0;   // Stores kinetic energy
float momentumDecay = 0.85; // How fast momentum dies (closer to 1 = longer spin)
float smoothedMultiplier = 1.0; // Input EMA filter
int lastDirection = 0;

volatile int physicalPulses = 0;
volatile unsigned long lastPulseTime = 0;
volatile unsigned long pulseInterval = 999;

unsigned long lastStatusTime = 0;
unsigned long lastBlinkTime = 0;
bool ledState = false;

NimBLEServer* pServer;
NimBLEHIDDevice* hid;
NimBLECharacteristic* inputMouse;
bool connected = false;

const uint8_t reportDescriptor[] = {
  0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00, 0x05, 0x09,
  0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01,
  0x81, 0x02, 0x95, 0x01, 0x75, 0x03, 0x81, 0x03, 0x05, 0x01, 0x09, 0x30,
  0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x03,
  0x81, 0x06, 0x05, 0x0c, 0x0a, 0x38, 0x02, 0x15, 0x81, 0x25, 0x7f, 0x75,
  0x08, 0x95, 0x01, 0x81, 0x06, 0xc0, 0xc0
};

// 16-state lookup table. 0 = invalid/bounce, 1 = CW, -1 = CCW
const int8_t encoderStates[] = {
  0, -1,  1,  0,
  1,  0,  0, -1,
 -1,  0,  0,  1,
  0,  1, -1,  0
};

void IRAM_ATTR handleEncoder() {
    static uint8_t oldState = 3;
    static int8_t stepCounter = 0;
    
    uint8_t newState = (digitalRead(PIN_CLK) << 1) | digitalRead(PIN_DT);
    
    if (newState != oldState) {
        uint8_t index = (oldState << 2) | newState;
        int8_t dir = encoderStates[index];
        oldState = newState;
        
        if (dir != 0) {
            stepCounter += dir;
        } else {
            // JITTER KILLER: 
            // Invalid transition (skipped a state due to severe bounce).
            // Nuke the accumulator to prevent false triggers!
            stepCounter = 0; 
        }

        // We trigger a scroll event every 2 valid, continuous sequential states.
        if (abs(stepCounter) >= 2) {
            unsigned long now = millis();
            int finalDirection = (stepCounter > 0) ? 1 : -1;
            
            pulseInterval = now - lastPulseTime;
            lastPulseTime = now;
            physicalPulses += finalDirection;
            lastActivityTime = now;
            
            stepCounter = 0; // Reset for next click
        }
    }
}

volatile bool buttonPressed = false;
volatile unsigned long lastButtonTime = 0;
void IRAM_ATTR handleButton() { 
    unsigned long now = millis();
    if (now - lastButtonTime > 50) { // 50ms hardware debounce filter
        buttonPressed = true; 
        lastActivityTime = now;
        lastButtonTime = now;
    }
}

bool advertisingSlow = false;
unsigned long modeFlashStart = 0;

class MyServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* s, NimBLEConnInfo& i) override { 
        Serial.println("C"); 
        s->updateConnParams(i.getConnHandle(), 12, 24, 99, 500);
        advertisingSlow = false;
    }
    void onDisconnect(NimBLEServer* s, NimBLEConnInfo& i, int r) override { 
        Serial.println("D"); 
        advertisingSlow = false;
        NimBLEDevice::getAdvertising()->setMinInterval(32); // Reset to fast: 20ms
        NimBLEDevice::getAdvertising()->setMaxInterval(64); // 40ms
        NimBLEDevice::startAdvertising(); 
    }
};

void setup() {
    setCpuFrequencyMhz(80); // Capped at 80MHz for power/stability balance
    Serial.begin(115200);

    // Initialize NVS to ensure bonding keys are saved/loaded across deep sleep
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    
    pinMode(PIN_CLK, INPUT_PULLUP);
    pinMode(PIN_DT, INPUT_PULLUP);
    pinMode(PIN_SW, INPUT_PULLUP);

    // Hold pull-ups during deep sleep so it doesn't wake immediately
    gpio_hold_en((gpio_num_t)PIN_CLK);
    gpio_hold_en((gpio_num_t)PIN_SW);
    gpio_deep_sleep_hold_en();

    pinMode(PIN_LED, OUTPUT);
    // Wake-up visual indicator
    digitalWrite(PIN_LED, LOW);
    delay(200);
    digitalWrite(PIN_LED, HIGH);

    attachInterrupt(digitalPinToInterrupt(PIN_CLK), handleEncoder, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_DT), handleEncoder, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_SW), handleButton, FALLING);

    NimBLEDevice::init("Scroller-Pro");
    NimBLEDevice::setPower(ESP_PWR_LVL_P18); // Stronger signal
    NimBLEDevice::setSecurityAuth(true, true, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    
    pServer = NimBLEDevice::createServer();
    pServer->setCallbacks(new MyServerCallbacks());

    hid = new NimBLEHIDDevice(pServer);
    hid->setManufacturer("Azzar");
    hid->setPnp(0x02, 0xe502, 0xa111, 0x0210);
    hid->setHidInfo(0x00, 0x01);
    hid->setReportMap((uint8_t*)reportDescriptor, sizeof(reportDescriptor));
    inputMouse = hid->getInputReport(0);
    
    NimBLEAdvertising* pAdv = pServer->getAdvertising();
    pAdv->setAppearance(0x03C2); 
    pAdv->addServiceUUID(hid->getHidService()->getUUID());
    // Fast advertising for easy discovery
    pAdv->setMinInterval(32); // 20ms
    pAdv->setMaxInterval(64); // 40ms
    pAdv->start();

    // WAKE UP CONFIG
    esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_SW | 1ULL << PIN_CLK, ESP_GPIO_WAKEUP_GPIO_LOW);

    Serial.println("READY_3_0");
    lastActivityTime = millis();
}

void loop() {
    unsigned long now = millis();
    connected = (pServer->getConnectedCount() > 0);

    // 1. BLINK & LOG (Optimized for Battery)
    if (connected) {
        // Flash LED only when a mode was recently changed
        if (now - modeFlashStart < 1000) {
            int ms = (currentMode == MODE_VERTICAL) ? 200 : (currentMode == MODE_HORIZONTAL ? 100 : 50);
            if (now - lastBlinkTime >= ms) {
                digitalWrite(PIN_LED, ledState ? HIGH : LOW);
                ledState = !ledState;
                lastBlinkTime = now;
            }
        } else {
            digitalWrite(PIN_LED, HIGH); // Always OFF while connected and idle
        }
    } else {
        digitalWrite(PIN_LED, HIGH); 
        
        // Tiered Advertising logic
        if (!advertisingSlow && (now - lastActivityTime > 30000)) {
            Serial.println("ADV_SLOW");
            advertisingSlow = true;
            NimBLEDevice::getAdvertising()->stop();
            NimBLEDevice::getAdvertising()->setMinInterval(800);  // 500ms
            NimBLEDevice::getAdvertising()->setMaxInterval(1600); // 1s
            NimBLEDevice::getAdvertising()->start();
        }

        // Auto deep sleep if not connected for 5 minutes (standardized)
        if (now - lastActivityTime > DEEP_SLEEP_TIMEOUT) {
            Serial.println("SLEEP_NC");
            esp_deep_sleep_start();
        }
    }

    // 1.5 DEEP SLEEP CHECK (redundant but safe)
    if (now - lastActivityTime > DEEP_SLEEP_TIMEOUT) {
        Serial.println("SLEEP_IDLE");
        esp_deep_sleep_start();
    }

    // 2. MODE SWITCHING
    if (buttonPressed) {
        delay(50);
        if (digitalRead(PIN_SW) == LOW) {
            currentMode = (ScrollMode)((currentMode + 1) % 2); // Only 2 modes now
            Serial.printf("M:%d\n", currentMode);
            modeFlashStart = now; // Trigger LED flash sequence
        }
        while(digitalRead(PIN_SW) == LOW) delay(10);
        buttonPressed = false;
    }

    // 3. PREMIUM ACCELERATION & KINETIC ENGINE (Input)
    if (physicalPulses != 0) {
        int p = physicalPulses;
        physicalPulses = 0; // Process all buffered pulses
        
        lastDirection = (p > 0) ? 1 : -1;

        // Dynamic Acceleration Curve
        // Base: 1 click = 20 steps (1 line).
        float rawMultiplier = 1.0;
        
        if (pulseInterval < 50) {
            // Refined curve: smoother ramp, capped at 5x
            rawMultiplier = 1.0 + (40.0 / (float)max(10, (int)pulseInterval)) - 0.8;
            rawMultiplier = constrain(rawMultiplier, 1.0, 5.0);
        }

        // EMA Filter for smooth acceleration transitions
        smoothedMultiplier = (smoothedMultiplier * 0.6f) + (rawMultiplier * 0.4f);

        float addedSteps = (float)p * 20.0f * smoothedMultiplier;
        subStepBank += addedSteps;
        
        // Add to momentum (kinetic energy) if scrolling fast
        if (smoothedMultiplier > 1.5) {
            momentumBank += addedSteps * 0.2f; // Reduced to 20% of energy
            momentumBank = constrain(momentumBank, -150.0, 150.0); // Slightly lower cap
        }
    } else {
        // Decay EMA multiplier back to base when idle
        if (smoothedMultiplier > 1.01f) {
            smoothedMultiplier = (smoothedMultiplier - 1.0f) * 0.9f + 1.0f;
        } else {
            smoothedMultiplier = 1.0f;
        }

        // Apply Momentum Decay if idle
        if (abs(momentumBank) > 1.0) {
            subStepBank += momentumBank * (1.0 - momentumDecay);
            momentumBank *= momentumDecay;
        } else {
            momentumBank = 0;
        }
    }

    // 4. SUB-STEP BLEEDING (20 Threshold = 1 Scroll Line)
    if (connected && abs(subStepBank) >= 20.0) {
        // Proportional Output Delivery (Smoothing)
        // Instead of 1 line per loop, send multiple lines instantly if bank is saturated
        int lines = (int)(subStepBank / 20.0);
        int8_t toSend = constrain(lines, -5, 5); // Cap to 5 lines per BLE packet for OS smoothness
        subStepBank -= (toSend * 20.0);

        if (toSend != 0) {
            uint8_t m[5] = {0, 0, 0, 0, 0};
            if (currentMode == MODE_VERTICAL) m[3] = toSend;
            else m[4] = toSend;
            inputMouse->setValue(m, 5);
            inputMouse->notify();
        }
    } else if (!connected) {
        subStepBank = 0;
        physicalPulses = 0;
    }

    delay(5); // 200Hz high-res loop
}
