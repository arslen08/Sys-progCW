#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace network {

constexpr uint32_t PROTOCOL_VERSION = 1;

enum class MessageType : uint8_t {
    HANDSHAKE = 0x01,
    QUERY     = 0x02,
    RESULT    = 0x03,
    ERROR     = 0x04,
    PING      = 0x05,
    PONG      = 0x06,
    SHUTDOWN  = 0x07
};

struct Message {
    MessageType type;
    uint32_t    messageId;
    std::vector<uint8_t> payload;
    
    Message() : type(MessageType::QUERY), messageId(0) {}
    Message(MessageType t, uint32_t id) : type(t), messageId(id) {}
};

class Protocol {
public:
    static std::vector<uint8_t> serialize(const Message& msg);
    static Message deserialize(const std::vector<uint8_t>& data);
    
private:
    static void writeUint32(std::vector<uint8_t>& out, uint32_t value);
    static void writeUint8(std::vector<uint8_t>& out, uint8_t value);
    static uint32_t readUint32(const uint8_t*& data);
    static uint8_t readUint8(const uint8_t*& data);
};

} // namespace network