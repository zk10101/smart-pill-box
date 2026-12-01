#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <stdio.h>
#include <string.h>

#if __has_include("local_config.h")
#include "local_config.h"
#else
#include "local_config.example.h"
#endif

// ESP-01S UART0 TXD/RXD connects to H1 USART2 on the STM32 board.
// UART0 is dedicated to binary frames; never print debug text on Serial.
static const uint32_t BAUD = 115200UL;
static const uint32_t PING_MS = 3000UL;
static const uint32_t NET_REPORT_MS = 3000UL;
static const uint32_t STATUS_QUERY_MS = 10000UL;
static const uint32_t LINK_TIMEOUT_MS = 8000UL;
static const uint32_t WIFI_RETRY_MS = 10000UL;
static const uint32_t MQTT_RETRY_MS = 5000UL;
static const uint32_t PUBLISH_MS = 10000UL;
static const uint32_t COMMAND_TIMEOUT_MS = 3000UL;

static const uint8_t CMD_GET_STATUS = 0x02;
static const uint8_t CMD_LINK_PING = 0x03;
static const uint8_t CMD_STOP = 0x11;
static const uint8_t CMD_MOVE_SLOT = 0x17;
static const uint8_t CMD_SYNC_SLOT = 0x18;
static const uint8_t CMD_NET_STATUS = 0x19;
static const uint8_t CMD_ACK = 0x80;
static const uint8_t CMD_STATUS = 0x82;
static const uint8_t CMD_EVENT = 0x85;
static const uint8_t CMD_LINK_PONG = 0x86;

WiFiClient transport;
PubSubClient mqtt(transport);
char postTopic[160];
char resultPrefix[170];
char requestPrefix[170];
char responsePrefix[170];
uint32_t lastWifiAttempt;
uint32_t lastMqttAttempt;
uint32_t lastPing;
uint32_t lastNetReport;
uint32_t lastStatusQuery;
uint32_t lastPublish;
uint32_t lastPong;
uint32_t lastAccepted;
uint32_t stmUptime;
uint32_t messageId = 1;
uint32_t postedId;
uint8_t nonce;
uint8_t pendingNonce;
uint8_t stmOverflow;
uint8_t stmState = 255;
uint8_t stmError = 255;
uint8_t currentSlot;
uint8_t targetSlot;
bool slotValid;
bool pongSeen;
bool statusSeen;
bool statusDirty = true;
bool cloudAccepted;
bool previousLink;
char pendingCommand[60];
uint8_t pendingFrameCommand;
uint32_t pendingSince;

struct RxParser {
  uint8_t state;
  uint8_t command;
  uint8_t length;
  uint8_t index;
  uint8_t sum;
  uint8_t data[128];
  uint32_t lastByte;
} rx = {};

bool linkOnline() {
  return pongSeen && (uint32_t)(millis() - lastPong) < LINK_TIMEOUT_MS;
}

bool wifiConfigured() {
  return PILL_WIFI_SSID[0] != '\0';
}

bool mqttConfigured() {
  return wifiConfigured() && PILL_PRODUCT_ID[0] &&
         PILL_DEVICE_NAME[0] && PILL_DEVICE_TOKEN[0];
}

void sendFrame(uint8_t command, const uint8_t *data, uint8_t length) {
  uint8_t sum = (uint8_t)(command + length);
  Serial.write((uint8_t)0xAA);
  Serial.write((uint8_t)0x55);
  Serial.write(command);
  Serial.write(length);
  for (uint8_t i = 0; i < length; i++) {
    Serial.write(data[i]);
    sum = (uint8_t)(sum + data[i]);
  }
  Serial.write(sum);
}

bool topicWithSuffix(char *out, size_t size, const char *prefix,
                     const char *suffix) {
  int n = snprintf(out, size, "%s%s", prefix, suffix);
  return n > 0 && n < (int)size;
}

