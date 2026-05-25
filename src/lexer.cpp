#include "../include/lexer.hpp"
#include <cctype>
#include <algorithm>
#include <unordered_map>

Lexer::Lexer(const std::string& input)
    : input_(input), pos_(0), line_(1) {}

char Lexer::current() const {
    if (pos_ >= input_.size()) return '\0';
    return input_[pos_];
}

char Lexer::peek(std::size_t offset) const {
    if (pos_ + offset >= input_.size()) return '\0';
    return input_[pos_ + offset];
}

void Lexer::advance() {
    if (pos_ < input_.size()) {
        if (input_[pos_] == '\n') ++line_;
        ++pos_;
    }
}

void Lexer::skipWhitespace() {
    while (pos_ < input_.size() && std::isspace(static_cast<unsigned char>(current()))) {
        advance();
    }
}

Token Lexer::readIdentifierOrKeyword() {
    std::size_t startLine = line_;
    std::string word;
    while (pos_ < input_.size() &&
           (std::isalnum(static_cast<unsigned char>(current())) || current() == '_')) {
        word += current();
        advance();
    }

    std::string upper = word;
    std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);

    if (upper == "NOT") {
        std::size_t savedPos  = pos_;
        std::size_t savedLine = line_;
        skipWhitespace();
        if (current() == '_') {
            std::string rest;
            std::size_t tmpPos = pos_;
            while (tmpPos < input_.size() &&
                   (std::isalnum(static_cast<unsigned char>(input_[tmpPos])) ||
                    input_[tmpPos] == '_')) {
                rest += input_[tmpPos++];
            }
            std::string restUpper = rest;
            std::transform(restUpper.begin(), restUpper.end(), restUpper.begin(), ::toupper);
            if (restUpper == "_NULL") {
                pos_ = tmpPos;
                return Token{TokenType::KW_NOT_NULL, "", 0, startLine};
            }
        }
        pos_  = savedPos;
        line_ = savedLine;
    }

    if (isKeyword(upper)) {
        return Token{keywordType(upper), "", 0, startLine};
    }

    return Token{TokenType::IDENTIFIER, word, 0, startLine};
}

Token Lexer::readIntLiteral() {
    std::size_t startLine = line_;
    std::string digits;
    while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(current()))) {
        digits += current();
        advance();
    }
    return Token{TokenType::INT_LITERAL, "", std::stoi(digits), startLine};
}

Token Lexer::readStrLiteral() {
    std::size_t startLine = line_;
    advance();
    std::string value;
    while (pos_ < input_.size() && current() != '"') {
        if (current() == '\n') {
            throw LexerError("Незакрытый строковый литерал на строке " +
                             std::to_string(startLine));
        }
        if (current() == '\\' && peek() == '"') {
            value += '"';
            advance(); advance();
        } else {
            value += current();
            advance();
        }
    }
    if (current() != '"') {
        throw LexerError("Незакрытый строковый литерал на строке " +
                         std::to_string(startLine));
    }
    advance();
    return Token{TokenType::STR_LITERAL, value, 0, startLine};
}

Token Lexer::readOperatorOrSymbol() {
    std::size_t startLine = line_;
    char c = current();
    advance();

    switch (c) {
        case '(': return Token{TokenType::LPAREN,    "", 0, startLine};
        case ')': return Token{TokenType::RPAREN,    "", 0, startLine};
        case ',': return Token{TokenType::COMMA,     "", 0, startLine};
        case ';': return Token{TokenType::SEMICOLON, "", 0, startLine};
        case '.': return Token{TokenType::DOT,       "", 0, startLine};
        case '*': return Token{TokenType::STAR,      "", 0, startLine};
        case '<':
            if (current() == '=') { advance(); return Token{TokenType::OP_LEQ, "", 0, startLine}; }
            return Token{TokenType::OP_LT, "", 0, startLine};
        case '>':
            if (current() == '=') { advance(); return Token{TokenType::OP_GEQ, "", 0, startLine}; }
            return Token{TokenType::OP_GT, "", 0, startLine};
        case '=':
            if (current() == '=') { advance(); return Token{TokenType::OP_EQ, "", 0, startLine}; }
            throw LexerError("Ожидалось '==' на строке " + std::to_string(startLine));
        case '!':
            if (current() == '=') { advance(); return Token{TokenType::OP_NEQ, "", 0, startLine}; }
            throw LexerError("Ожидалось '!=' на строке " + std::to_string(startLine));
        default:
            throw LexerError(std::string("Неизвестный символ '") + c +
                             "' на строке " + std::to_string(startLine));
    }
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    while (true) {
        skipWhitespace();
        if (pos_ >= input_.size()) {
            tokens.push_back(Token{TokenType::END_OF_FILE, "", 0, line_});
            break;
        }
        char c = current();
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            tokens.push_back(readIdentifierOrKeyword());
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            tokens.push_back(readIntLiteral());
        } else if (c == '"') {
            tokens.push_back(readStrLiteral());
        } else {
            tokens.push_back(readOperatorOrSymbol());
        }
    }
    return tokens;
}

