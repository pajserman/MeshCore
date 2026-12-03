#pragma once

#include "MqttMessage.h"

namespace MeshMqtt {

template <typename Writer>
bool beginHistoryPublish(Writer& transport, const char* topic, size_t payload_size) {
  // PubSubClient's beginPublish truncates remaining lengths above 65535 bytes.
  uint8_t header[5] = {0x31};  // QoS 0, retained PUBLISH
  size_t used = 1;
  size_t topic_length = strlen(topic);
  size_t remaining = payload_size + topic_length + 2;
  do {
    uint8_t byte = remaining % 128;
    remaining /= 128;
    if (remaining) byte |= 0x80;
    header[used++] = byte;
  } while (remaining);
  uint8_t length[] = {static_cast<uint8_t>(topic_length >> 8), static_cast<uint8_t>(topic_length)};
  return transport.write(header, used) == used
    && transport.write(length, sizeof(length)) == sizeof(length)
    && transport.write(reinterpret_cast<const uint8_t*>(topic), topic_length) == topic_length;
}

class RawHistory {
  static constexpr unsigned CAPACITY = 100;
  char messages[CAPACITY][sizeof(Message::payload)];
  unsigned head = 0;
  unsigned count = 0;

public:
  char topic[sizeof(Message::topic)] = {};
  uint32_t last_used = 0;
  bool dirty = false;

  void reset(const char* raw_topic) {
    strcpy(topic, raw_topic);
    head = count = 0;
    dirty = false;
  }
  void append(const char* text) {
    unsigned slot;
    if (count < CAPACITY) {
      slot = (head + count++) % CAPACITY;
    } else {
      slot = head;
      head = (head + 1) % CAPACITY;
    }
    strcpy(messages[slot], text);
    dirty = true;
  }
  unsigned size() const { return count; }
  const char* at(unsigned index) const { return messages[(head + index) % CAPACITY]; }

  size_t jsonSize() const {
    size_t length = 2;
    for (unsigned i = 0; i < count; ++i) {
      length += 2 + (i ? 1 : 0);
      for (const unsigned char* p = reinterpret_cast<const unsigned char*>(at(i)); *p; ++p) {
        length += *p < 32 ? 6 : (*p == '"' || *p == '\\' ? 2 : 1);
      }
    }
    return length;
  }

  template <typename Writer>
  bool writeJson(Writer& writer) const {
    if (writer.write(static_cast<uint8_t>('[')) != 1) return false;
    static const char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < count; ++i) {
      if (i && writer.write(static_cast<uint8_t>(',')) != 1) return false;
      if (writer.write(static_cast<uint8_t>('"')) != 1) return false;
      for (const unsigned char* p = reinterpret_cast<const unsigned char*>(at(i)); *p; ++p) {
        if (*p < 32) {
          const uint8_t escaped[] = {'\\', 'u', '0', '0',
            static_cast<uint8_t>(hex[*p >> 4]), static_cast<uint8_t>(hex[*p & 15])};
          if (writer.write(escaped, sizeof(escaped)) != sizeof(escaped)) return false;
        } else {
          if ((*p == '"' || *p == '\\') && writer.write(static_cast<uint8_t>('\\')) != 1) return false;
          if (writer.write(*p) != 1) return false;
        }
      }
      if (writer.write(static_cast<uint8_t>('"')) != 1) return false;
    }
    return writer.write(static_cast<uint8_t>(']')) == 1;
  }
};

class RawHistories {
  RawHistory histories[4];
  uint32_t sequence = 0;

public:
  bool record(const Message& message) {
    RawHistory* selected = nullptr;
    for (auto& history : histories) {
      if (strcmp(history.topic, message.topic) == 0) {
        selected = &history;
        break;
      }
    }
    if (!selected) {
      for (auto& history : histories) {
        if (!history.topic[0]) {
          selected = &history;
          break;
        }
      }
    }
    bool evicted = false;
    if (!selected) {
      selected = &histories[0];
      for (auto& history : histories) {
        if (sequence - history.last_used > sequence - selected->last_used) selected = &history;
      }
      evicted = true;
    }
    if (strcmp(selected->topic, message.topic) != 0) selected->reset(message.topic);
    selected->last_used = ++sequence;
    selected->append(message.payload);
    return evicted;
  }
  RawHistory* nextDirty() {
    for (auto& history : histories) {
      if (history.dirty) return &history;
    }
    return nullptr;
  }
  void markAllDirty() {
    for (auto& history : histories) {
      if (history.size()) history.dirty = true;
    }
  }
};

}
