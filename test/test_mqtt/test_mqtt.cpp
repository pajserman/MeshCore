#include <gtest/gtest.h>
#include "../../examples/companion_radio/MqttMessage.h"
#include "../../examples/companion_radio/MqttRawHistory.h"
#include <string>

using namespace MeshMqtt;

TEST(MqttRouting, PublicNumericValue) {
  Message message;
  EXPECT_EQ(route(message, "Public", R"({"topic":"lights/livingroom","value":1})", true), RouteResult::Json);
  EXPECT_STREQ(message.topic, "Public/lights/livingroom");
  EXPECT_STREQ(message.payload, "1");
}

TEST(MqttRouting, StripChannelSenderAndHashtag) {
  Message message;
  EXPECT_EQ(route(message, "#test", R"(Alice: {"topic":"lights/livingroom","value":false})", true), RouteResult::Json);
  EXPECT_STREQ(message.topic, "test/lights/livingroom");
  EXPECT_STREQ(message.payload, "false");
}

TEST(MqttRouting, DirectMessageUsesSenderName) {
  Message message;
  EXPECT_EQ(route(message, "Alice", R"({"topic":"lights/livingroom","value":1})", false), RouteResult::Json);
  EXPECT_STREQ(message.topic, "Alice/lights/livingroom");
}

TEST(MqttRouting, RawMessagesRetainOriginalText) {
  Message message;
  for (const char* text : {"Alice: lights on", R"({"topic":"lights" "value":1})",
                           R"({"topic":"lights"})", R"({"value":1})", "[]",
                           R"({"topic":123,"value":1})",
                           R"({"topic":"state","value":1} garbage)",
                           R"({"topic":"state","value":1} {"value":2})",
                           R"({"topic":"state\u0000hidden","value":1})"}) {
    EXPECT_EQ(route(message, "Public", text, true), RouteResult::Raw);
    EXPECT_STREQ(message.topic, "Public/raw");
    EXPECT_STREQ(message.payload, text);
  }
  EXPECT_EQ(route(message, "Alice", "hello", false), RouteResult::Raw);
  EXPECT_STREQ(message.topic, "Alice/raw");
}

TEST(MqttRouting, PreserveJsonValueTypes) {
  Message message;
  for (const char* value : {"null", "true", R"("hello")", R"({"on":true})", "[1,2]", "0", "-1.5"}) {
    std::string text = std::string(R"({"topic":"state","value":)") + value + "}";
    EXPECT_EQ(route(message, "Public", text.c_str(), true), RouteResult::Json);
    EXPECT_STREQ(message.payload, value);
  }
}

