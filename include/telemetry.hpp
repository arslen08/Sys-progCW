#pragma once

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

struct Metrics {
    double currentRps;
    double avgRps10min;
    double maxRps10min;
    double avgLatency10sec;
    double errorRate1min;
    long long totalQueries;
    long long totalErrors;
};

class Telemetry {
public:
    static Telemetry& instance();
    
    void recordQuery(double latencyMs, bool hasError);
    void recordError();
    
    Metrics getMetrics() const;
    std::string getMetricsJson() const;
    
    void start();
    void stop();
    
private:
    Telemetry() = default;
    
    struct Sample {
        std::chrono::steady_clock::time_point timestamp;
        double latencyMs;
        bool hasError;
    };
    
    mutable std::mutex mutex_;
    mutable std::deque<Sample> samples_;
    
    std::atomic<long long> totalQueries_{0};
    std::atomic<long long> totalErrors_{0};
    
    bool running_{false};
    std::thread workerThread_;
    
    void workerLoop();
    void cleanOldSamples(std::chrono::steady_clock::time_point now);
    
    double calculateRps(const std::deque<Sample>& samples, 
                        std::chrono::steady_clock::time_point now,
                        std::chrono::seconds period) const;
    double calculateAvgLatency(const std::deque<Sample>& samples,
                               std::chrono::steady_clock::time_point now,
                               std::chrono::seconds period) const;
    double calculateErrorRate(const std::deque<Sample>& samples,
                              std::chrono::steady_clock::time_point now,
                              std::chrono::seconds period) const;
};