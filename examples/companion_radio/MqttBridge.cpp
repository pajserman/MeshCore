#ifdef ENABLE_MQTT_BRIDGE
#include "MqttBridge.h"

#ifndef MQTT_HOST
#error "MQTT_HOST must be set for the MQTT bridge"
#endif
#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif

MqttBridge mqtt_bridge;

class MqttHistoryWriter {
  PubSubClient& client;
  uint8_t buffer[256];
  size_t used = 0;
  bool failed = false;

public:
  explicit MqttHistoryWriter(PubSubClient& mqtt) : client(mqtt) { }
  bool flush() {
    if (failed) return false;
    if (used && client.write(buffer, used) != used) {
      failed = true;
      return false;
    }
    used = 0;
    return true;
  }
  size_t write(uint8_t value) {
    if (failed || (used == sizeof(buffer) && !flush())) return 0;
    buffer[used++] = value;
    return 1;
  }
  size_t write(const uint8_t* data, size_t size) {
    size_t n = 0;
    while (n < size && write(data[n]) == 1) ++n;
    return n;
  }
};

void MqttBridge::begin() {
  transport.setTimeout(1000);
  client.setServer(MQTT_HOST, MQTT_PORT);
  client.setSocketTimeout(1);
  client.setKeepAlive(30);
  ready = client.setBufferSize(512);
  if (!ready) Serial.println("MQTT: unable to allocate packet buffer; bridge disabled");
}

void MqttBridge::enqueue(const char* source, const char* text, bool channel) {
  if (!ready) {
    Serial.println("MQTT: bridge unavailable, dropping message");
    return;
  }
  MeshMqtt::Message message;
  auto result = MeshMqtt::route(message, source, text, channel);
  if (result == MeshMqtt::RouteResult::TooLong) {
    Serial.println("MQTT: source, topic or payload exceeds limit, dropping message");
    return;
  }
  if (result == MeshMqtt::RouteResult::Raw) {
    Serial.println("MQTT: no valid topic/value JSON; routing message to raw");
    if (histories.record(message)) {
      Serial.println("MQTT: replaced least recently used raw history (four-source limit)");
    }
  }
  if (!queue.push(message)) Serial.println("MQTT: queue full, dropping newest message");
}

void MqttBridge::loop() {
  if (!ready) return;
  if (WiFi.status() != WL_CONNECTED) {
    if (was_connected) {
      Serial.println("MQTT: WiFi disconnected");
      transport.stop();
      was_connected = false;
    }
    return;
  }
  if (!client.connected()) {
    if (was_connected) {
      Serial.println("MQTT: broker disconnected");
      was_connected = false;
    }
    if (attempted && millis() - last_attempt < 10000) return;
    attempted = true;
    if (!client_id[0]) {
      String mac = WiFi.macAddress();
      mac.replace(":", "");
      snprintf(client_id, sizeof(client_id), "meshcore-%s", mac.c_str());
    }
    bool connected = client.connect(client_id);
    last_attempt = millis();
    if (!connected) {
      Serial.printf("MQTT: connect failed (state %d), retrying in 10 seconds\n", client.state());
      return;
    }
    was_connected = true;
    histories.markAllDirty();
    Serial.println("MQTT: connected");
  }
  if (!client.loop()) {
    Serial.println("MQTT: connection lost while servicing broker");
    return;
  }
  const auto* message = queue.front();
  if (message) {
    if (client.publish(message->topic, message->payload, false)) {
      Serial.printf("MQTT: published to %s\n", message->topic);
      queue.pop();
    } else {
      Serial.println("MQTT: publish failed, retaining queued message for retry");
      client.disconnect();
    }
    return;
  }
  auto* history = histories.nextDirty();
  if (history) {
    char topic[sizeof(MeshMqtt::Message::topic) + 8];
    snprintf(topic, sizeof(topic), "%s/history", history->topic);
    MqttHistoryWriter writer(client);
    if (MeshMqtt::beginHistoryPublish(transport, topic, history->jsonSize())
        && history->writeJson(writer) && writer.flush() && client.endPublish()) {
      history->dirty = false;
      Serial.printf("MQTT: published %u raw messages to %s (retained)\n", history->size(), topic);
    } else {
      Serial.println("MQTT: history publish failed, keeping snapshot pending");
      // A failed streamed packet must not be followed by another MQTT packet.
      transport.stop();
    }
  }
}
#endif
