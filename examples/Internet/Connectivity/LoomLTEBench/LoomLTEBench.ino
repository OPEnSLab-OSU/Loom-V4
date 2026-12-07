#include <Loom_Manager.h>
#include <Hardware/Loom_Hypnos/Loom_Hypnos.h>
#include <Internet/Connectivity/Loom_LTE/Loom_LTE.h>
#include <Internet/Logging/Loom_MongoDB/Loom_MongoDB.h>

#if __has_include("arduino_secrets.h")
#include "arduino_secrets.h"
#else
#include "bench_settings.h"
#endif
#if __has_include("bench_build.h")
#include "bench_build.h"
#else
#define LOOM_BENCH_BUILD "4.8 IDE example"
#endif

#if !defined(LOOM_MQTT_PUBLISH_TEST_HOOKS)
#error "LoomLTEBench requires the Loom 4.8 LTE-stability library with the bench support patch. See the example README."
#endif

Manager manager("LTEBench", 1);
Loom_Hypnos hypnos(manager, HYPNOS_VERSION::V3_3, TIME_ZONE::PST, false);
Loom_BatchSD batch(hypnos, 1);
TinyGsm fixtureModem(SerialAT);

class BenchLTE : public Loom_LTE {
public:
  using Loom_LTE::Loom_LTE;

  void simulatePacketLoss(const NetworkDiagnostics& healthy) {
    fault = healthy;
    fault.connected = false;
    simulateLoss = true;
  }

  void clearPacketLoss() { simulateLoss = false; }

  NetworkDiagnostics getDiagnostics() override {
    return simulateLoss ? fault : Loom_LTE::getDiagnostics();
  }

  bool reconnect() override {
    if (simulateLoss) {
      Serial.println(F("BENCH LTE RECOVERY FAILED"));
      return false;
    }
    return Loom_LTE::reconnect();
  }

  void power_down() override {
    if (simulateLoss) {
      Serial.println(F("BENCH LTE POWER-DOWN REQUESTED"));
    } else {
      Loom_LTE::power_down();
    }
  }

private:
  bool simulateLoss = false;
  NetworkDiagnostics fault;
};

BenchLTE lte(manager, LTE_APN, LTE_USER, LTE_PASSWORD, LTE_POWER_PIN, LTE_BOARD);

class BenchMongoDB : public Loom_MongoDB {
public:
  using Loom_MongoDB::Loom_MongoDB;
  using MQTTComponent::connectToBroker;

  void resetSession(int brokerPort) {
    disconnectFromBroker();
    port = brokerPort;
  }

protected:
  bool allowPublishAttempt() override;
  void onPublishSendStart() override;
  void onPublishSendEnd(bool sent) override;
};

BenchMongoDB mqtt(manager, lte, MQTT_HOST, MQTT_PORT, "loom-bench", MQTT_USER, MQTT_PASSWORD);

unsigned int publishAttempts = 0;
unsigned int forcedFailures = 0;
bool initialized = false;
bool brownoutArmed = false;

bool BenchMongoDB::allowPublishAttempt() {
  bool forceFailure = ++publishAttempts <= forcedFailures;
  Serial.print(F("BENCH ATTEMPT "));
  Serial.print(publishAttempts);
  Serial.print(' ');
  Serial.println(forceFailure);
  return !forceFailure;
}

// Bracket the actual MQTT endMessage call for the supply/scope trigger.
void BenchMongoDB::onPublishSendStart() {
  Serial.println(F("BENCH WIRE"));
  Serial.flush();
  if (brownoutArmed) {
    digitalWrite(BROWNOUT_TRIGGER_PIN, HIGH);
  }
}

void BenchMongoDB::onPublishSendEnd(bool sent) {
  if (brownoutArmed) {
    digitalWrite(BROWNOUT_TRIGGER_PIN, LOW);
    brownoutArmed = false;
  }
  if (sent) {
    Serial.println(F("BENCH ACK"));
  }
}

NetworkComponent::NetworkDiagnostics reportHealth(const char* phase) {
  auto health = lte.getDiagnostics();
  Serial.print(F("BENCH HEALTH "));
  Serial.print(phase);
  Serial.print(' ');
  Serial.print(health.modemResponsive);
  Serial.print(' ');
  Serial.print(health.registered);
  Serial.print(' ');
  Serial.println(health.connected);
  return health;
}

bool online(const NetworkComponent::NetworkDiagnostics& health) {
  return health.modemResponsive && health.registered && health.connected;
}

