#include "../../include/network/client.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <netdb.h>
#include <cstring>
#include <stdexcept>

namespace network {

Client::Client() : sockFd_(-1), connected_(false) {}

Client::~Client() {
    disconnect();
}

bool Client::connect(const std::string& host, uint16_t port) {
    if (connected_) disconnect();
    
    sockFd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (sockFd_ < 0) return false;
    
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    
    struct hostent* he = gethostbyname(host.c_str());
    if (!he) {
        close(sockFd_);
        return false;
    }
    
    memcpy(&addr.sin_addr, he->h_addr_list[0], he->h_length);
    
    if (::connect(sockFd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(sockFd_);
        return false;
    }
    
    connected_ = true;
    return true;
}

void Client::disconnect() {
    if (sockFd_ >= 0) {
        close(sockFd_);
        sockFd_ = -1;
    }
    connected_ = false;
}

std::string Client::execute(const std::string& sql) {
    if (!connected_) {
        throw std::runtime_error("Not connected");
    }
    
    // Добавляем ; в конец, если её нет
    std::string cmd = sql;
    if (!cmd.empty() && cmd.back() != ';') {
        cmd += ";";
    }
    
    // Отправляем SQL с \n в конце
    std::string toSend = cmd + "\n";
    write(sockFd_, toSend.c_str(), toSend.size());
    
    // Читаем ответ
    char buf[65536];
    std::string response;
    
    while (true) {
        int n = read(sockFd_, buf, sizeof(buf) - 1);
        if (n <= 0) break;
        buf[n] = '\0';
        response += buf;
        
        // Если получили символ новой строки - выходим
        if (response.find('\n') != std::string::npos) {
            break;
        }
    }
    
    // Убираем лишние \n
    while (!response.empty() && response.back() == '\n') {
        response.pop_back();
    }
    
    return response;
}

} // namespace network