bool Lexer::isKeyword(const std::string& upper) {
    static const std::unordered_map<std::string, TokenType> kw = {
        {"SELECT",   TokenType::KW_SELECT},   {"FROM",     TokenType::KW_FROM},
        {"WHERE",    TokenType::KW_WHERE},    {"INSERT",   TokenType::KW_INSERT},
        {"INTO",     TokenType::KW_INTO},     {"VALUES",   TokenType::KW_VALUES},
        {"VALUE",    TokenType::KW_VALUE},    {"UPDATE",   TokenType::KW_UPDATE},
        {"SET",      TokenType::KW_SET},      {"DELETE",   TokenType::KW_DELETE},
        {"CREATE",   TokenType::KW_CREATE},   {"DROP",     TokenType::KW_DROP},
        {"TABLE",    TokenType::KW_TABLE},    {"DATABASE", TokenType::KW_DATABASE},
        {"USE",      TokenType::KW_USE},      {"AS",       TokenType::KW_AS},
        {"AND",      TokenType::KW_AND},      {"OR",       TokenType::KW_OR},
        {"NOT",      TokenType::KW_NOT},      {"BETWEEN",  TokenType::KW_BETWEEN},
        {"LIKE",     TokenType::KW_LIKE},     {"NULL",     TokenType::KW_NULL},
        {"INT",      TokenType::KW_INT},      {"STRING",   TokenType::KW_STRING},
        {"INDEXED",  TokenType::KW_INDEXED},  {"DEFAULT",  TokenType::KW_DEFAULT},
        {"SUM",      TokenType::KW_SUM},      {"COUNT",    TokenType::KW_COUNT},
        {"AVG",      TokenType::KW_AVG},      {"REVERT",   TokenType::KW_REVERT},
    };
    return kw.count(upper) > 0;
}

TokenType Lexer::keywordType(const std::string& upper) {
    static const std::unordered_map<std::string, TokenType> kw = {
        {"SELECT",   TokenType::KW_SELECT},   {"FROM",     TokenType::KW_FROM},
        {"WHERE",    TokenType::KW_WHERE},    {"INSERT",   TokenType::KW_INSERT},
        {"INTO",     TokenType::KW_INTO},     {"VALUES",   TokenType::KW_VALUES},
        {"VALUE",    TokenType::KW_VALUE},    {"UPDATE",   TokenType::KW_UPDATE},
        {"SET",      TokenType::KW_SET},      {"DELETE",   TokenType::KW_DELETE},
        {"CREATE",   TokenType::KW_CREATE},   {"DROP",     TokenType::KW_DROP},
        {"TABLE",    TokenType::KW_TABLE},    {"DATABASE", TokenType::KW_DATABASE},
        {"USE",      TokenType::KW_USE},      {"AS",       TokenType::KW_AS},
        {"AND",      TokenType::KW_AND},      {"OR",       TokenType::KW_OR},
        {"NOT",      TokenType::KW_NOT},      {"BETWEEN",  TokenType::KW_BETWEEN},
        {"LIKE",     TokenType::KW_LIKE},     {"NULL",     TokenType::KW_NULL},
        {"INT",      TokenType::KW_INT},      {"STRING",   TokenType::KW_STRING},
        {"INDEXED",  TokenType::KW_INDEXED},  {"DEFAULT",  TokenType::KW_DEFAULT},
        {"SUM",      TokenType::KW_SUM},      {"COUNT",    TokenType::KW_COUNT},
        {"AVG",      TokenType::KW_AVG},      {"REVERT",   TokenType::KW_REVERT},
    };
    return kw.at(upper);
}