bool runCase(const char* command, unsigned int failures) {
  if (strcmp(command, "init") == 0) {
    if (strcmp(LTE_APN, "YOUR_APN") == 0 || strcmp(MQTT_HOST, "broker.example.invalid") == 0) {
      Serial.println(F("BENCH ERROR configure-arduino-secrets"));
      return false;
    }
    if (!initialized) {
      hypnos.enable();
      manager.initialize();
      initialized = true;
    } else {
      if (!online(lte.getDiagnostics())) {
        lte.initialize();
      }
      if (online(lte.getDiagnostics())) {
        // Re-arm modules for a new case after a previous one powered LTE down.
        lte.moduleInitialized = true;
        mqtt.moduleInitialized = true;
      }
    }
    return online(reportHealth("after"));
  }
  if (!initialized) {
    Serial.println(F("BENCH ERROR run-init-first"));
    return false;
  }
  if (strcmp(command, "status") == 0) {
    return online(reportHealth("after"));
  }

  publishAttempts = 0;
  forcedFailures = failures;
  lte.resetRetries();
  manager.package();
  manager.addData("Bench", "sample", millis());

  if (strcmp(command, "registration") == 0) {
    unsigned long started = millis();
    auto loss = reportHealth("fault");
    while (loss.modemResponsive && loss.registered && millis() - started < 90000UL) {
      delay(1000);
      loss = reportHealth("fault");
    }
    if (!loss.modemResponsive || loss.registered) {
      return false;
    }
    // Start recovery through the normal publish path with RF still attenuated.
    bool published = mqtt.publish();
    return online(reportHealth("after")) && published;
  }

  if (strcmp(command, "packet-fixture") == 0) {
    auto loss = reportHealth("fault");
    if (!loss.modemResponsive || !loss.registered || loss.connected) {
      return false;
    }
    bool published = mqtt.publish();
    return online(reportHealth("after")) && published;
  }

  auto before = reportHealth("before");
  if (!online(before)) {
    return false;
  }
  if (strcmp(command, "packet") == 0) {
    // Drop PDP context 1 while leaving carrier registration enabled.
    fixtureModem.sendAT("+CGACT=0,1");
    bool disconnected = fixtureModem.waitResponse(40000L) == 1;
    auto loss = reportHealth("fault");
    if (!disconnected || !loss.modemResponsive || !loss.registered || loss.connected) {
      return false;
    }
    bool published = mqtt.publish();
    return online(reportHealth("after")) && published;
  }

  if (strcmp(command, "broker-lte-exhaust") == 0) {
    mqtt.resetSession(MQTT_PORT);
    lte.simulatePacketLoss(before);
    reportHealth("fault");
    bool result = mqtt.connectToBroker();
    Serial.print(F("BENCH MODULES "));
    Serial.print(lte.moduleInitialized);
    Serial.print(' ');
    Serial.println(mqtt.moduleInitialized);
    lte.clearPacketLoss();
    lte.moduleInitialized = true;
    mqtt.moduleInitialized = true;
    lte.resetRetries();
    reportHealth("after");
    return result;
  }

  if (strcmp(command, "broker") == 0) {
    mqtt.resetSession(MQTT_REJECT_PORT);
    mqtt.setMaxRetries(11);
    bool result = mqtt.connectToBroker();
    mqtt.resetSession(MQTT_PORT);
    mqtt.setMaxRetries(4);
    reportHealth("after");
    return result;
  }

  mqtt.resetSession(MQTT_PORT);
  if (strcmp(command, "metadata") == 0) {
    char metadata[] = "{\"type\":\"metadata\",\"bench\":true}";
    return mqtt.publishMetadata(metadata);
  }

  if (strcmp(command, "batch") == 0) {
    hypnos.logToSD();
    if (!batch.shouldPublish()) {
      Serial.println(F("BENCH ERROR batch-not-ready"));
      return false;
    }
    return mqtt.publish(batch);
  }
  if (strcmp(command, "single") == 0) {
    return mqtt.publish();
  }
  if (strcmp(command, "brownout") == 0) {
    brownoutArmed = true;
    bool published = mqtt.publish();
    brownoutArmed = false;
    auto health = reportHealth("fault");
    bool recovered = online(health) || lte.reconnect();
    bool healthy = online(reportHealth("after"));
    mqtt.resetSession(MQTT_PORT);
    forcedFailures = 0;
    publishAttempts = 0;
    bool probe = healthy && mqtt.publish();
    Serial.print(F("BENCH BROWNOUT original="));
    Serial.print(published);
    Serial.print(F(" probe="));
    Serial.println(probe);
    return recovered && probe;
  }
  return false;
}

void setup() {
  manager.beginSerial();
  pinMode(BROWNOUT_TRIGGER_PIN, OUTPUT);
  digitalWrite(BROWNOUT_TRIGGER_PIN, LOW);
  hypnos.setLogName("LTEBench");
  Serial.setTimeout(250);
  Serial.print(F("BENCH BOOT reset="));
  Serial.println(PM->RCAUSE.reg, HEX);
}

void loop() {
  if (!Serial.available()) {
    return;
  }
  char line[40];
  size_t length = Serial.readBytesUntil('\n', line, sizeof(line) - 1);
  line[length] = '\0';
  if (length && line[length - 1] == '\r') {
    line[length - 1] = '\0';
  }
  if (strcmp(line, "ping") == 0) {
    Serial.println(F("BENCH PONG 2 " LOOM_BENCH_BUILD));
    return;
  }

  const char* commands[] = {"init", "status", "registration", "packet", "packet-fixture",
                            "broker", "broker-lte-exhaust", "metadata", "single", "batch", "brownout"};
  char* count = strchr(line, ' ');
  unsigned int failures = 0;
  if (count) {
    *count++ = '\0';
    char* end;
    unsigned long requested = strtoul(count, &end, 10);
    if (end == count || *end || requested > 11) {
      Serial.println(F("BENCH ERROR bad-failure-count"));
      return;
    }
    failures = requested;
  }
  for (const char* command : commands) {
    if (strcmp(line, command) == 0) {
      Serial.print(F("BENCH BEGIN "));
      Serial.println(command);
      bool result = runCase(command, failures);
      Serial.print(F("BENCH DONE "));
      Serial.print(command);
      Serial.print(' ');
      Serial.println(result);
      return;
    }
  }
  Serial.println(F("BENCH ERROR unknown-command"));
}