TEST(MqttRouting, RejectWildcardAndAbsoluteSubtopics) {
  Message message;
  for (const char* topic : {"", "/lights", "lights/#", "lights/+", "lights\\nroom"}) {
    std::string text = std::string(R"({"topic":")") + topic + R"(","value":1})";
    EXPECT_EQ(route(message, "Public", text.c_str(), true), RouteResult::Raw);
    EXPECT_STREQ(message.topic, "Public/raw");
  }
}

TEST(MqttRouting, SanitizeSourceToOneMqttLevel) {
  Message message;
  EXPECT_EQ(route(message, "Alice/+/house#", R"({"topic":"state","value":1})", false), RouteResult::Json);
  EXPECT_STREQ(message.topic, "Alice___house_/state");
}

TEST(MqttRouting, EnforceFixedBufferLimits) {
  Message message;
  std::string long_topic(200, 'x');
  std::string text = std::string(R"({"topic":")") + long_topic + R"(","value":1})";
  EXPECT_EQ(route(message, "Public", text.c_str(), true), RouteResult::TooLong);
  std::string long_raw(256, 'x');
  EXPECT_EQ(route(message, "Public", long_raw.c_str(), true), RouteResult::TooLong);
  std::string source(96, 'x');
  EXPECT_EQ(route(message, source.c_str(), "hello", false), RouteResult::TooLong);
  std::string payload(256, 'x');
  text = std::string(R"({"topic":"state","value":")") + payload + R"("})";
  EXPECT_EQ(route(message, "Public", text.c_str(), true), RouteResult::TooLong);
}

TEST(MqttRouting, JsonWhitespaceAndColonInsideValue) {
  Message message;
  EXPECT_EQ(route(message, "Public", "  {\"topic\":\"state\",\"value\":\"on: now\"} \n", true), RouteResult::Json);
  EXPECT_STREQ(message.payload, "\"on: now\"");
}

TEST(MqttQueue, BoundedFifoAndWraparound) {
  Queue queue;
  EXPECT_EQ(queue.front(), nullptr);
  Message message;
  for (int i = 0; i < 8; ++i) {
    snprintf(message.topic, sizeof(message.topic), "Public/%d", i);
    strcpy(message.payload, "1");
    EXPECT_TRUE(queue.push(message));
  }
  EXPECT_FALSE(queue.push(message));
  for (int i = 0; i < 8; ++i) {
    ASSERT_NE(queue.front(), nullptr);
    EXPECT_EQ(std::string(queue.front()->topic), "Public/" + std::to_string(i));
    queue.pop();
  }
  EXPECT_EQ(queue.front(), nullptr);
  EXPECT_TRUE(queue.push(message));
  EXPECT_STREQ(queue.front()->topic, "Public/7");
}

class HistoryWriter {
public:
  std::string data;
  size_t limit = 200000;
  size_t write(uint8_t value) {
    if (data.size() == limit) return 0;
    data.push_back(static_cast<char>(value));
    return 1;
  }
  size_t write(const uint8_t* buffer, size_t size) {
    size_t n = 0;
    while (n < size && write(buffer[n])) ++n;
    return n;
  }
};

TEST(MqttRawHistory, KeepNewestHundredInChronologicalOrder) {
  RawHistory history;
  history.reset("Public/raw");
  for (unsigned i = 0; i < 125; ++i) {
    history.append(("Message " + std::to_string(i)).c_str());
  }
  EXPECT_EQ(history.size(), 100u);
  EXPECT_STREQ(history.at(0), "Message 25");
  EXPECT_STREQ(history.at(99), "Message 124");
  EXPECT_TRUE(history.dirty);
  HistoryWriter writer;
  ASSERT_TRUE(history.writeJson(writer));
  EXPECT_EQ(writer.data.size(), history.jsonSize());
  JsonDocument json;
  ASSERT_FALSE(deserializeJson(json, writer.data));
  EXPECT_EQ(json.size(), 100u);
  EXPECT_EQ(json[0].as<std::string>(), "Message 25");
  EXPECT_EQ(json[99].as<std::string>(), "Message 124");
}

TEST(MqttRawHistory, JsonEscapesAndWriteFailures) {
  RawHistory history;
  history.reset("test/raw");
  const char* text = "Alice: \"hello\"\\world\n\t\r\x01";
  history.append(text);
  HistoryWriter writer;
  ASSERT_TRUE(history.writeJson(writer));
  EXPECT_EQ(writer.data.size(), history.jsonSize());
  JsonDocument json;
  ASSERT_FALSE(deserializeJson(json, writer.data));
  EXPECT_STREQ(json[0].as<const char*>(), text);
  HistoryWriter failed;
  failed.limit = 5;
  EXPECT_FALSE(history.writeJson(failed));
  EXPECT_TRUE(history.dirty);
}

TEST(MqttRawHistory, IndependentSourcesAndLeastRecentlyUsedEviction) {
  RawHistories histories;
  Message message;
  strcpy(message.payload, "first");
  for (const char* topic : {"Public/raw", "test/raw", "Alice/raw", "Bob/raw"}) {
    strcpy(message.topic, topic);
    EXPECT_FALSE(histories.record(message));
  }
  strcpy(message.topic, "Public/raw");
  strcpy(message.payload, "second");
  EXPECT_FALSE(histories.record(message));
  strcpy(message.topic, "Charlie/raw");
  EXPECT_TRUE(histories.record(message));
  bool public_seen = false, charlie_seen = false;
  unsigned sources = 0;
  while (auto* history = histories.nextDirty()) {
    ++sources;
    EXPECT_STRNE(history->topic, "test/raw");
    if (strcmp(history->topic, "Public/raw") == 0) {
      public_seen = true;
      EXPECT_EQ(history->size(), 2u);
      EXPECT_STREQ(history->at(0), "first");
      EXPECT_STREQ(history->at(1), "second");
    }
    if (strcmp(history->topic, "Charlie/raw") == 0) {
      charlie_seen = true;
      EXPECT_EQ(history->size(), 1u);
    }
    history->dirty = false;
  }
  EXPECT_TRUE(public_seen);
  EXPECT_TRUE(charlie_seen);
  EXPECT_EQ(sources, 4u);
  histories.markAllDirty();
  sources = 0;
  while (auto* history = histories.nextDirty()) {
    ++sources;
    history->dirty = false;
  }
  EXPECT_EQ(sources, 4u);
}

TEST(MqttRawHistory, LargeRetainedMqttPacketLengthIsNotTruncated) {
  RawHistory history;
  history.reset("Public/raw");
  std::string text(255, '\x01');
  for (unsigned i = 0; i < 100; ++i) history.append(text.c_str());
  ASSERT_GT(history.jsonSize(), 65535u);
  HistoryWriter writer;
  ASSERT_TRUE(beginHistoryPublish(writer, "Public/raw/history", history.jsonSize()));
  EXPECT_EQ(static_cast<uint8_t>(writer.data[0]), 0x31);
  size_t length = 0, multiplier = 1, offset = 1;
  uint8_t byte;
  do {
    byte = static_cast<uint8_t>(writer.data[offset++]);
    length += (byte & 127) * multiplier;
    multiplier *= 128;
  } while (byte & 128);
  EXPECT_EQ(length, history.jsonSize() + 2 + strlen("Public/raw/history"));
  size_t header_size = writer.data.size();
  ASSERT_TRUE(history.writeJson(writer));
  EXPECT_EQ(writer.data.size() - header_size, history.jsonSize());
  HistoryWriter failed;
  failed.limit = 1;
  EXPECT_FALSE(beginHistoryPublish(failed, "Public/raw/history", history.jsonSize()));
}

int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
