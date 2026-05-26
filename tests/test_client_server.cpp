#include "network/protocol.hpp"
#include <iostream>
#include <cstring>

static int passed = 0;
static int failed = 0;
#define CHECK(e) do { if (e) ++passed; else { ++failed; \
    std::cerr << "FAIL: " << #e << " (" << __LINE__ << ")\n"; } } while (0)

void test_protocol_serialization() {
    std::cout << "\n=== Testing Protocol Serialization ===\n";
    
    // Тест 1: QUERY сообщение
    network::Message query(network::MessageType::QUERY, 123);
    std::string sql = "SELECT * FROM users;";
    query.payload.assign(sql.begin(), sql.end());
    
    auto data = network::Protocol::serialize(query);
    auto decoded = network::Protocol::deserialize(data);
    
    CHECK(decoded.type == network::MessageType::QUERY);
    CHECK(decoded.messageId == 123);
    CHECK(decoded.payload.size() == sql.size());
    CHECK(memcmp(decoded.payload.data(), sql.data(), sql.size()) == 0);
    
    // Тест 2: RESULT сообщение
    network::Message result(network::MessageType::RESULT, 456);
    std::string json = "[{\"id\":1,\"name\":\"alice\"}]";
    result.payload.assign(json.begin(), json.end());
    
    data = network::Protocol::serialize(result);
    decoded = network::Protocol::deserialize(data);
    
    CHECK(decoded.type == network::MessageType::RESULT);
    CHECK(decoded.messageId == 456);
    CHECK(decoded.payload.size() == json.size());
    CHECK(memcmp(decoded.payload.data(), json.data(), json.size()) == 0);
    
    // Тест 3: ERROR сообщение
    network::Message error(network::MessageType::ERROR, 789);
    std::string err_msg = "Table not found";
    error.payload.assign(err_msg.begin(), err_msg.end());
    
    data = network::Protocol::serialize(error);
    decoded = network::Protocol::deserialize(data);
    
    CHECK(decoded.type == network::MessageType::ERROR);
    CHECK(decoded.messageId == 789);
    CHECK(std::string(decoded.payload.begin(), decoded.payload.end()) == err_msg);
}

void test_protocol_edge_cases() {
    std::cout << "\n=== Testing Protocol Edge Cases ===\n";
    
    // Пустой payload
    network::Message empty(network::MessageType::PING, 1);
    auto data = network::Protocol::serialize(empty);
    auto decoded = network::Protocol::deserialize(data);
    
    CHECK(decoded.type == network::MessageType::PING);
    CHECK(decoded.messageId == 1);
    CHECK(decoded.payload.empty());
    
    // Большой payload
    network::Message big(network::MessageType::QUERY, 2);
    std::string big_sql(10000, 'x');
    big.payload.assign(big_sql.begin(), big_sql.end());
    
    data = network::Protocol::serialize(big);
    decoded = network::Protocol::deserialize(data);
    
    CHECK(decoded.payload.size() == 10000);
}

int main() {
    std::cout << "========================================\n";
    std::cout << "Client-Server Protocol Tests\n";
    std::cout << "(No server required - tests only protocol)\n";
    std::cout << "========================================\n";
    
    test_protocol_serialization();
    test_protocol_edge_cases();
    
    std::cout << "\n========================================\n";
    std::cout << "Results: " << passed << " passed, " << failed << " failed\n";
    std::cout << "========================================\n";
    
    return failed == 0 ? 0 : 1;
}