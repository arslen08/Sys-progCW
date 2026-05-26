#include "../../include/network/protocol.hpp"
#include <stdexcept>

namespace network {

void Protocol::writeUint32(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back((value >> 24) & 0xFF);
    out.push_back((value >> 16) & 0xFF);
    out.push_back((value >> 8) & 0xFF);
    out.push_back(value & 0xFF);
}

void Protocol::writeUint8(std::vector<uint8_t>& out, uint8_t value) {
    out.push_back(value);
}

uint32_t Protocol::readUint32(const uint8_t*& data) {
    uint32_t value = (static_cast<uint32_t>(data[0]) << 24) |
                     (static_cast<uint32_t>(data[1]) << 16) |
                     (static_cast<uint32_t>(data[2]) << 8)  |
                     static_cast<uint32_t>(data[3]);
    data += 4;
    return value;
}

uint8_t Protocol::readUint8(const uint8_t*& data) {
    uint8_t value = data[0];
    data += 1;
    return value;
}

std::vector<uint8_t> Protocol::serialize(const Message& msg) {
    std::vector<uint8_t> result;
    
    writeUint8(result, PROTOCOL_VERSION);
    writeUint8(result, static_cast<uint8_t>(msg.type));
    writeUint32(result, msg.messageId);
    writeUint32(result, static_cast<uint32_t>(msg.payload.size()));
    
    result.insert(result.end(), msg.payload.begin(), msg.payload.end());
    
    return result;
}

Message Protocol::deserialize(const std::vector<uint8_t>& data) {
    if (data.size() < 10) {
        throw std::runtime_error("Protocol: message too short");
    }
    
    const uint8_t* ptr = data.data();
    uint8_t version = readUint8(ptr);
    if (version != PROTOCOL_VERSION) {
        throw std::runtime_error("Protocol: version mismatch");
    }
    
    Message msg;
    msg.type = static_cast<MessageType>(readUint8(ptr));
    msg.messageId = readUint32(ptr);
    
    uint32_t payloadSize = readUint32(ptr);
    if (data.size() != 10 + payloadSize) {
        throw std::runtime_error("Protocol: invalid payload size");
    }
    
    msg.payload.assign(ptr, ptr + payloadSize);
    return msg;
}

} // namespace network