void respondToCommand(bool ok, const char *reason, uint8_t stmStatus) {
  if (!pendingCommand[0] || !mqtt.connected()) return;
  char topic[220];
  char payload[180];
  if (!topicWithSuffix(topic, sizeof(topic), responsePrefix, pendingCommand)) return;
  int n = snprintf(payload, sizeof(payload),
      "{\"ok\":%s,\"reason\":\"%s\",\"stm32_status\":%u,\"stm32_online\":%s,"
      "\"state\":%u,\"error\":%u,\"current_slot\":%u,\"target_slot\":%u}",
      ok ? "true" : "false", reason, stmStatus,
      linkOnline() ? "true" : "false",
      statusSeen ? stmState : 255U, statusSeen ? stmError : 255U,
      statusSeen ? currentSlot : 0U, statusSeen ? targetSlot : 0U);
  if (n > 0 && n < (int)sizeof(payload) && mqtt.publish(topic, payload)) {
    pendingCommand[0] = '\0';
  }
}

void publishStatus() {
  if (!mqtt.connected() || !postTopic[0]) return;
  bool valid = linkOnline() && statusSeen;
  uint32_t id = messageId++;
  if (messageId > 0x7FFFFFFFUL) messageId = 1;
  char payload[512];
  int n = snprintf(payload, sizeof(payload),
      "{\"id\":%lu,\"dp\":{"
      "\"stm32_online\":[{\"v\":%u}],"
      "\"wifi_online\":[{\"v\":%u}],"
      "\"stm32_uptime_ms\":[{\"v\":%lu}],"
      "\"stm32_rx_overflow\":[{\"v\":%u}],"
      "\"state\":[{\"v\":%u}],"
      "\"error\":[{\"v\":%u}],"
      "\"current_slot\":[{\"v\":%u}],"
      "\"target_slot\":[{\"v\":%u}],"
      "\"slot_valid\":[{\"v\":%u}]}}",
      (unsigned long)id, linkOnline() ? 1U : 0U,
      WiFi.status() == WL_CONNECTED ? 1U : 0U,
      (unsigned long)(valid ? stmUptime : 0UL), valid ? stmOverflow : 0U,
      valid ? stmState : 255U, valid ? stmError : 255U,
      valid ? currentSlot : 0U, valid ? targetSlot : 0U,
      valid && slotValid ? 1U : 0U);
  if (n > 0 && n < (int)sizeof(payload) && mqtt.publish(postTopic, payload)) {
    postedId = id;
    statusDirty = false;
  }
}

bool validCommandId(const char *value) {
  size_t length = strlen(value);
  if (!length || length >= sizeof(pendingCommand)) return false;
  for (size_t i = 0; i < length; i++) {
    char c = value[i];
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
          (c >= 'a' && c <= 'z') || c == '-' || c == '_')) return false;
  }
  return true;
}

bool parseSlot(const char *&cursor, uint8_t &slot) {
  uint16_t value = 0;
  if (*cursor < '0' || *cursor > '9') return false;
  do {
    value = (uint16_t)(value * 10U + (uint8_t)(*cursor++ - '0'));
    if (value > 12U) return false;
  } while (*cursor >= '0' && *cursor <= '9');
  if (value == 0U) return false;
  slot = (uint8_t)value;
  return true;
}

bool acceptedMessageId(const char *body, uint32_t expected) {
  const char *field = strstr(body, "\"id\"");
  if (!field || !expected) return false;
  field += 4;
  while (*field == ' ' || *field == '\t') field++;
  if (*field++ != ':') return false;
  while (*field == ' ' || *field == '\t') field++;
  uint32_t actual = 0;
  if (*field < '0' || *field > '9') return false;
  while (*field >= '0' && *field <= '9') {
    actual = actual * 10UL + (uint32_t)(*field++ - '0');
  }
  return actual == expected;
}

