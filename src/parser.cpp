#include "../include/parser.hpp"
#include "../include/string_pool.hpp"
#include <unordered_map>

Parser::Parser(std::vector<Token> tokens)
    : tokens_(std::move(tokens)), pos_(0) {}

Token& Parser::peek(std::size_t offset) {
    std::size_t idx = pos_ + offset;
    if (idx >= tokens_.size()) return tokens_.back();
    return tokens_[idx];
}

Token Parser::consume() {
    if (pos_ < tokens_.size()) return tokens_[pos_++];
    return tokens_.back();
}

Token Parser::consume(TokenType expected) {
    Token t = consume();
    if (t.type != expected) {
        throw ParseError("Неожиданный токен '" + t.strVal +
                         "' на строке " + std::to_string(t.line));
    }
    return t;
}

bool Parser::check(TokenType type) const {
    if (pos_ >= tokens_.size()) return false;
    return tokens_[pos_].type == type;
}

bool Parser::match(TokenType type) {
    if (check(type)) { ++pos_; return true; }
    return false;
}

NodePtr Parser::parse() {
    NodePtr stmt = parseStatement();
    // Точка с запятой опциональна — она разделитель команд,
    // а REPL уже режет по ней. Если осталась — съедаем.
    match(TokenType::SEMICOLON);
    return stmt;
}

NodePtr Parser::parseStatement() {
    Token& t = peek();
    switch (t.type) {
        case TokenType::KW_CREATE: {
            consume();
            if (check(TokenType::KW_DATABASE)) return parseCreateDatabase();
            if (check(TokenType::KW_TABLE))    return parseCreateTable();
            throw ParseError("Ожидалось DATABASE или TABLE после CREATE на строке " +
                             std::to_string(t.line));
        }
        case TokenType::KW_DROP: {
            consume();
            if (check(TokenType::KW_DATABASE)) return parseDropDatabase();
            if (check(TokenType::KW_TABLE))    return parseDropTable();
            throw ParseError("Ожидалось DATABASE или TABLE после DROP на строке " +
                             std::to_string(t.line));
        }
        case TokenType::KW_USE:    consume(); return parseUse();
        case TokenType::KW_INSERT: consume(); return parseInsert();
        case TokenType::KW_UPDATE: consume(); return parseUpdate();
        case TokenType::KW_DELETE: consume(); return parseDelete();
        case TokenType::KW_SELECT: consume(); return parseSelect();
        case TokenType::KW_REVERT: consume(); return parseRevert();
        default:
            throw ParseError("Неизвестная команда на строке " +
                             std::to_string(t.line));
    }
}

NodePtr Parser::parseCreateDatabase() {
    consume(TokenType::KW_DATABASE);
    Token name = consume(TokenType::IDENTIFIER);
    auto node  = std::make_unique<CreateDatabaseNode>();
    node->name = name.strVal;
    return node;
}

NodePtr Parser::parseDropDatabase() {
    consume(TokenType::KW_DATABASE);
    Token name = consume(TokenType::IDENTIFIER);
    auto node  = std::make_unique<DropDatabaseNode>();
    node->name = name.strVal;
    return node;
}

NodePtr Parser::parseUse() {
    Token name = consume(TokenType::IDENTIFIER);
    auto node  = std::make_unique<UseDatabaseNode>();
    node->name = name.strVal;
    return node;
}

TableRefNode Parser::parseTableRef() {
    TableRefNode ref;
    Token first = consume(TokenType::IDENTIFIER);
    if (match(TokenType::DOT)) {
        Token second = consume(TokenType::IDENTIFIER);
        ref.db       = first.strVal;
        ref.table    = second.strVal;
    } else {
        ref.table = first.strVal;
    }
    return ref;
}

ColumnDefNode Parser::parseColumnDef() {
    ColumnDefNode def;
    def.name = consume(TokenType::IDENTIFIER).strVal;

    if (check(TokenType::KW_INT)) {
        consume(); def.type = ColType::INT;
    } else if (check(TokenType::KW_STRING)) {
        consume(); def.type = ColType::STRING;
    } else {
        throw ParseError("Ожидался тип колонки INT или STRING на строке " +
                         std::to_string(peek().line));
    }

    while (check(TokenType::KW_NOT_NULL) ||
           check(TokenType::KW_INDEXED)  ||
           check(TokenType::KW_DEFAULT)) {
        if (match(TokenType::KW_NOT_NULL)) {
            def.notNull = true;
        } else if (match(TokenType::KW_INDEXED)) {
            def.indexed = true;
            def.notNull = true;
        } else if (match(TokenType::KW_DEFAULT)) {
            if (check(TokenType::INT_LITERAL)) {
                def.defaultValue = std::to_string(consume().intVal);
            } else if (check(TokenType::STR_LITERAL)) {
                def.defaultValue = consume().strVal;
            } else if (match(TokenType::KW_NULL)) {
                def.defaultValue = std::nullopt;
            } else {
                throw ParseError("Ожидалось значение после DEFAULT на строке " +
                                 std::to_string(peek().line));
            }
        }
    }
    return def;
}

