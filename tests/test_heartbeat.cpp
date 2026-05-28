#include "../include/network/client.hpp"
#include <iostream>
#include <chrono>
#include <thread>

static int passed = 0;
static int failed = 0;

#define CHECK(expr) \
    do { if (expr) { ++passed; } else { ++failed; std::cerr << "FAIL: " << #expr << "\n"; } } while (0)

int main() {
    std::cout << "Heartbeat Tests\n";
    std::cout << "===============\n";
    
    network::Client client;
    
    CHECK(!client.ping());
    std::cout << "Ping without connection returns false - OK\n";
    
    std::cout << "\nAttempting to connect to localhost:5432...\n";
    
    if (client.connect("localhost", 5432)) {
        std::cout << "Connected successfully\n";
        
        CHECK(client.ping());
        std::cout << "Ping successful\n";
        
        CHECK(client.ping());
        std::cout << "Second ping successful\n";
        
        client.disconnect();
        CHECK(!client.ping());
        std::cout << "Ping after disconnect fails correctly\n";
    } else {
        std::cout << "Skipping ping tests - server not running\n";
        std::cout << "Start server with: ./dbms_server\n";
    }
    
    std::cout << "\nResults: " << passed << " passed, " << failed << " failed\n";
    
    return failed == 0 ? 0 : 1;
}