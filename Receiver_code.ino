#include <SPI.h>
#include <LoRa.h>

// LoRa pins
#define SS      5
#define RST     14
#define DIO0    26

// Relay 1 (acts as NO): ON when relay state = ON
#define RELAY_PIN   33
#define RELAY_ON    LOW
#define RELAY_OFF   HIGH

// Relay 2 (acts as NC): always the opposite of relay 1
#define RELAY2_PIN  32
#define RELAY2_ON   LOW      // change to HIGH if your SSR is active-HIGH
#define RELAY2_OFF  HIGH     // change to LOW if your SSR is active-HIGH

const unsigned long SWITCH_DEADTIME_MS = 20;  // gap so both SSRs are never on together

// GPIO27: Hardware override (HIGH = force BA/OFF state)
#define SIGNAL_PIN 27

// Global state
String lastPacketID = "";
String pendingACKState = "";  // State waiting to be ACKed
unsigned long packetReceivedAt = 0;
bool pendingACK = false;
bool isRelayOn = false;
bool gpio27_active = false;
bool gpio27_was_active = false;

const unsigned long ACK_DELAY_MS = 500;  // delay to avoid half-duplex conflicts
const unsigned long RX_TIMEOUT_MS = 30000;  // 30 seconds - if no packet, reset LoRa

unsigned long lastPacketTime = 0;

void applyRelayState(bool on);
void sendACK(const String &state);
void checkSignalPin();
void loraReset();

void checkSignalPin() {
  bool gpio27_high = (digitalRead(SIGNAL_PIN) == HIGH);

  if (gpio27_high && !gpio27_was_active) {
    gpio27_active = true;
    applyRelayState(false);
    Serial.println("[GPIO27] Activated - Relay OFF");
  }
  else if (!gpio27_high && gpio27_was_active) {
    gpio27_active = false;
    Serial.println("[GPIO27] Deactivated");
  }

  gpio27_was_active = gpio27_high;
}

void applyRelayState(bool on) {
  isRelayOn = on;

  if (on) {
    digitalWrite(RELAY2_PIN, RELAY2_OFF);   // turn NC side off first
    delay(SWITCH_DEADTIME_MS);
    digitalWrite(RELAY_PIN, RELAY_ON);      // then turn NO side on
  } else {
    digitalWrite(RELAY_PIN, RELAY_OFF);     // turn NO side off first
    delay(SWITCH_DEADTIME_MS);
    digitalWrite(RELAY2_PIN, RELAY2_ON);    // then turn NC side on
  }

  Serial.print("[Relay] State: ");
  Serial.println(on ? "ON (R1 on, R2 off)" : "OFF (R1 off, R2 on)");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n[RX] Starting...");

  // Set safe levels BEFORE making pins outputs to avoid a boot glitch
  digitalWrite(RELAY_PIN, RELAY_OFF);
  digitalWrite(RELAY2_PIN, RELAY2_ON);
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(RELAY2_PIN, OUTPUT);
  applyRelayState(false);

  pinMode(SIGNAL_PIN, INPUT_PULLDOWN);

  LoRa.setPins(SS, RST, DIO0);
  if (!LoRa.begin(433E6)) {
    Serial.println("[ERROR] LoRa Init Failed!");
    while (1) {
      delay(100);
    }
  }

  Serial.println("[LoRa] Initialized");

  LoRa.setTxPower(20);
  LoRa.setSpreadingFactor(12);
  LoRa.setSignalBandwidth(31.25E3);
  LoRa.setCodingRate4(8);
  LoRa.enableCrc();
  LoRa.setSyncWord(0xF3);
  LoRa.enableLowDataRateOptimize();

  Serial.println("[LoRa] Config complete");
  LoRa.receive();
  Serial.println("[RX] Listening...");
}

