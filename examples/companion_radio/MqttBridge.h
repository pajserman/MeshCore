#pragma once

#ifdef ENABLE_MQTT_BRIDGE
#include <WiFi.h>
#include <PubSubClient.h>
#include "MqttMessage.h"
#include "MqttRawHistory.h"

class MqttBridge {
  WiFiClient transport;
  PubSubClient client;
  MeshMqtt::Queue queue;
  MeshMqtt::RawHistories histories;
  char client_id[32] = {};
  unsigned long last_attempt = 0;
  bool attempted = false;
  bool ready = false;
  bool was_connected = false;

public:
  MqttBridge() : client(transport) { }
  void begin();
  void enqueue(const char* source, const char* text, bool channel);
  void loop();
};

extern MqttBridge mqtt_bridge;
#endif
