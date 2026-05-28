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
    
    void setHostPort(const std::string& host, uint16_t port);
    bool ping();
    bool reconnect();
    
private:
    bool sendRaw(const std::string& data);
    std::string receiveRaw();
    
    int sockFd_;
    bool connected_;
    uint32_t nextMessageId_;
    std::string host_;
    uint16_t port_;
};

} // namespace network