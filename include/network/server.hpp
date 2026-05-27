#pragma once

#include "../dbms.hpp"
#include "../executor.hpp"
#include "../journal_storage.hpp"
#include "../storage.hpp"
#include "protocol.hpp"

#include <atomic>
#include <memory>
#include <thread>
#include <vector>
#include <mutex>

namespace network {

class Server {
public:
    Server(uint16_t port, const std::string& dataDir, const std::string& journalFile);
    ~Server();
    
    void start();
    void stop();
    bool isRunning() const { return running_; }
    
    // Асинхронные методы
    std::string executeAsync(const std::string& sql, const std::string& currentDb);
    std::string getAsyncResult(const std::string& requestId);
    
private:
    class ClientSession;
    
    void acceptClients();
    void handleClient(int clientFd);
    void loadData();
    void saveData();
    
    uint16_t port_;
    std::string dataDir_;
    std::string journalFile_;
    
    std::atomic<bool> running_;
    int serverFd_;
    
    DBMS dbms_;
    Executor executor_;
    std::unique_ptr<Storage> storage_;
    std::unique_ptr<JournalStorage> journal_;
    
    std::vector<std::thread> clientThreads_;
    std::mutex dbmsMutex_;
};

} // namespace network