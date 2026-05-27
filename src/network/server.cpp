#include "../../include/network/server.hpp"
#include "../../include/lexer.hpp"
#include "../../include/parser.hpp"
#include "../../include/telemetry.hpp"
#include "../../include/async_queue.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <iostream>
#include <chrono>

namespace network {

class Server::ClientSession {
public:
    ClientSession(int fd, Server* server) : fd_(fd), server_(server) {}
    
    void run() {
        char buf[65536];
        std::string buffer;
        
        while (server_->isRunning()) {
            int n = read(fd_, buf, sizeof(buf) - 1);
            if (n <= 0) break;
            buf[n] = '\0';
            buffer += buf;
            
            size_t pos = buffer.find('\n');
            if (pos == std::string::npos) continue;
            
            std::string sql = buffer.substr(0, pos);
            buffer = buffer.substr(pos + 1);
            while (!sql.empty() && sql.back() == '\r') sql.pop_back();
            if (sql.empty()) continue;
            
            // Асинхронный запрос
            if (sql.find("__ASYNC__ ") == 0) {
                std::string realSql = sql.substr(10);
                while (!realSql.empty() && realSql.front() == ' ') realSql.erase(0,1);
                while (!realSql.empty() && realSql.back() == ' ') realSql.pop_back();
                
                std::string currentDb;
                {
                    std::lock_guard<std::mutex> lock(server_->dbmsMutex_);
                    try {
                        if (server_->dbms_.hasCurrentDatabase())
                            currentDb = server_->dbms_.currentDatabaseName();
                    } catch (...) {}
                }
                while (!currentDb.empty() && currentDb.front() == ' ') currentDb.erase(0,1);
                while (!currentDb.empty() && currentDb.back() == ' ') currentDb.pop_back();
                
                std::string requestId = server_->executeAsync(realSql, currentDb);
                std::string response = requestId + "\n";
                write(fd_, response.c_str(), response.size());
                continue;
            }
            
            // Статус асинхронного запроса
            if (sql.find("__STATUS__ ") == 0) {
                std::string requestId = sql.substr(10);
                while (!requestId.empty() && requestId.front() == ' ') requestId.erase(0,1);
                while (!requestId.empty() && requestId.back() == ' ') requestId.pop_back();
                if (!requestId.empty() && requestId.back() == ';') requestId.pop_back();
                std::string result = server_->getAsyncResult(requestId);
                std::string response = result + "\n";
                write(fd_, response.c_str(), response.size());
                continue;
            }
            
            // Обычный синхронный запрос
            auto start = std::chrono::steady_clock::now();
            std::string result;
            std::string error;
            {
                std::lock_guard<std::mutex> lock(server_->dbmsMutex_);
                try {
                    Lexer lexer(sql);
                    auto tokens = lexer.tokenize();
                    Parser parser(std::move(tokens));
                    auto ast = parser.parse();
                    result = server_->executor_.execute(*ast);
                    
                    if (sql.find("USE ") == 0 || sql.find("use ") == 0) {
                        std::string dbName = sql.substr(4);
                        while (!dbName.empty() && (dbName.back() == ';' || dbName.back() == ' ' || dbName.back() == '\n' || dbName.back() == '\r'))
                            dbName.pop_back();
                        if (!dbName.empty()) {
                            AsyncQueue::instance().setCurrentDatabase(dbName);
                        }
                    }
                } catch (const std::exception& e) {
                    error = e.what();
                }
            }
            auto end = std::chrono::steady_clock::now();
            double latencyMs = std::chrono::duration<double, std::milli>(end - start).count();
            Telemetry::instance().recordQuery(latencyMs, !error.empty());
            
            std::string response = error.empty() ? (result + "\n") : ("ERROR: " + error + "\n");
            write(fd_, response.c_str(), response.size());
        }
        close(fd_);
    }
    
private:
    int fd_;
    Server* server_;
};

Server::Server(uint16_t port, const std::string& dataDir, const std::string& journalFile)
    : port_(port), dataDir_(dataDir), journalFile_(journalFile), running_(false), serverFd_(-1), executor_(dbms_) {
    storage_ = std::make_unique<Storage>(dataDir_);
    journal_ = std::make_unique<JournalStorage>(journalFile_);
}

Server::~Server() { stop(); }

void Server::loadData() {
    storage_->loadAll(dbms_);
    for (const auto& dbName : dbms_.databaseNames()) {
        auto& db = dbms_.getDatabase(dbName);
        for (const auto& tableName : db.tableNames()) {
            db.getTable(tableName).setJournal(journal_.get());
        }
    }
}

void Server::saveData() { storage_->saveAll(dbms_); }

void Server::start() {
    if (running_) return;
    loadData();
    
    AsyncQueue::instance().loadData(dataDir_);
    
    serverFd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd_ < 0) throw std::runtime_error("Cannot create socket");
    int opt = 1;
    setsockopt(serverFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port_);
    if (bind(serverFd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(serverFd_);
        throw std::runtime_error("Cannot bind port " + std::to_string(port_));
    }
    if (listen(serverFd_, 10) < 0) {
        close(serverFd_);
        throw std::runtime_error("Cannot listen");
    }
    
    running_ = true;
    std::cout << "Server started on port " << port_ << std::endl;
    Telemetry::instance().start();
    AsyncQueue::instance().start();
    
    std::thread acceptThread(&Server::acceptClients, this);
    acceptThread.detach();
}

void Server::stop() {
    if (!running_) return;
    Telemetry::instance().stop();
    AsyncQueue::instance().stop();
    running_ = false;
    if (serverFd_ >= 0) close(serverFd_);
    saveData();
    std::cout << "Server stopped" << std::endl;
}

void Server::acceptClients() {
    while (running_) {
        struct sockaddr_in clientAddr;
        socklen_t clientLen = sizeof(clientAddr);
        int clientFd = accept(serverFd_, (struct sockaddr*)&clientAddr, &clientLen);
        if (clientFd >= 0) {
            std::cout << "Client connected" << std::endl;
            clientThreads_.emplace_back(&Server::handleClient, this, clientFd);
        }
    }
}

void Server::handleClient(int clientFd) {
    ClientSession session(clientFd, this);
    session.run();
}

std::string Server::executeAsync(const std::string& sql, const std::string& currentDb) {
    return AsyncQueue::instance().submitRequest(sql, currentDb);
}

std::string Server::getAsyncResult(const std::string& requestId) {
    AsyncRequest req = AsyncQueue::instance().getRequestStatus(requestId);
    if (req.status == "completed") return req.result;
    else if (req.status == "failed") return "ERROR: " + req.error;
    else if (req.status == "pending") return "PENDING: request " + requestId + " is still processing";
    else return "ERROR: request " + requestId + " not found";
}

} // namespace network