#define BLYNK_TEMPLATE_ID "YOUR_TEMPLATE_ID"   //Replace this 
#define BLYNK_TEMPLATE_NAME "MOTO SECURE"  
#define BLYNK_AUTH_TOKEN "YOUR_AUTH_TOKEN"    //Replace this    --Keep these three lines first or cry later.

#include <Adafruit_Fingerprint.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_ADXL345_U.h>
#include <WiFi.h>
#include <BlynkSimpleEsp32.h>

// **Define ESP32 Pins**
#define BUZZER_PIN 18  // Buzzer
#define RELAY_PIN  5   // Relay
#define FINGER_RX  16  // R307 Fingerprint RX
#define FINGER_TX  17  // R307 Fingerprint TX

// **Blynk Credentials**
char auth[] = BLYNK_AUTH_TOKEN;
char ssid[] = "SSID";           //Replace this     
char pass[] = "Password";       //Replace this

HardwareSerial mySerial(2);
Adafruit_Fingerprint finger = Adafruit_Fingerprint(&mySerial);
Adafruit_ADXL345_Unified accel = Adafruit_ADXL345_Unified(123);

bool bikeUnlocked = false;
bool alarmOn = false;
int movementCounter = 0;
bool wifiConnected = false;
unsigned long lastWiFiCheck = 0;
unsigned long unlockEndTime = 0;
unsigned long unlockDuration = 0;

void setup() {
    Serial.begin(115200);
    
    WiFi.begin(ssid, pass);
    Blynk.config(auth);
    checkWiFi();
    
    mySerial.begin(57600, SERIAL_8N1, FINGER_RX, FINGER_TX);
    finger.begin(57600);
    if (finger.verifyPassword()) {
        Serial.println("✅ Fingerprint sensor ready!");
    } else {
        Serial.println("❌ Fingerprint sensor not found!");
    }

    if (!accel.begin()) {
        Serial.println("❌ ADXL345 not detected!");
    } else {
        Serial.println("✅ ADXL345 sensor ready!");
    }
    accel.setRange(ADXL345_RANGE_16_G);

    pinMode(RELAY_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, HIGH);
    digitalWrite(BUZZER_PIN, LOW);
}

void loop() {
    if (millis() - lastWiFiCheck > 10000) { // Check WiFi every 10 seconds
        lastWiFiCheck = millis();
        checkWiFi();
    }
    if (WiFi.status() == WL_CONNECTED) {
        Blynk.run();
    }
    checkFingerprint();
    detectMovement();
    checkUnlockTimer();
}

void checkWiFi() {
    if (WiFi.status() == WL_CONNECTED) {
        if (!wifiConnected) {
            Serial.println("✅ WiFi Connected!");
            Blynk.connect();
            wifiConnected = true;
        }
    } else {
        wifiConnected = false;
        WiFi.begin(ssid, pass);
    }
}

void checkFingerprint() {
    if (finger.getImage() == FINGERPRINT_OK) {
        Serial.println("📸 Finger detected! Processing...");
        if (finger.image2Tz() == FINGERPRINT_OK && finger.fingerFastSearch() == FINGERPRINT_OK) {
            Serial.println("✅ Fingerprint Matched!");
            Serial.print("Fingerprint ID: "); Serial.println(finger.fingerID);
            Blynk.virtualWrite(V0, "Rider: ID " + String(finger.fingerID));
            toggleLock();
        } else {
            Serial.println("❌ Unauthorized Access! Triggering alert...");
            errorSound();
        }
        delay(2000);
    }
}

void detectMovement() {
    static float lastX = 0, lastY = 0, lastZ = 0;
    if (!bikeUnlocked) {
        sensors_event_t event;
        accel.getEvent(&event);

        float deltaX = abs(event.acceleration.x - lastX);
        float deltaY = abs(event.acceleration.y - lastY);
        float movement = deltaX + deltaY;

        lastX = event.acceleration.x;
        lastY = event.acceleration.y;
        lastZ = event.acceleration.z;

        if (movement > 2) {
            movementCounter++;
            Serial.println("⚠️ Sudden Movement Detected! Count: " + String(movementCounter));
        } else {
            movementCounter = max(0, movementCounter - 1);
        }

        if (movementCounter >= 5) {
            Serial.println("🚨 Theft Alert! Triggering Alarm!");
            theftAlarm();
            movementCounter = 0;
        }
        delay(100);
    }
}