void onMqtt(char *topic, uint8_t *payload, unsigned int length) {
  size_t resultLength = strlen(resultPrefix);
  if (strncmp(topic, resultPrefix, resultLength) == 0) {
    if (length < 96) {
      char body[96];
      memcpy(body, payload, length);
      body[length] = '\0';
      if (acceptedMessageId(body, postedId)) {
        cloudAccepted = strcmp(topic + resultLength, "accepted") == 0;
        if (cloudAccepted) lastAccepted = millis();
      }
    }
    return;
  }

  size_t requestLength = strlen(requestPrefix);
  if (strncmp(topic, requestPrefix, requestLength) != 0 ||
      !validCommandId(topic + requestLength)) return;
  if (pendingCommand[0]) return; // OneNET may time out this concurrent request.

  strcpy(pendingCommand, topic + requestLength);
  pendingSince = millis();
  pendingFrameCommand = 0;
  if (!linkOnline()) {
    respondToCommand(false, "stm32_offline", 255U);
    return;
  }

  char command[40];
  if (length == 0U || length >= sizeof(command)) {
    respondToCommand(false, "invalid_command", 255U);
    return;
  }
  memcpy(command, payload, length);
  command[length] = '\0';

  if (strcmp(command, "GET_STATUS") == 0) {
    pendingFrameCommand = CMD_GET_STATUS;
    sendFrame(CMD_GET_STATUS, nullptr, 0);
  } else if (strcmp(command, "STOP") == 0) {
    pendingFrameCommand = CMD_STOP;
    sendFrame(CMD_STOP, nullptr, 0);
  } else if (strncmp(command, "SYNC_SLOT:", 10) == 0) {
    const char *cursor = command + 10;
    uint8_t slot;
    if (!parseSlot(cursor, slot) || *cursor != '\0') {
      respondToCommand(false, "invalid_slot", 255U);
      return;
    }
    pendingFrameCommand = CMD_SYNC_SLOT;
    sendFrame(CMD_SYNC_SLOT, &slot, 1);
  } else if (strncmp(command, "MOVE_SLOT:", 10) == 0) {
    const char *cursor = command + 10;
    uint8_t slots[2];
    if (!parseSlot(cursor, slots[0]) || *cursor++ != ':' ||
        !parseSlot(cursor, slots[1]) || *cursor != '\0') {
      respondToCommand(false, "invalid_slot", 255U);
      return;
    }
    pendingFrameCommand = CMD_MOVE_SLOT;
    sendFrame(CMD_MOVE_SLOT, slots, 2);
  } else {
    respondToCommand(false, "unsupported_command", 255U);
  }
}

void onFrame() {
  if (rx.command == CMD_LINK_PONG && rx.length == 7 &&
      rx.data[0] == pendingNonce && rx.data[1] == 1U) {
    stmUptime = (uint32_t)rx.data[2] | ((uint32_t)rx.data[3] << 8) |
                ((uint32_t)rx.data[4] << 16) | ((uint32_t)rx.data[5] << 24);
    stmOverflow = rx.data[6];
    pongSeen = true;
    lastPong = millis();
  } else if (rx.command == CMD_STATUS && rx.length == 14) {
    stmState = rx.data[0];
    stmError = rx.data[1];
    currentSlot = rx.data[3];
    targetSlot = rx.data[12];
    slotValid = rx.data[13] != 0;
    statusSeen = true;
    statusDirty = true;
    if (pendingCommand[0] && pendingFrameCommand == CMD_GET_STATUS)
      respondToCommand(true, "status", 0U);
  } else if (rx.command == CMD_EVENT && rx.length == 3) {
    sendFrame(CMD_GET_STATUS, nullptr, 0);
  } else if (rx.command == CMD_ACK && rx.length == 2 &&
             pendingCommand[0] && rx.data[0] == pendingFrameCommand) {
    respondToCommand(rx.data[1] == 0U,
                     rx.data[1] == 0U ? "accepted_by_stm32" : "rejected_by_stm32",
                     rx.data[1]);
  }
}

void feedByte(uint8_t byte) {
  rx.lastByte = millis();
  switch (rx.state) {
    case 0:
      if (byte == 0xAA) rx.state = 1;
      break;
    case 1:
      rx.state = byte == 0x55 ? 2 : (byte == 0xAA ? 1 : 0);
      break;
    case 2:
      rx.command = byte;
      rx.sum = byte;
      rx.state = 3;
      break;
    case 3:
      rx.length = byte;
      rx.sum = (uint8_t)(rx.sum + byte);
      rx.index = 0;
      rx.state = byte > sizeof(rx.data) ? 0 : (byte == 0 ? 5 : 4);
      break;
    case 4:
      rx.data[rx.index++] = byte;
      rx.sum = (uint8_t)(rx.sum + byte);
      if (rx.index == rx.length) rx.state = 5;
      break;
    case 5:
      if (byte == rx.sum) onFrame();
      rx.state = 0;
      break;
  }
}