NodePtr Parser::parseCreateTable() {
    consume(TokenType::KW_TABLE);
    auto node   = std::make_unique<CreateTableNode>();
    node->table = parseTableRef();
    consume(TokenType::LPAREN);
    node->columns.push_back(parseColumnDef());
    while (match(TokenType::COMMA)) {
        node->columns.push_back(parseColumnDef());
    }
    consume(TokenType::RPAREN);
    return node;
}

NodePtr Parser::parseDropTable() {
    consume(TokenType::KW_TABLE);
    auto node   = std::make_unique<DropTableNode>();
    node->table = parseTableRef();
    return node;
}

Value Parser::parseLiteralValue() {
    if (check(TokenType::INT_LITERAL)) {
        return Value::makeInt(consume().intVal);
    }
    if (check(TokenType::STR_LITERAL)) {
        return Value::makeString(consume().strVal);
    }
    if (match(TokenType::KW_NULL)) {
        return Value::makeNull();
    }
    throw ParseError("Ожидалось значение на строке " +
                     std::to_string(peek().line));
}

NodePtr Parser::parseInsert() {
    consume(TokenType::KW_INTO);
    auto node   = std::make_unique<InsertNode>();
    node->table = parseTableRef();

    consume(TokenType::LPAREN);
    node->columns.push_back(consume(TokenType::IDENTIFIER).strVal);
    while (match(TokenType::COMMA)) {
        node->columns.push_back(consume(TokenType::IDENTIFIER).strVal);
    }
    consume(TokenType::RPAREN);

    if (!match(TokenType::KW_VALUES) && !match(TokenType::KW_VALUE)) {
        throw ParseError("Ожидалось VALUES на строке " +
                         std::to_string(peek().line));
    }

    auto parseRow = [&]() {
        consume(TokenType::LPAREN);
        std::vector<Value> row;
        row.push_back(parseLiteralValue());
        while (match(TokenType::COMMA)) {
            row.push_back(parseLiteralValue());
        }
        consume(TokenType::RPAREN);
        return row;
    };

    node->rows.push_back(parseRow());
    while (match(TokenType::COMMA)) {
        node->rows.push_back(parseRow());
    }
    return node;
}

NodePtr Parser::parseUpdate() {
    auto node   = std::make_unique<UpdateNode>();
    node->table = parseTableRef();
    consume(TokenType::KW_SET);

    auto parseAssignment = [&]() {
        std::string col = consume(TokenType::IDENTIFIER).strVal;
        consume(TokenType::OP_EQ);
        node->assignments.emplace_back(col, parseValue());
    };

    parseAssignment();
    while (match(TokenType::COMMA)) parseAssignment();

    if (match(TokenType::KW_WHERE)) {
        node->where = parseExpression();
    }
    return node;
}

NodePtr Parser::parseDelete() {
    consume(TokenType::KW_FROM);
    auto node   = std::make_unique<DeleteNode>();
    node->table = parseTableRef();
    if (match(TokenType::KW_WHERE)) {
        node->where = parseExpression();
    }
    return node;
}

SelectColumnNode Parser::parseSelectColumn() {
    SelectColumnNode col;

    auto tryAggregate = [&](TokenType kw, SelectColumnNode::Aggregate agg) {
        if (check(kw)) {
            consume();
            consume(TokenType::LPAREN);
            col.name      = consume(TokenType::IDENTIFIER).strVal;
            col.aggregate = agg;
            consume(TokenType::RPAREN);
            return true;
        }
        return false;
    };

    if (!tryAggregate(TokenType::KW_SUM,   SelectColumnNode::Aggregate::SUM)   &&
        !tryAggregate(TokenType::KW_COUNT, SelectColumnNode::Aggregate::COUNT) &&
        !tryAggregate(TokenType::KW_AVG,   SelectColumnNode::Aggregate::AVG)) {
        col.name = consume(TokenType::IDENTIFIER).strVal;
    }

    if (match(TokenType::KW_AS)) {
        col.alias = consume(TokenType::IDENTIFIER).strVal;
    }
    return col;
}

