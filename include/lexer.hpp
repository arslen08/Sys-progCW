#pragma once
#include <string>
#include <vector>
#include <stdexcept>

enum class TokenType {
    KW_SELECT, KW_FROM, KW_WHERE, KW_INSERT, KW_INTO, KW_VALUES,
    KW_UPDATE, KW_SET, KW_DELETE, KW_CREATE, KW_DROP, KW_TABLE,
    KW_DATABASE, KW_USE, KW_AS, KW_AND, KW_OR, KW_NOT,
    KW_BETWEEN, KW_LIKE, KW_NULL, KW_INT, KW_STRING,
    KW_NOT_NULL, KW_INDEXED, KW_DEFAULT, KW_VALUE,
    KW_SUM, KW_COUNT, KW_AVG,
    KW_REVERT,

    OP_EQ, OP_NEQ, OP_LT, OP_GT, OP_LEQ, OP_GEQ,

    LPAREN, RPAREN, COMMA, SEMICOLON, DOT, STAR,

    INT_LITERAL, STR_LITERAL, IDENTIFIER,

    END_OF_FILE
};

struct Token {
    TokenType   type;
    std::string strVal;
    int         intVal;
    std::size_t line;
};

class LexerError : public std::runtime_error {
public:
    explicit LexerError(const std::string& msg) : std::runtime_error(msg) {}
};

class Lexer {
public:
    explicit Lexer(const std::string& input);
    std::vector<Token> tokenize();

private:
    std::string input_;
    std::size_t pos_;
    std::size_t line_;

    char  current() const;
    char  peek(std::size_t offset = 1) const;
    void  advance();
    void  skipWhitespace();
    Token readIdentifierOrKeyword();
    Token readIntLiteral();
    Token readStrLiteral();
    Token readOperatorOrSymbol();

    static TokenType keywordType(const std::string& upper);
    static bool      isKeyword(const std::string& upper);
};
