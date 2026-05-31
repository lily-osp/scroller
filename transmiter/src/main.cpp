#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>

// PIN MAPPING
const int PIN_CLK = 2; 
const int PIN_DT  = 3; 
const int PIN_SW  = 4; 
const int PIN_LED = 8; 

enum ScrollMode { MODE_VERTICAL, MODE_HORIZONTAL, MODE_RESOLUTION };
ScrollMode currentMode = MODE_VERTICAL;

// TUNED PULSE MULTIPLIER ENGINE
// Target: B:1 = 2 physical clicks for 1 line scroll.
// Logic: 1 Click adds (B * 10) sub-steps. 
// We send 1 line every 20 sub-steps.
// B:1 -> 1 click = 10 steps -> 2 clicks = 20 steps (1 line).
// B:2 -> 1 click = 20 steps -> 1 click = 20 steps (1 line).
int pulseMultiplier = 2; // Default B:2 (1:1 feel)
float subStepBank = 0;    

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

void IRAM_ATTR handleEncoder() {
    unsigned long now = millis();
    int clk = digitalRead(PIN_CLK);
    static int lastCLK = -1;
    if (clk != lastCLK) {
        pulseInterval = now - lastPulseTime;
        lastPulseTime = now;
        if (digitalRead(PIN_DT) != clk) physicalPulses++;
        else physicalPulses--;
        lastCLK = clk;
    }
}

volatile bool buttonPressed = false;
void IRAM_ATTR handleButton() { buttonPressed = true; }

class MyServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* s, NimBLEConnInfo& i) override { Serial.println("C"); }
    void onDisconnect(NimBLEServer* s, NimBLEConnInfo& i, int r) override { Serial.println("D"); NimBLEDevice::startAdvertising(); }
};

void setup() {
    setCpuFrequencyMhz(80);
    Serial.begin(115200);
    
    pinMode(PIN_CLK, INPUT_PULLUP);
    pinMode(PIN_DT, INPUT_PULLUP);
    pinMode(PIN_SW, INPUT_PULLUP);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, HIGH);

    attachInterrupt(digitalPinToInterrupt(PIN_CLK), handleEncoder, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_SW), handleButton, FALLING);

    NimBLEDevice::init("Scroller-Pro");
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
    pAdv->start();

    Serial.println("READY_2_1");
}

void loop() {
    unsigned long now = millis();
    connected = (pServer->getConnectedCount() > 0);

    // 1. BLINK & LOG
    if (connected) {
        int ms = (currentMode == MODE_VERTICAL) ? 1000 : (currentMode == MODE_HORIZONTAL ? 300 : 100);
        if (now - lastBlinkTime >= ms) {
            ledState = !ledState;
            digitalWrite(PIN_LED, ledState ? LOW : HIGH);
            lastBlinkTime = now;
        }
    } else {
        digitalWrite(PIN_LED, HIGH); 
    }

    // 2. MODE SWITCHING
    if (buttonPressed) {
        delay(50);
        if (digitalRead(PIN_SW) == LOW) {
            currentMode = (ScrollMode)((currentMode + 1) % 3);
            Serial.printf("M:%d\n", currentMode);
        }
        while(digitalRead(PIN_SW) == LOW) delay(10);
        buttonPressed = false;
    }

    // 3. TUNED PULSE MULTIPLIER (Input)
    if (physicalPulses != 0) {
        int p = physicalPulses;
        physicalPulses = 0; // Process all buffered pulses

        if (currentMode == MODE_RESOLUTION) {
            pulseMultiplier = constrain(pulseMultiplier + p, 1, 50);
            Serial.printf("B:%d\n", pulseMultiplier);
        } else {
            // Velocity Bonus: Rotate fast = more sub-steps per click
            float velocityBonus = 1.0;
            if (pulseInterval < 12) velocityBonus = 3.5;
            else if (pulseInterval < 25) velocityBonus = 2.0;
            else if (pulseInterval < 45) velocityBonus = 1.3;

            // Add tuned virtual steps
            subStepBank += (p * (float)pulseMultiplier * 10.0f * velocityBonus);
        }
    }

    // 4. SUB-STEP BLEEDING (20 Threshold)
    if (connected && abs(subStepBank) >= 1.0) {
        int8_t toSend = 0;
        
        // Threshold: 20 sub-steps = 1 line.
        if (subStepBank >= 20.0) {
            toSend = 1;
            subStepBank -= 20.0;
        } else if (subStepBank <= -20.0) {
            toSend = -1;
            subStepBank += 20.0;
        }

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
