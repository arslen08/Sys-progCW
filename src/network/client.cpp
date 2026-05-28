#include "../../include/network/client.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <netdb.h>
#include <cstring>
#include <stdexcept>
#include <poll.h>
#include <iostream>

namespace network {

Client::Client() : sockFd_(-1), connected_(false), nextMessageId_(1), port_(5432) {}

Client::~Client() {
    disconnect();
}

void Client::setHostPort(const std::string& host, uint16_t port) {
    host_ = host;
    port_ = port;
}

bool Client::connect(const std::string& host, uint16_t port) {
    if (connected_) disconnect();
    
    host_ = host;
    port_ = port;
    
    sockFd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (sockFd_ < 0) return false;
    
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    
    struct hostent* he = gethostbyname(host.c_str());
    if (!he) {
        close(sockFd_);
        sockFd_ = -1;
        return false;
    }
    
    memcpy(&addr.sin_addr, he->h_addr_list[0], he->h_length);
    
    if (::connect(sockFd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(sockFd_);
        sockFd_ = -1;
        return false;
    }
    
    connected_ = true;
    return true;
}

bool Client::reconnect() {
    if (connected_) disconnect();
    return connect(host_, port_);
}

void Client::disconnect() {
    if (sockFd_ >= 0) {
        close(sockFd_);
        sockFd_ = -1;
    }
    connected_ = false;
}

bool Client::sendRaw(const std::string& data) {
    if (!connected_) return false;
    ssize_t sent = write(sockFd_, data.c_str(), data.size());
    return sent == static_cast<ssize_t>(data.size());
}

std::string Client::receiveRaw() {
    if (!connected_) return "";
    
    char buf[65536];
    std::string response;
    
    while (true) {
        int n = read(sockFd_, buf, sizeof(buf) - 1);
        if (n <= 0) break;
        buf[n] = '\0';
        response += buf;
        if (response.find('\n') != std::string::npos) break;
    }
    
    while (!response.empty() && response.back() == '\n') {
        response.pop_back();
    }
    
    return response;
}

bool Client::ping() {
    std::cout << "[DEBUG] ping() called, connected=" << connected_ << std::endl;
    if (!connected_) return false;
    
    if (!sendRaw("PING\n")) return false;
    
    struct pollfd pfd;
    pfd.fd = sockFd_;
    pfd.events = POLLIN;
    
    int ret = poll(&pfd, 1, 2000);
    if (ret <= 0) return false;
    
    std::string response = receiveRaw();
    return response == "PONG";
}

std::string Client::execute(const std::string& sql) {
    if (!connected_) {
        throw std::runtime_error("Not connected");
    }
    
    std::string cmd = sql;
    if (!cmd.empty() && cmd.back() != ';') {
        cmd += ";";
    }
    
    if (!sendRaw(cmd + "\n")) {
        connected_ = false;
        throw std::runtime_error("Failed to send command");
    }
    
    std::string response = receiveRaw();
    
    if (response.empty()) {
        connected_ = false;
        throw std::runtime_error("Connection lost");
    }
    
    if (response.rfind("ERROR: ", 0) == 0) {
        throw std::runtime_error(response.substr(7));
    }
    
    return response;
}

} // namespace network