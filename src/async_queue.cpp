#include "../include/async_queue.hpp"
#include "../include/lexer.hpp"
#include "../include/parser.hpp"
#include "../include/executor.hpp"
#include "../include/dbms.hpp"
#include "../include/storage.hpp"
#include <chrono>
#include <random>
#include <sstream>
#include <iomanip>
#include <iostream>

static DBMS g_asyncDbms;
static Executor g_asyncExecutor(g_asyncDbms);
static std::string g_currentDbForAsync;

AsyncQueue& AsyncQueue::instance() {
    static AsyncQueue queue;
    return queue;
}

std::string AsyncQueue::generateGuid() {
    auto now = std::chrono::system_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 15);
    std::stringstream ss;
    ss << std::hex << std::setfill('0');
    ss << std::setw(8) << (ms >> 32);
    ss << "-";
    ss << std::setw(4) << ((ms >> 16) & 0xFFFF);
    ss << "-4";
    ss << std::setw(3) << (ms & 0xFFF);
    ss << "-";
    for (int i = 0; i < 4; i++) ss << std::hex << dis(gen);
    ss << "-";
    for (int i = 0; i < 12; i++) ss << std::hex << dis(gen);
    return ss.str();
}

std::string AsyncQueue::submitRequest(const std::string& sql, const std::string& currentDb) {
    std::lock_guard<std::mutex> lock(mutex_);
    AsyncRequest req;
    req.requestId = generateGuid();
    req.sql = sql;
    req.status = "pending";
    req.createdAt = std::chrono::system_clock::now();
    
    std::string cleanDb = currentDb;
    while (!cleanDb.empty() && cleanDb.front() == ' ') cleanDb.erase(0,1);
    while (!cleanDb.empty() && cleanDb.back() == ' ') cleanDb.pop_back();
    req.result = "__DB__ " + cleanDb;
    
    requests_[req.requestId] = req;
    pendingQueue_.push(req.requestId);
    std::cout << "[Async] Submitted: " << req.requestId << " -> " << sql << " (db=" << cleanDb << ")" << std::endl;
    cv_.notify_one();
    return req.requestId;
}

AsyncRequest AsyncQueue::getRequestStatus(const std::string& requestId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = requests_.find(requestId);
    if (it == requests_.end()) {
        AsyncRequest notFound;
        notFound.requestId = requestId;
        notFound.status = "not_found";
        return notFound;
    }
    return it->second;
}

void AsyncQueue::completeRequest(const std::string& requestId, const std::string& result, bool hasError) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = requests_.find(requestId);
    if (it == requests_.end()) return;
    it->second.status = hasError ? "failed" : "completed";
    it->second.result = result;
    if (hasError) it->second.error = result;
    it->second.completedAt = std::chrono::system_clock::now();
    std::cout << "[Async] Completed: " << requestId << std::endl;
}

void AsyncQueue::setCurrentDatabase(const std::string& dbName) {
    std::lock_guard<std::mutex> lock(mutex_);
    g_currentDbForAsync = dbName;
    std::cout << "[Async] Current database set to: " << dbName << std::endl;
}

void AsyncQueue::loadData(const std::string& dataDir) {
    Storage storage(dataDir);
    storage.loadAll(g_asyncDbms);
    std::cout << "[Async] Loaded data from " << dataDir << std::endl;
}

void AsyncQueue::start() {
    if (running_) return;
    running_ = true;
    workerThread_ = std::thread(&AsyncQueue::workerLoop, this);
    std::cout << "[Async] Queue started" << std::endl;
}

void AsyncQueue::stop() {
    running_ = false;
    cv_.notify_all();
    if (workerThread_.joinable()) workerThread_.join();
    std::cout << "[Async] Queue stopped" << std::endl;
}

void AsyncQueue::workerLoop() {
    while (running_) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return !pendingQueue_.empty() || !running_; });
        if (!running_) break;
        if (pendingQueue_.empty()) continue;
        
        std::string requestId = pendingQueue_.front();
        pendingQueue_.pop();
        std::string sql = requests_[requestId].sql;
        std::string dbName;
        if (requests_[requestId].result.find("__DB__ ") == 0) {
            dbName = requests_[requestId].result.substr(6);
        }
        lock.unlock();
        
        std::cout << "[Async] Processing: " << requestId << " -> " << sql << " (db=" << dbName << ")" << std::endl;
        std::string result;
        bool hasError = false;
        try {
            std::string cleanDb = dbName;
            while (!cleanDb.empty() && cleanDb.front() == ' ') cleanDb.erase(0,1);
            while (!cleanDb.empty() && cleanDb.back() == ' ') cleanDb.pop_back();
            if (!cleanDb.empty()) {
                g_asyncDbms.useDatabase(cleanDb);
                std::cout << "[Async] Using database: '" << cleanDb << "'" << std::endl;
            }
            Lexer lexer(sql);
            auto tokens = lexer.tokenize();
            Parser parser(std::move(tokens));
            auto ast = parser.parse();
            result = g_asyncExecutor.execute(*ast);
        } catch (const std::exception& e) {
            result = e.what();
            hasError = true;
        }
        completeRequest(requestId, result, hasError);
        lock.lock();
    }
}