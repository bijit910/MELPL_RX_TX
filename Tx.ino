#include <SPI.h>
#include <LoRa.h>
#include <Preferences.h>

// LoRa pins
#define SS      5
#define RST     14
#define DIO0    26

// LED pins (Common Anode: ON=LOW, OFF=HIGH)
#define RED_LED    2
#define GREEN_LED  15
#define LED_ON   LOW
#define LED_OFF  HIGH

// ACK timeout and retry settings (SF12 + 31.25kHz takes ~4s air time)
#define ACK_TIMEOUT_MS  10000  // 15 seconds: ACK can be slow when relay triggers
#define MAX_RETRIES     3

Preferences preferences;
unsigned long packetID = 0;
bool sendABNext = true;

// State tracking for ACK waiting
String lastSentCommand = "";
unsigned long lastSentTime = 0;
int retryCount = 0;
bool waitingForACK = false;

void sendCommand();
void handleACK(const String &state);
void updateLED(const String &state);

void setup() {
  Serial.begin(115200);

  pinMode(RED_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  digitalWrite(RED_LED, LED_OFF);
  digitalWrite(GREEN_LED, LED_OFF);

  preferences.begin("tx_mem", false);
  packetID = preferences.getULong("p_id", 0);
  sendABNext = preferences.getBool("ab_next", true);

  LoRa.setPins(SS, RST, DIO0);
  if (!LoRa.begin(433E6)) {
    Serial.println("LoRa Init Failed!");
    while (1);
  }

  LoRa.setTxPower(20);          // Maximum TX power
  LoRa.setSpreadingFactor(12);  // Maximum spreading factor (longest range, slowest rate)
  LoRa.setSignalBandwidth(31.25E3);  // Minimum bandwidth (longest range)
  LoRa.setCodingRate4(8);       // Maximum error correction (4/8 = 50% overhead)
  LoRa.enableCrc();
  LoRa.setSyncWord(0xF3);
  LoRa.enableLowDataRateOptimize();  // Required for SF12 + low bandwidth

  Serial.println("TX Ready. Sending initial command...");
  delay(200);
  sendCommand();
}

void loop() {
  // Check for ACK timeout and retry
  if (waitingForACK && (millis() - lastSentTime >= ACK_TIMEOUT_MS)) {
    retryCount++;
    if (retryCount < MAX_RETRIES) {
      Serial.print("ACK timeout. Retry ");
      Serial.print(retryCount);
      Serial.println("...");

      // Resend same packet without incrementing ID
      LoRa.beginPacket();
      LoRa.print(lastSentCommand);
      LoRa.endPacket();

      delay(100);  // Half-duplex: wait for RX to switch to TX mode

      LoRa.receive();
      lastSentTime = millis();
    } else {
      Serial.println("Max retries exceeded. Packet ID: " + String(packetID));
      waitingForACK = false;
      // Give up on this command, move to next
      delay(500);
      sendCommand();
    }
  }

  // Listen for ACK
  int packetSize = LoRa.parsePacket();
  if (packetSize && waitingForACK) {
    String received = "";
    while (LoRa.available()) {
      received += (char)LoRa.read();
    }
    received.trim();

    Serial.print("ACK Received: ");
    Serial.println(received);

    handleACK(received);
  }
}

void handleACK(const String &state) {
  if (state == "ON" || state == "OFF") {
    updateLED(state);

    // ACK successful - toggle for next command
    sendABNext = !sendABNext;
    preferences.putBool("ab_next", sendABNext);

    waitingForACK = false;
    retryCount = 0;

    Serial.println("ACK confirmed. Next command will be: " + String(sendABNext ? "AB" : "BA"));
  }
}

void updateLED(const String &state) {
  digitalWrite(RED_LED, LED_OFF);
  digitalWrite(GREEN_LED, LED_OFF);

  if (state == "ON") {
    digitalWrite(RED_LED, LED_ON);
    Serial.println("Relay is ON -> RED LED");
  } else {
    digitalWrite(GREEN_LED, LED_ON);
    Serial.println("Relay is OFF -> GREEN LED");
  }
}

void sendCommand() {
  packetID++;

  String commandPayload = sendABNext ? "AB" : "BA";
  lastSentCommand = commandPayload + "|" + String(packetID);

  preferences.putULong("p_id", packetID);

  Serial.print("Sending: ");
  Serial.print(lastSentCommand);
  Serial.println(" (Waiting for ACK...)");

  LoRa.beginPacket();
  LoRa.print(lastSentCommand);
  LoRa.endPacket();

  delay(100);  // Half-duplex: wait for RX to switch to TX mode

  LoRa.receive();

  waitingForACK = true;
  lastSentTime = millis();
  retryCount = 0;
}