void loop() {
  checkSignalPin();

  // Recovery: reset LoRa if stuck (no packets for 30 seconds)
  if (millis() - lastPacketTime > RX_TIMEOUT_MS) {
    Serial.println("\n[WATCHDOG] No packets for 30s - resetting LoRa");
    loraReset();
    lastPacketTime = millis();
    return;
  }

  // Check if pending ACK should be sent (after ACK_DELAY_MS)
  if (pendingACK && (millis() - packetReceivedAt >= ACK_DELAY_MS)) {
    Serial.println("\n[ACK_TIMER] Delay elapsed - sending ACK");
    sendACK(pendingACKState);
    pendingACK = false;
    Serial.println("[ACK_TIMER] ACK sent successfully\n");
    return;
  }

  int packetSize = LoRa.parsePacket();
  if (!packetSize) return;

  lastPacketTime = millis();

  Serial.print("[parsePacket] Size: ");
  Serial.println(packetSize);

  String received = "";
  while (LoRa.available()) {
    received += (char)LoRa.read();
  }
  received.trim();

  Serial.print("RX: ");
  Serial.println(received);

  int sepIdx = received.indexOf('|');
  if (sepIdx < 0) {
    Serial.println("[ERROR] Invalid format");
    return;
  }

  String command = received.substring(0, sepIdx);
  String packetID = received.substring(sepIdx + 1);

  Serial.print("[CMD] ");
  Serial.print(command);
  Serial.print(" | ID: ");
  Serial.println(packetID);

  // If GPIO27 is active, ignore command and send BA immediately
  if (gpio27_active) {
    Serial.println("[GPIO27 ACTIVE] Sending BA response immediately");
    if (packetID != lastPacketID) {
      lastPacketID = packetID;
      pendingACK = false;
    }
    sendACK("OFF");
    return;
  }

  // Deduplication: same packet ID - queue re-ACK after delay
  if (packetID == lastPacketID) {
    Serial.println("[DUPLICATE] Queuing re-ACK after delay");
    pendingACKState = isRelayOn ? "ON" : "OFF";
    packetReceivedAt = millis();
    pendingACK = true;
    return;
  }

  lastPacketID = packetID;

  // New command - execute and queue ACK
  if (command == "AB") {
    applyRelayState(true);
    pendingACKState = "ON";
  }
  else if (command == "BA") {
    applyRelayState(false);
    pendingACKState = "OFF";
  }
  else {
    Serial.print("[ERROR] Unknown command: ");
    Serial.println(command);
    return;
  }

  Serial.print("[ACK_QUEUED] Will send ACK '");
  Serial.print(pendingACKState);
  Serial.println("' after delay");

  packetReceivedAt = millis();
  pendingACK = true;
}

void sendACK(const String &state) {
  Serial.print("[ACK] Sending: ");
  Serial.println(state);

  delay(50);  // Half-duplex: wait for TX to finish and switch off

  LoRa.idle();
  Serial.println("[LoRa] Idle");

  LoRa.beginPacket();
  Serial.println("[LoRa] Packet begin");

  LoRa.print(state);
  Serial.println("[LoRa] Data written");

  int result = LoRa.endPacket();
  Serial.print("[LoRa] endPacket result: ");
  Serial.println(result);

  delay(100);  // Half-duplex: wait for TX to enter RX mode before we go back

  LoRa.receive();
  Serial.println("[LoRa] Back to RX");
}

void loraReset() {
  Serial.println("[RESET] Shutting down LoRa...");
  LoRa.end();
  delay(500);

  Serial.println("[RESET] Re-initializing LoRa...");
  LoRa.setPins(SS, RST, DIO0);
  if (!LoRa.begin(433E6)) {
    Serial.println("[ERROR] LoRa re-init failed!");
    return;
  }

  LoRa.setTxPower(20);
  LoRa.setSpreadingFactor(12);
  LoRa.setSignalBandwidth(31.25E3);
  LoRa.setCodingRate4(8);
  LoRa.enableCrc();
  LoRa.setSyncWord(0xF3);
  LoRa.enableLowDataRateOptimize();

  LoRa.receive();
  Serial.println("[RESET] LoRa recovered and listening");
}
