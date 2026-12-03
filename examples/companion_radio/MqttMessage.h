#pragma once

#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>

namespace MeshMqtt {

struct Message {
  char topic[192];
  char payload[256];
};

enum class RouteResult { Json, Raw, TooLong };

class JsonReader {
  const char* cursor;

public:
  explicit JsonReader(const char* text) : cursor(text) { }
  int read() { return *cursor ? static_cast<unsigned char>(*cursor++) : -1; }
  size_t readBytes(char* buffer, size_t length) {
    size_t n = 0;
    while (n < length && *cursor) buffer[n++] = *cursor++;
    return n;
  }
  bool atEnd() const {
    const char* p = cursor;
    while (*p == ' ' || *p == '\r' || *p == '\n' || *p == '\t') ++p;
    return *p == 0;
  }
};

inline bool parse(JsonDocument& json, const char* text) {
  JsonReader reader(text);
  return !deserializeJson(json, reader, DeserializationOption::NestingLimit(8)) && reader.atEnd();
}

inline bool validSubtopic(const char* topic) {
  if (!topic || !topic[0] || topic[0] == '/') return false;
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(topic); *p; ++p) {
    if (*p < 32 || *p == 127 || *p == '#' || *p == '+') return false;
  }
  return true;
}

inline RouteResult route(Message& output, const char* source, const char* text, bool channel) {
  char prefix[96];
  if (source[0] == '#' && channel) ++source;
  size_t n = strlen(source);
  if (n == 0 || n >= sizeof(prefix)) return RouteResult::TooLong;
  for (size_t i = 0; i < n; ++i) {
    unsigned char c = source[i];
    prefix[i] = (c < 32 || c == 127 || c == '/' || c == '#' || c == '+') ? '_' : c;
  }
  prefix[n] = 0;

  JsonDocument json;
  bool parsed = parse(json, text);
  // Group text includes the sender's "name: " prefix on the wire.
  if (!parsed && channel && text[0] != '{') {
    const char* separator = strstr(text, ": ");
    if (separator) {
      json.clear();
      parsed = parse(json, separator + 2);
    }
  }
  const char* topic = json["topic"].is<const char*>() ? json["topic"].as<const char*>() : nullptr;
  bool structured = parsed && json.is<JsonObject>() && validSubtopic(topic)
    && json["topic"].as<JsonString>().size() == strlen(topic)
    && !json["value"].isUnbound();
  const char* suffix = structured ? topic : "raw";
  int length = snprintf(output.topic, sizeof(output.topic), "%s/%s", prefix, suffix);
  if (length < 0 || static_cast<size_t>(length) >= sizeof(output.topic)) return RouteResult::TooLong;

  if (structured) {
    JsonVariantConst value = json["value"];
    if (measureJson(value) >= sizeof(output.payload)) return RouteResult::TooLong;
    serializeJson(value, output.payload, sizeof(output.payload));
    return RouteResult::Json;
  }
  if (strlen(text) >= sizeof(output.payload)) return RouteResult::TooLong;
  strcpy(output.payload, text);
  return RouteResult::Raw;
}

class Queue {
  static constexpr unsigned CAPACITY = 8;
  Message messages[CAPACITY];
  unsigned head = 0;
  unsigned count = 0;

public:
  bool push(const Message& message) {
    if (count == CAPACITY) return false;
    messages[(head + count) % CAPACITY] = message;
    ++count;
    return true;
  }
  const Message* front() const { return count ? &messages[head] : nullptr; }
  void pop() {
    if (!count) return;
    head = (head + 1) % CAPACITY;
    --count;
  }
};

}