void toggleLock() {
    if (!bikeUnlocked) {
        successSound();
        digitalWrite(RELAY_PIN, LOW);
        bikeUnlocked = true;
        Serial.println("🔓 Bike Unlocked!");
        Blynk.virtualWrite(V1, "🔓 Unlocked");
    } else {
        lockSound();
        digitalWrite(RELAY_PIN, HIGH);
        bikeUnlocked = false;
        Serial.println("🔒 Bike Locked!");
        Blynk.virtualWrite(V0, "NO RIDER!");
        Blynk.virtualWrite(V1, "🔒 Locked");
    }
}
BLYNK_WRITE(V2) {
    int state = param.asInt();
    if (state == 1) {
        digitalWrite(RELAY_PIN, LOW);
        bikeUnlocked = true;
        Serial.println("🔓 Bike Unlocked via Blynk (Manual Mode)");
        Blynk.virtualWrite(V0, "Manual Mode");
        Blynk.virtualWrite(V1, "🔓 Unlocked");
        unlockDuration = 0; // Ensure auto-lock timer doesn't interfere
    } else {
        digitalWrite(RELAY_PIN, HIGH);
        bikeUnlocked = false;
        Serial.println("🔒 Bike Locked via Blynk");
        Blynk.virtualWrite(V0, "NO RIDER!");
        Blynk.virtualWrite(V1, "🔒 Locked");
        unlockDuration = 0; // Ensure it doesn't auto-lock again
    }
}

BLYNK_WRITE(V5) {
    int minutes = param.asInt();
    if (minutes > 0) { // Only set timer when slider is used
        unlockDuration = minutes * 60000; // Convert minutes to milliseconds
        unlockEndTime = millis() + unlockDuration;
        toggleLock();
    }
}
void checkUnlockTimer() {
    if (unlockDuration > 0 && bikeUnlocked && millis() >= unlockEndTime) {
        toggleLock();  // Auto-lock when time expires
        unlockDuration = 0;  // Reset timer after locking
    }

    if (bikeUnlocked && unlockDuration > 0) {
        int remainingTime = (unlockEndTime - millis()) / 60000;  // Convert ms to min
        Blynk.virtualWrite(V6, remainingTime);  // Send remaining time to gauge
    } else {
        Blynk.virtualWrite(V6, 0);  // Show 0 when locked or manually unlocked
    }
}




bool adxlEnabled = true;  // Default to enabled

BLYNK_WRITE(V3) {
    int state = param.asInt();
    if (wifiConnected) {
        adxlEnabled = (state == 1);  // Enable or disable based on Blynk
    } else {
        adxlEnabled = true;  // If no WiFi, force enable
    }
    Serial.println(adxlEnabled ? "✅ Anti-theft System on" : "❌  Anti-theft System off");
}

BLYNK_WRITE(V4) {
    int state = param.asInt();
    if (state == 1) {
        alarmOn = true;
        digitalWrite(BUZZER_PIN, HIGH);
        delay(100);
        digitalWrite(BUZZER_PIN, LOW);
        delay(50);
        Serial.println("🚨 Alarm Activated via Blynk");
    } else {
        alarmOn = false;
        digitalWrite(BUZZER_PIN, LOW);
        Serial.println("🔕 Alarm Deactivated via Blynk");
    }
}

// **🔊 Sounds**
void successSound() {  
    for (int i = 0; i < 2; i++) {  
        digitalWrite(BUZZER_PIN, HIGH);
        delay(100);
        digitalWrite(BUZZER_PIN, LOW);
        delay(50);
    }
}

void errorSound() {  
    for (int i = 0; i < 5; i++) {
        digitalWrite(BUZZER_PIN, HIGH);
        delay(500);
        digitalWrite(BUZZER_PIN, LOW);
        delay(500);
    }
}

void lockSound() {  
    for (int i = 0; i < 3; i++) {  
        digitalWrite(BUZZER_PIN, HIGH);
        delay(100);
        digitalWrite(BUZZER_PIN, LOW);
        delay(50);
    }
}

// **🚨 Theft Alarm**
void theftAlarm() {  
    for (int i = 0; i < 10; i++) {  
        digitalWrite(BUZZER_PIN, HIGH);
        delay(200);
        digitalWrite(BUZZER_PIN, LOW);
        delay(200);
    }
  }
  