void maintainNetwork() {
  uint32_t now = millis();
  if (WiFi.status() != WL_CONNECTED) {
    cloudAccepted = false;
    if (wifiConfigured() && (uint32_t)(now - lastWifiAttempt) >= WIFI_RETRY_MS) {
      lastWifiAttempt = now;
      WiFi.begin(PILL_WIFI_SSID, PILL_WIFI_PASSWORD);
    }
    return;
  }
  if (mqtt.connected()) {
    mqtt.loop();
    return;
  }
  cloudAccepted = false;
  if (!mqttConfigured() || (uint32_t)(now - lastMqttAttempt) < MQTT_RETRY_MS) return;
  lastMqttAttempt = now;
  if (mqtt.connect(PILL_DEVICE_NAME, PILL_PRODUCT_ID, PILL_DEVICE_TOKEN)) {
    char subscription[190];
    if (topicWithSuffix(subscription, sizeof(subscription), resultPrefix, "+"))
      mqtt.subscribe(subscription);
    if (topicWithSuffix(subscription, sizeof(subscription), requestPrefix, "+"))
      mqtt.subscribe(subscription);
    statusDirty = true;
  }
}

void setup() {
  Serial.begin(BAUD, SERIAL_8N1);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  mqtt.setServer("mqtts.heclouds.com", 1883);
  mqtt.setBufferSize(768);
  mqtt.setKeepAlive(60);
  mqtt.setSocketTimeout(2);
  mqtt.setCallback(onMqtt);

  int n = snprintf(postTopic, sizeof(postTopic), "$sys/%s/%s/dp/post/json",
                   PILL_PRODUCT_ID, PILL_DEVICE_NAME);
  if (n <= 0 || n >= (int)sizeof(postTopic)) postTopic[0] = '\0';
  snprintf(resultPrefix, sizeof(resultPrefix), "%s/", postTopic);
  snprintf(requestPrefix, sizeof(requestPrefix), "$sys/%s/%s/cmd/request/",
           PILL_PRODUCT_ID, PILL_DEVICE_NAME);
  snprintf(responsePrefix, sizeof(responsePrefix), "$sys/%s/%s/cmd/response/",
           PILL_PRODUCT_ID, PILL_DEVICE_NAME);

  uint32_t now = millis();
  lastWifiAttempt = now - WIFI_RETRY_MS;
  lastMqttAttempt = now - MQTT_RETRY_MS;
  lastPing = now - PING_MS;
  lastNetReport = now - NET_REPORT_MS;
  lastStatusQuery = now - STATUS_QUERY_MS;
  lastPublish = now - PUBLISH_MS;
}

void loop() {
  while (Serial.available()) feedByte((uint8_t)Serial.read());
  if (rx.state && (uint32_t)(millis() - rx.lastByte) > 200UL) rx.state = 0;
  maintainNetwork();
  uint32_t now = millis();
  bool link = linkOnline();
  if (link != previousLink) {
    previousLink = link;
    statusDirty = true;
  }
  if (pendingCommand[0] && (uint32_t)(now - pendingSince) >= COMMAND_TIMEOUT_MS)
    respondToCommand(false, "stm32_timeout", 255U);

  if ((uint32_t)(now - lastPing) >= PING_MS) {
    lastPing = now;
    pendingNonce = ++nonce;
    sendFrame(CMD_LINK_PING, &pendingNonce, 1);
  }
  if ((uint32_t)(now - lastNetReport) >= NET_REPORT_MS) {
    uint8_t flags = (WiFi.status() == WL_CONNECTED ? 1U : 0U) |
                    (mqtt.connected() ? 2U : 0U) |
                    (cloudAccepted && (uint32_t)(now - lastAccepted) < 60000UL ? 4U : 0U);
    lastNetReport = now;
    sendFrame(CMD_NET_STATUS, &flags, 1);
  }
  if (link && (uint32_t)(now - lastStatusQuery) >= STATUS_QUERY_MS) {
    lastStatusQuery = now;
    sendFrame(CMD_GET_STATUS, nullptr, 0);
  }
  if (mqtt.connected() && (statusDirty || (uint32_t)(now - lastPublish) >= PUBLISH_MS)) {
    lastPublish = now;
    publishStatus();
  }
  yield();
}
