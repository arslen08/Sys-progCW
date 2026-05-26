#include "../include/telemetry.hpp"
#include <iostream>
#include <sstream>

Telemetry& Telemetry::instance() {
    static Telemetry inst;
    return inst;
}

void Telemetry::recordQuery(double latencyMs, bool hasError) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    Sample s;
    s.timestamp = std::chrono::steady_clock::now();
    s.latencyMs = latencyMs;
    s.hasError = hasError;
    
    samples_.push_back(s);
    totalQueries_++;
    if (hasError) totalErrors_++;
}

void Telemetry::recordError() {
    recordQuery(0, true);
}

void Telemetry::start() {
    if (running_) return;
    running_ = true;
    workerThread_ = std::thread(&Telemetry::workerLoop, this);
}

void Telemetry::stop() {
    running_ = false;
    if (workerThread_.joinable()) {
        workerThread_.join();
    }
}

void Telemetry::workerLoop() {
    while (running_) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        Metrics m = getMetrics();
        
        std::cout << "\033[2J\033[1;1H";
        std::cout << "========== TELEMETRY ==========\n";
        std::cout << "RPS (current):         " << m.currentRps << "\n";
        std::cout << "RPS (avg 10min):       " << m.avgRps10min << "\n";
        std::cout << "RPS (max 10min):       " << m.maxRps10min << "\n";
        std::cout << "Avg latency (10sec):   " << m.avgLatency10sec << " ms\n";
        std::cout << "Error rate (1min):     " << m.errorRate1min << "%\n";
        std::cout << "Total queries:         " << m.totalQueries << "\n";
        std::cout << "Total errors:          " << m.totalErrors << "\n";
        std::cout << "================================\n";
    }
}

void Telemetry::cleanOldSamples(std::chrono::steady_clock::time_point now) {
    auto cutoff10min = now - std::chrono::minutes(10);
    
    while (!samples_.empty() && samples_.front().timestamp < cutoff10min) {
        samples_.pop_front();
    }
}

double Telemetry::calculateRps(const std::deque<Sample>& samples,
                               std::chrono::steady_clock::time_point now,
                               std::chrono::seconds period) const {
    auto cutoff = now - period;
    long long count = 0;
    
    for (const auto& s : samples) {
        if (s.timestamp >= cutoff) {
            count++;
        }
    }
    
    return static_cast<double>(count) / period.count();
}

double Telemetry::calculateAvgLatency(const std::deque<Sample>& samples,
                                      std::chrono::steady_clock::time_point now,
                                      std::chrono::seconds period) const {
    auto cutoff = now - period;
    double sum = 0;
    long long count = 0;
    
    for (const auto& s : samples) {
        if (s.timestamp >= cutoff) {
            sum += s.latencyMs;
            count++;
        }
    }
    
    return count > 0 ? sum / count : 0;
}

double Telemetry::calculateErrorRate(const std::deque<Sample>& samples,
                                     std::chrono::steady_clock::time_point now,
                                     std::chrono::seconds period) const {
    auto cutoff = now - period;
    long long total = 0;
    long long errors = 0;
    
    for (const auto& s : samples) {
        if (s.timestamp >= cutoff) {
            total++;
            if (s.hasError) errors++;
        }
    }
    
    return total > 0 ? (static_cast<double>(errors) / total) * 100 : 0;
}

Metrics Telemetry::getMetrics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto now = std::chrono::steady_clock::now();
    
    // Из-за const_cast, но это нормально для mutable контейнера
    const_cast<Telemetry*>(this)->cleanOldSamples(now);
    
    Metrics m;
    m.totalQueries = totalQueries_.load();
    m.totalErrors = totalErrors_.load();
    
    m.currentRps = calculateRps(samples_, now, std::chrono::seconds(5));
    
    auto cutoff10min = now - std::chrono::minutes(10);
    std::deque<Sample> samples10min;
    for (const auto& s : samples_) {
        if (s.timestamp >= cutoff10min) {
            samples10min.push_back(s);
        }
    }
    
    double maxRps = 0;
    for (size_t i = 0; i < samples10min.size(); ++i) {
        auto windowStart = samples10min[i].timestamp;
        auto windowEnd = windowStart + std::chrono::seconds(10);
        long long count = 0;
        for (size_t j = i; j < samples10min.size(); ++j) {
            if (samples10min[j].timestamp < windowEnd) {
                count++;
            } else {
                break;
            }
        }
        double rps = count / 10.0;
        if (rps > maxRps) maxRps = rps;
    }
    
    m.maxRps10min = maxRps;
    m.avgRps10min = calculateRps(samples10min, now, std::chrono::minutes(10));
    m.avgLatency10sec = calculateAvgLatency(samples_, now, std::chrono::seconds(10));
    m.errorRate1min = calculateErrorRate(samples_, now, std::chrono::minutes(1));
    
    return m;
}

std::string Telemetry::getMetricsJson() const {
    Metrics m = getMetrics();
    
    std::ostringstream oss;
    oss << "{"
        << "\"current_rps\":" << m.currentRps << ","
        << "\"avg_rps_10min\":" << m.avgRps10min << ","
        << "\"max_rps_10min\":" << m.maxRps10min << ","
        << "\"avg_latency_10sec\":" << m.avgLatency10sec << ","
        << "\"error_rate_1min\":" << m.errorRate1min << ","
        << "\"total_queries\":" << m.totalQueries << ","
        << "\"total_errors\":" << m.totalErrors
        << "}";
    
    return oss.str();
}