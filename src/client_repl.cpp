#include "network/client.hpp"

#include <iostream>
#include <string>
#include <vector>
#include <cctype>
#include <algorithm>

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

static void runInteractive(network::Client& client) {
    std::cout << "DBMS Client connected to server.\n";
    std::cout << "Type SQL commands, end each with ';'.\n";
    std::cout << "Async commands: ASYNC <sql> - execute asynchronously\n";
    std::cout << "Status check: STATUS <request_id> - get async result\n";
    std::cout << "Type '\\q' or press Ctrl+D to exit.\n\n";
    
    std::string buffer;
    while (true) {
        std::cout << (buffer.empty() ? "dbms> " : "    > ");
        std::cout.flush();
        
        std::string line;
        if (!std::getline(std::cin, line)) {
            if (!buffer.empty()) {
                std::cout << std::endl;
                for (const auto& cmd : splitBySemicolon(buffer)) {
                    if (hasNonWhitespace(cmd)) {
                        try {
                            // Проверка на асинхронные команды
                            if (isAsyncCommand(cmd)) {
                                std::string sql = cmd.substr(6);
                                if (sql.empty()) {
                                    std::cout << "ERROR: ASYNC requires SQL command" << std::endl;
                                } else {
                                    std::string requestId = client.execute("__ASYNC__ " + sql);
                                    std::cout << "Request ID: " << requestId << std::endl;
                                }
                            } else if (isStatusCommand(cmd)) {
                                std::string requestId = cmd.substr(7);
                                if (requestId.empty()) {
                                    std::cout << "ERROR: STATUS requires request ID" << std::endl;
                                } else {
                                    std::string result = client.execute("__STATUS__ " + requestId);
                                    std::cout << result << std::endl;
                                }
                            } else {
                                std::string result = client.execute(cmd);
                                std::cout << result << std::endl;
                            }
                        } catch (const std::exception& e) {
                            std::cout << "ERROR: " << e.what() << std::endl;
                        }
                    }
                }
            }
            std::cout << "\nBye!\n";
            break;
        }
        
        if (line == "\\q") {
            std::cout << "Bye!\n";
            break;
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
                if (hasNonWhitespace(cmd)) {
                    try {
                        // Проверка на асинхронные команды
                        if (isAsyncCommand(cmd)) {
                            std::string sql = cmd.substr(6);
                            if (sql.empty()) {
                                std::cout << "ERROR: ASYNC requires SQL command" << std::endl;
                            } else {
                                std::string requestId = client.execute("__ASYNC__ " + sql);
                                std::cout << "Request ID: " << requestId << std::endl;
                            }
                        } else if (isStatusCommand(cmd)) {
                            std::string requestId = cmd.substr(7);
                            if (requestId.empty()) {
                                std::cout << "ERROR: STATUS requires request ID" << std::endl;
                            } else {
                                std::string result = client.execute("__STATUS__ " + requestId);
                                std::cout << result << std::endl;
                            }
                        } else {
                            std::string result = client.execute(cmd);
                            std::cout << result << std::endl;
                        }
                    } catch (const std::exception& e) {
                        std::cout << "ERROR: " << e.what() << std::endl;
                    }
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
        if (!client.connect(host, port)) {
            std::cerr << "Failed to connect to " << host << ":" << port << std::endl;
            return 1;
        }
        
        runInteractive(client);
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}