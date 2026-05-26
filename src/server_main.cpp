#include "network/server.hpp"
#include <iostream>
#include <signal.h>
#include <cstdlib>

static network::Server* g_server = nullptr;

void signalHandler(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        std::cout << "\nShutting down..." << std::endl;
        if (g_server) {
            g_server->stop();
        }
        exit(0);
    }
}

int main(int argc, char* argv[]) {
    uint16_t port = 5432;
    std::string dataDir = "./data";
    std::string journalFile = "./logs/journal.bin";
    
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            port = static_cast<uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--data-dir" && i + 1 < argc) {
            dataDir = argv[++i];
        } else if (arg == "--journal" && i + 1 < argc) {
            journalFile = argv[++i];
        } else if (arg == "--help") {
            std::cout << "Usage: " << argv[0] << " [options]\n"
                      << "Options:\n"
                      << "  --port PORT        Server port (default: 5432)\n"
                      << "  --data-dir DIR     Data directory (default: ./data)\n"
                      << "  --journal FILE     Journal file (default: ./logs/journal.bin)\n"
                      << "  --help            Show this help\n";
            return 0;
        }
    }
    
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    try {
        network::Server server(port, dataDir, journalFile);
        g_server = &server;
        server.start();
        
        while (server.isRunning()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}