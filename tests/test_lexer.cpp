#include "../include/lexer.hpp"
#include <iostream>

static int passed = 0;
static int failed = 0;

#define CHECK(expr)                                                         \
    do {                                                                    \
        if (expr) {                                                         \
            ++passed;                                                       \
        } else {                                                            \
            ++failed;                                                       \
            std::cerr << "FAIL: " << #expr << " (" << __FILE__             \
                      << ":" << __LINE__ << ")\n";                         \
        }                                                                   \
    } while (0)

static std::vector<Token> lex(const std::string& input) {
    return Lexer(input).tokenize();
}

void test_empty() {
    auto tokens = lex("");
    CHECK(tokens.size() == 1);
    CHECK(tokens[0].type == TokenType::END_OF_FILE);
}

void test_keywords_case_insensitive() {
    CHECK(lex("SELECT")[0].type == TokenType::KW_SELECT);
    CHECK(lex("select")[0].type == TokenType::KW_SELECT);
    CHECK(lex("Select")[0].type == TokenType::KW_SELECT);
}

void test_all_keywords() {
    auto tokens = lex("SELECT FROM WHERE INSERT INTO VALUES UPDATE SET "
                      "DELETE CREATE DROP TABLE DATABASE USE AS "
                      "AND OR NOT BETWEEN LIKE NULL INT STRING "
                      "INDEXED DEFAULT SUM COUNT AVG");
    CHECK(tokens[0].type  == TokenType::KW_SELECT);
    CHECK(tokens[1].type  == TokenType::KW_FROM);
    CHECK(tokens[2].type  == TokenType::KW_WHERE);
    CHECK(tokens[3].type  == TokenType::KW_INSERT);
    CHECK(tokens[4].type  == TokenType::KW_INTO);
    CHECK(tokens[5].type  == TokenType::KW_VALUES);
    CHECK(tokens[6].type  == TokenType::KW_UPDATE);
    CHECK(tokens[7].type  == TokenType::KW_SET);
    CHECK(tokens[8].type  == TokenType::KW_DELETE);
    CHECK(tokens[9].type  == TokenType::KW_CREATE);
    CHECK(tokens[10].type == TokenType::KW_DROP);
    CHECK(tokens[11].type == TokenType::KW_TABLE);
    CHECK(tokens[12].type == TokenType::KW_DATABASE);
    CHECK(tokens[13].type == TokenType::KW_USE);
    CHECK(tokens[14].type == TokenType::KW_AS);
    CHECK(tokens[15].type == TokenType::KW_AND);
    CHECK(tokens[16].type == TokenType::KW_OR);
    CHECK(tokens[17].type == TokenType::KW_NOT);
    CHECK(tokens[18].type == TokenType::KW_BETWEEN);
    CHECK(tokens[19].type == TokenType::KW_LIKE);
    CHECK(tokens[20].type == TokenType::KW_NULL);
    CHECK(tokens[21].type == TokenType::KW_INT);
    CHECK(tokens[22].type == TokenType::KW_STRING);
    CHECK(tokens[23].type == TokenType::KW_INDEXED);
    CHECK(tokens[24].type == TokenType::KW_DEFAULT);
    CHECK(tokens[25].type == TokenType::KW_SUM);
    CHECK(tokens[26].type == TokenType::KW_COUNT);
    CHECK(tokens[27].type == TokenType::KW_AVG);
}

void test_not_null_keyword() {
    auto tokens = lex("NOT_NULL");
    CHECK(tokens[0].type == TokenType::KW_NOT_NULL);
}

void test_identifier() {
    auto tokens = lex("users");
    CHECK(tokens[0].type   == TokenType::IDENTIFIER);
    CHECK(tokens[0].strVal == "users");
}

void test_identifier_with_digits_and_underscore() {
    auto tokens = lex("my_table_2");
    CHECK(tokens[0].type   == TokenType::IDENTIFIER);
    CHECK(tokens[0].strVal == "my_table_2");
}

void test_int_literal() {
    auto tokens = lex("42");
    CHECK(tokens[0].type   == TokenType::INT_LITERAL);
    CHECK(tokens[0].intVal == 42);
}

void test_int_literal_zero() {
    auto tokens = lex("0");
    CHECK(tokens[0].type   == TokenType::INT_LITERAL);
    CHECK(tokens[0].intVal == 0);
}

void test_str_literal() {
    auto tokens = lex("\"hello world\"");
    CHECK(tokens[0].type   == TokenType::STR_LITERAL);
    CHECK(tokens[0].strVal == "hello world");
}

void test_str_literal_escaped_quote() {
    auto tokens = lex("\"say \\\"hi\\\"\"");
    CHECK(tokens[0].type   == TokenType::STR_LITERAL);
    CHECK(tokens[0].strVal == "say \"hi\"");
}

