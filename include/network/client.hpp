#pragma once

#include "protocol.hpp"
#include <string>
#include <vector>
#include <memory>

namespace network {

class Client {
public:
    Client();
    ~Client();
    
    bool connect(const std::string& host, uint16_t port);
    void disconnect();
    bool isConnected() const { return connected_; }
    
    std::string execute(const std::string& sql);
    
private:
    bool sendMessage(const Message& msg);
    Message receiveMessage();
    
    int sockFd_;
    bool connected_;
    uint32_t nextMessageId_;
};

} // namespace network