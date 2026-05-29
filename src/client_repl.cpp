#include "network/client.hpp"

#include <iostream>
#include <string>
#include <vector>
#include <cctype>
#include <algorithm>
#include <chrono>
#include <thread>
#include <atomic>
#include <mutex>


static std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        start++;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        end--;
    }
    return s.substr(start, end - start);
}

static std::vector<std::string> splitBySemicolon(const std::string& text) {
    std::vector<std::string> commands;
    std::string current;
    bool inString = false;
    
    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c == '"') {
            inString = !inString;
            current += c;
        } else if (c == ';' && !inString) {
            std::string cmd = trim(current);
            if (!cmd.empty()) {
                commands.push_back(cmd);
            }
            current.clear();
        } else {
            current += c;
        }
    }
    
    std::string last = trim(current);
    if (!last.empty()) {
        commands.push_back(last);
    }
    
    return commands;
}

static bool hasNonWhitespace(const std::string& s) {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) return true;
    }
    return false;
}

static bool isAsyncCommand(const std::string& cmd) {
    std::string upper = cmd;
    std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);
    return upper == "ASYNC" || upper.find("ASYNC ") == 0;
}

static bool isStatusCommand(const std::string& cmd) {
    std::string upper = cmd;
    std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);
    return upper.find("STATUS ") == 0;
}

static void runInteractive(network::Client& client, const std::string& host, uint16_t port) {
    std::cout << "Type SQL commands, end each with ';'.\n";
    std::cout << "Async commands: ASYNC <sql> - execute asynchronously\n";
    std::cout << "Status check: STATUS <request_id> - get async result\n";
    std::cout << "Heartbeat commands: \\heartbeat on/off (default on)\n";
    std::cout << "Type '\\q' or press Ctrl+D to exit.\n\n";

    // Защищает client между основным потоком и потоком heartbeat.
    std::mutex client_mutex;
    std::atomic<bool> heartbeat_enabled{true};
    std::atomic<bool> shutdown{false};

    // Фоновый поток: каждые 5 секунд пингует сервер, при потере связи
    // пытается переподключиться (до 5 раз с паузой 2 секунды).
    std::thread heartbeat_thread([&]() {
        const int interval_seconds = 5;
        while (!shutdown.load()) {
            // Спим короткими интервалами по 200мс чтобы быстро среагировать
            // на shutdown при выходе из программы.
            for (int i = 0; i < interval_seconds * 5; ++i) {
                if (shutdown.load()) return;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
            if (!heartbeat_enabled.load()) continue;

            std::lock_guard<std::mutex> lock(client_mutex);
            if (!client.isConnected()) continue;

            try {
                if (!client.ping()) {
                    std::cout << "\n[WARN] Server not responding, reconnecting...\n";
                    std::cout.flush();
                    client.disconnect();
                    int retries = 0;
                    while (!client.reconnect()) {
                        if (retries >= 5) {
                            std::cout << "[ERROR] Failed to reconnect after 5 attempts\n";
                            std::cout.flush();
                            break;
                        }
                        std::cout << "[WARN] Reconnect failed, retrying in 2 seconds...\n";
                        std::cout.flush();
                        std::this_thread::sleep_for(std::chrono::seconds(2));
                        retries++;
                        if (shutdown.load()) return;
                    }
                    if (client.isConnected()) {
                        std::cout << "[INFO] Reconnected successfully.\ndbms> ";
                        std::cout.flush();
                    }
                }
            } catch (const std::exception& e) {
                std::cout << "\n[ERROR] Heartbeat failed: " << e.what() << "\n";
                std::cout.flush();
            }
        }
    });

    std::string buffer;
    while (true) {
        std::cout << (buffer.empty() ? "dbms> " : "    > ");
        std::cout.flush();

        std::string line;
        if (!std::getline(std::cin, line)) {
            std::cout << "\nBye!\n";
            break;
        }

        if (line == "\\q") {
            std::cout << "Bye!\n";
            break;
        }

        if (line == "\\heartbeat off") {
            heartbeat_enabled.store(false);
            std::cout << "Heartbeat disabled\n";
            continue;
        }

        if (line == "\\heartbeat on") {
            heartbeat_enabled.store(true);
            std::cout << "Heartbeat enabled\n";
            continue;
        }

        bool lineHasContent = hasNonWhitespace(line);
        if (lineHasContent || !buffer.empty()) {
            buffer += line;
            buffer += "\n";
        }

        while (true) {
            bool hasSemicolon = false;
            bool inStr = false;
            for (char c : buffer) {
                if (c == '"') inStr = !inStr;
                else if (c == ';' && !inStr) { hasSemicolon = true; break; }
            }
            if (!hasSemicolon) break;

            size_t lastSemi = std::string::npos;
            inStr = false;
            for (size_t i = 0; i < buffer.size(); ++i) {
                if (buffer[i] == '"') inStr = !inStr;
                else if (buffer[i] == ';' && !inStr) lastSemi = i;
            }

            std::string toExecute = buffer.substr(0, lastSemi + 1);
            std::string remainder = buffer.substr(lastSemi + 1);

            for (const auto& cmd : splitBySemicolon(toExecute)) {
                if (!hasNonWhitespace(cmd)) continue;
                std::lock_guard<std::mutex> lock(client_mutex);
                try {
                    if (!client.isConnected()) {
                        if (!client.reconnect()) {
                            std::cout << "ERROR: Not connected to server\n";
                            continue;
                        }
                    }
                    if (isAsyncCommand(cmd)) {
                        std::string sql = cmd.substr(6);
                        if (sql.empty()) {
                            std::cout << "ERROR: ASYNC requires SQL command\n";
                        } else {
                            std::string requestId = client.execute("__ASYNC__ " + sql);
                            std::cout << "Request ID: " << requestId << "\n";
                        }
                    } else if (isStatusCommand(cmd)) {
                        std::string requestId = cmd.substr(7);
                        if (requestId.empty()) {
                            std::cout << "ERROR: STATUS requires request ID\n";
                        } else {
                            std::string result = client.execute("__STATUS__ " + requestId);
                            std::cout << result << "\n";
                        }
                    } else {
                        std::string result = client.execute(cmd);
                        std::cout << result << "\n";
                    }
                } catch (const std::exception& e) {
                    std::cout << "ERROR: " << e.what() << "\n";
                }
            }

            size_t firstNonWs = 0;
            while (firstNonWs < remainder.size()) {
                char c = remainder[firstNonWs];
                if (!std::isspace(static_cast<unsigned char>(c))) break;
                ++firstNonWs;
            }
            buffer = remainder.substr(firstNonWs);
            break;
        }
    }

    // Корректно завершаем фоновый поток
    shutdown.store(true);
    if (heartbeat_thread.joinable()) {
        heartbeat_thread.join();
    }
}

int main(int argc, char* argv[]) {
    std::string host = "localhost";
    uint16_t port = 5432;
    
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--host" && i + 1 < argc) {
            host = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            port = static_cast<uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--help") {
            std::cout << "Usage: " << argv[0] << " [options]\n"
                      << "Options:\n"
                      << "  --host HOST    Server host (default: localhost)\n"
                      << "  --port PORT    Server port (default: 5432)\n"
                      << "  --help         Show this help\n";
            return 0;
        }
    }
    
    try {
        network::Client client;
        client.setHostPort(host, port);
        
        if (!client.connect(host, port)) {
            std::cerr << "Failed to connect to " << host << ":" << port << std::endl;
            std::cerr << "Starting in offline mode. Type '\\q' to exit.\n";
        }
        
        runInteractive(client, host, port);
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}