void test_operators() {
    auto tokens = lex("== != < > <= >=");
    CHECK(tokens[0].type == TokenType::OP_EQ);
    CHECK(tokens[1].type == TokenType::OP_NEQ);
    CHECK(tokens[2].type == TokenType::OP_LT);
    CHECK(tokens[3].type == TokenType::OP_GT);
    CHECK(tokens[4].type == TokenType::OP_LEQ);
    CHECK(tokens[5].type == TokenType::OP_GEQ);
}

void test_symbols() {
    auto tokens = lex("( ) , ; . *");
    CHECK(tokens[0].type == TokenType::LPAREN);
    CHECK(tokens[1].type == TokenType::RPAREN);
    CHECK(tokens[2].type == TokenType::COMMA);
    CHECK(tokens[3].type == TokenType::SEMICOLON);
    CHECK(tokens[4].type == TokenType::DOT);
    CHECK(tokens[5].type == TokenType::STAR);
}

void test_db_table_ref() {
    auto tokens = lex("mydb.users");
    CHECK(tokens[0].type   == TokenType::IDENTIFIER);
    CHECK(tokens[0].strVal == "mydb");
    CHECK(tokens[1].type   == TokenType::DOT);
    CHECK(tokens[2].type   == TokenType::IDENTIFIER);
    CHECK(tokens[2].strVal == "users");
}

void test_select_star() {
    auto tokens = lex("SELECT * FROM users;");
    CHECK(tokens[0].type   == TokenType::KW_SELECT);
    CHECK(tokens[1].type   == TokenType::STAR);
    CHECK(tokens[2].type   == TokenType::KW_FROM);
    CHECK(tokens[3].type   == TokenType::IDENTIFIER);
    CHECK(tokens[3].strVal == "users");
    CHECK(tokens[4].type   == TokenType::SEMICOLON);
    CHECK(tokens[5].type   == TokenType::END_OF_FILE);
}

void test_create_table() {
    auto tokens = lex("CREATE TABLE users (id INT NOT_NULL, name STRING);");
    CHECK(tokens[0].type  == TokenType::KW_CREATE);
    CHECK(tokens[1].type  == TokenType::KW_TABLE);
    CHECK(tokens[2].type  == TokenType::IDENTIFIER);
    CHECK(tokens[3].type  == TokenType::LPAREN);
    CHECK(tokens[4].type  == TokenType::IDENTIFIER);
    CHECK(tokens[5].type  == TokenType::KW_INT);
    CHECK(tokens[6].type  == TokenType::KW_NOT_NULL);
    CHECK(tokens[7].type  == TokenType::COMMA);
    CHECK(tokens[8].type  == TokenType::IDENTIFIER);
    CHECK(tokens[9].type  == TokenType::KW_STRING);
    CHECK(tokens[10].type == TokenType::RPAREN);
    CHECK(tokens[11].type == TokenType::SEMICOLON);
}

void test_where_condition() {
    auto tokens = lex("WHERE id == 1 AND name != \"Bob\"");
    CHECK(tokens[0].type   == TokenType::KW_WHERE);
    CHECK(tokens[1].type   == TokenType::IDENTIFIER);
    CHECK(tokens[1].strVal == "id");
    CHECK(tokens[2].type   == TokenType::OP_EQ);
    CHECK(tokens[3].type   == TokenType::INT_LITERAL);
    CHECK(tokens[3].intVal == 1);
    CHECK(tokens[4].type   == TokenType::KW_AND);
    CHECK(tokens[5].type   == TokenType::IDENTIFIER);
    CHECK(tokens[5].strVal == "name");
    CHECK(tokens[6].type   == TokenType::OP_NEQ);
    CHECK(tokens[7].type   == TokenType::STR_LITERAL);
    CHECK(tokens[7].strVal == "Bob");
}

void test_multiline_input() {
    auto tokens = lex("SELECT *\nFROM users\nWHERE id == 1;");
    CHECK(tokens[0].type == TokenType::KW_SELECT);
    CHECK(tokens[1].type == TokenType::STAR);
    CHECK(tokens[2].type == TokenType::KW_FROM);
    CHECK(tokens[3].line == 2);
}

void test_unknown_char_throws() {
    bool threw = false;
    try { lex("@"); } catch (const LexerError&) { threw = true; }
    CHECK(threw);
}

void test_unclosed_string_throws() {
    bool threw = false;
    try { lex("\"unclosed"); } catch (const LexerError&) { threw = true; }
    CHECK(threw);
}

void test_single_eq_throws() {
    bool threw = false;
    try { lex("="); } catch (const LexerError&) { threw = true; }
    CHECK(threw);
}

int main() {
    test_empty();
    test_keywords_case_insensitive();
    test_all_keywords();
    test_not_null_keyword();
    test_identifier();
    test_identifier_with_digits_and_underscore();
    test_int_literal();
    test_int_literal_zero();
    test_str_literal();
    test_str_literal_escaped_quote();
    test_operators();
    test_symbols();
    test_db_table_ref();
    test_select_star();
    test_create_table();
    test_where_condition();
    test_multiline_input();
    test_unknown_char_throws();
    test_unclosed_string_throws();
    test_single_eq_throws();

    std::cout << "\nРезультат: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