NodePtr Parser::parseSelect() {
    auto node = std::make_unique<SelectNode>();

    if (match(TokenType::STAR)) {
        SelectColumnNode star; star.isStar = true;
        node->columns.push_back(star);
    } else {
        consume(TokenType::LPAREN);
        node->columns.push_back(parseSelectColumn());
        while (match(TokenType::COMMA)) {
            node->columns.push_back(parseSelectColumn());
        }
        consume(TokenType::RPAREN);
    }

    consume(TokenType::KW_FROM);
    node->table = parseTableRef();

    if (match(TokenType::KW_WHERE)) {
        node->where = parseExpression();
    }
    return node;
}

NodePtr Parser::parseExpression() {
    NodePtr left = parseAnd();
    while (check(TokenType::KW_OR)) {
        consume();
        auto node   = std::make_unique<LogicalNode>();
        node->op    = LogicalNode::Op::OR;
        node->left  = std::move(left);
        node->right = parseAnd();
        left        = std::move(node);
    }
    return left;
}

NodePtr Parser::parseAnd() {
    NodePtr left = parsePrimary();
    while (check(TokenType::KW_AND)) {
        consume();
        auto node   = std::make_unique<LogicalNode>();
        node->op    = LogicalNode::Op::AND;
        node->left  = std::move(left);
        node->right = parsePrimary();
        left        = std::move(node);
    }
    return left;
}

NodePtr Parser::parsePrimary() {
    if (match(TokenType::LPAREN)) {
        NodePtr expr = parseExpression();
        consume(TokenType::RPAREN);
        return expr;
    }
    return parseComparison();
}

NodePtr Parser::parseComparison() {
    NodePtr left = parseValue();

    if (match(TokenType::KW_BETWEEN)) {
        auto node   = std::make_unique<BetweenNode>();
        node->expr  = std::move(left);
        node->lower = parseValue();
        consume(TokenType::KW_AND);
        node->upper = parseValue();
        return node;
    }

    if (match(TokenType::KW_LIKE)) {
        auto node     = std::make_unique<LikeNode>();
        node->expr    = std::move(left);
        node->pattern = consume(TokenType::STR_LITERAL).strVal;
        return node;
    }

    static const std::unordered_map<TokenType, BinaryOpNode::Op> opMap = {
        {TokenType::OP_EQ,  BinaryOpNode::Op::EQ},
        {TokenType::OP_NEQ, BinaryOpNode::Op::NEQ},
        {TokenType::OP_LT,  BinaryOpNode::Op::LT},
        {TokenType::OP_GT,  BinaryOpNode::Op::GT},
        {TokenType::OP_LEQ, BinaryOpNode::Op::LEQ},
        {TokenType::OP_GEQ, BinaryOpNode::Op::GEQ},
    };

    Token& t  = peek();
    auto   it = opMap.find(t.type);
    if (it != opMap.end()) {
        consume();
        auto node   = std::make_unique<BinaryOpNode>();
        node->op    = it->second;
        node->left  = std::move(left);
        node->right = parseValue();
        return node;
    }

    throw ParseError("Ожидался оператор сравнения на строке " +
                     std::to_string(t.line));
}

NodePtr Parser::parseValue() {
    if (check(TokenType::INT_LITERAL)) {
        auto node   = std::make_unique<IntLiteralNode>();
        node->value = consume().intVal;
        return node;
    }
    if (check(TokenType::STR_LITERAL)) {
        auto node = std::make_unique<StringLiteralNode>();
        std::string raw = consume().strVal;
        node->value = StringPool::instance().intern(raw);
        return node;
    }
    if (check(TokenType::IDENTIFIER)) {
        auto node   = std::make_unique<ColumnRefNode>();
        Token first = consume();
        if (match(TokenType::DOT)) {
            node->table  = first.strVal;
            node->column = consume(TokenType::IDENTIFIER).strVal;
        } else {
            node->column = first.strVal;
        }
        return node;
    }
    throw ParseError("Ожидалось значение или имя колонки на строке " +
                     std::to_string(peek().line));
}

NodePtr Parser::parseRevert() {
    auto node   = std::make_unique<RevertNode>();
    node->table = parseTableRef();
    Token ts    = consume(TokenType::STR_LITERAL);
    node->timestamp = ts.strVal;
    return node;
}