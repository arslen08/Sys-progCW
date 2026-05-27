#pragma once

#include <atomic>
#include <condition_variable>
#include <queue>
#include <string>
#include <unordered_map>
#include <thread>
#include <chrono>
#include <mutex>

class DBMS;
class Executor;

struct AsyncRequest {
    std::string requestId;
    std::string sql;
    std::string status;          // "pending", "completed", "failed"
    std::string result;
    std::string error;
    std::chrono::system_clock::time_point createdAt;
    std::chrono::system_clock::time_point completedAt;
};

class AsyncQueue {
public:
    static AsyncQueue& instance();
    
    void init(DBMS* dbms, Executor* executor);
    
    std::string submitRequest(const std::string& sql, const std::string& currentDb);
    AsyncRequest getRequestStatus(const std::string& requestId) const;
    void completeRequest(const std::string& requestId, const std::string& result, bool hasError = false);
    
    void start();
    void stop();
    
private:
    AsyncQueue() = default;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<std::string> pendingQueue_;
    std::unordered_map<std::string, AsyncRequest> requests_;
    std::atomic<bool> running_{false};
    std::thread workerThread_;
    
    DBMS* dbms_ = nullptr;
    Executor* executor_ = nullptr;
    
    void workerLoop();
    std::string generateGuid();
};