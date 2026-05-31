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

// PRECISION CONSTANTS
int baseResolution = 10; // Default 10 = 1:1 feel. 1 = 1/10th speed.
float currentVelocity = 0;
float accumulator = 0;
float friction = 0.92;   // Higher = longer glide. 0.90-0.95 is sweet spot.

volatile int rawPulseCount = 0;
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
    int clk = digitalRead(PIN_CLK);
    static int lastCLK = -1;
    if (clk != lastCLK) {
        if (digitalRead(PIN_DT) != clk) rawPulseCount++;
        else rawPulseCount--;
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

    Serial.println("PRECISION_READY");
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

    // 3. MOMENTUM ENGINE
    if (rawPulseCount != 0) {
        int p = rawPulseCount;
        rawPulseCount = 0;

        if (currentMode == MODE_RESOLUTION) {
            baseResolution = constrain(baseResolution + p, 1, 30);
            Serial.printf("B:%d\n", baseResolution);
        } else {
            // Apply "Force" to velocity
            // Every click adds 0.1 to 1.0 units (controlled by baseResolution)
            currentVelocity += (p * (baseResolution / 10.0f));
        }
    }

    // 4. PRECISION BLEED
    if (connected) {
        accumulator += currentVelocity;
        currentVelocity *= friction; // Apply friction every loop

        if (abs(accumulator) >= 1.0) {
            int8_t toSend = (accumulator > 0) ? 1 : -1;
            accumulator -= toSend;
            
            uint8_t m[5] = {0, 0, 0, 0, 0};
            if (currentMode == MODE_VERTICAL) m[3] = toSend;
            else m[4] = toSend;
            inputMouse->setValue(m, 5);
            inputMouse->notify();
        }
    } else {
        currentVelocity = 0;
        accumulator = 0;
    }

    delay(5); // 200Hz for buttery smooth response
}
