#pragma once
#include "ast.hpp"
#include "lexer.hpp"
#include "value.hpp"
#include <vector>
#include <stdexcept>

class ParseError : public std::runtime_error {
public:
    explicit ParseError(const std::string& msg) : std::runtime_error(msg) {}
};

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);
    NodePtr parse();

private:
    std::vector<Token> tokens_;
    std::size_t        pos_;

    Token&  peek(std::size_t offset = 0);
    Token   consume();
    Token   consume(TokenType expected);
    bool    check(TokenType type) const;
    bool    match(TokenType type);

    NodePtr parseStatement();
    NodePtr parseCreateDatabase();
    NodePtr parseDropDatabase();
    NodePtr parseUse();
    NodePtr parseCreateTable();
    NodePtr parseDropTable();
    NodePtr parseInsert();
    NodePtr parseUpdate();
    NodePtr parseDelete();
    NodePtr parseSelect();
    NodePtr parseRevert();

    TableRefNode     parseTableRef();
    ColumnDefNode    parseColumnDef();
    SelectColumnNode parseSelectColumn();

    NodePtr parseExpression();
    NodePtr parseAnd();
    NodePtr parsePrimary();
    NodePtr parseComparison();
    NodePtr parseValue();

    Value parseLiteralValue();
};
