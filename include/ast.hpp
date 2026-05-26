#pragma once
#include <memory>
#include <string>
#include <vector>
#include <optional>
#include "value.hpp"

struct ASTNode {
    virtual ~ASTNode() = default;
};

using NodePtr = std::unique_ptr<ASTNode>;

struct ColumnRefNode : ASTNode {
    std::string table;
    std::string column;
};

struct IntLiteralNode : ASTNode {
    int value;
};

struct StringLiteralNode : ASTNode {
    const std::string* value = nullptr;
};

struct BinaryOpNode : ASTNode {
    enum class Op { EQ, NEQ, LT, GT, LEQ, GEQ };
    Op op;
    NodePtr left;
    NodePtr right;
};

struct BetweenNode : ASTNode {
    NodePtr expr;
    NodePtr lower;
    NodePtr upper;
};

struct LikeNode : ASTNode {
    NodePtr expr;
    std::string pattern;
};

struct LogicalNode : ASTNode {
    enum class Op { AND, OR };
    Op op;
    NodePtr left;
    NodePtr right;
};

enum class ColType { INT, STRING };

struct ColumnDefNode {
    std::string name;
    ColType type;
    bool notNull      = false;
    bool indexed      = false;
    std::optional<std::string> defaultValue;
};

struct SelectColumnNode {
    bool isStar = false;
    std::string name;
    std::optional<std::string> alias;

    enum class Aggregate { NONE, SUM, COUNT, AVG };
    Aggregate aggregate = Aggregate::NONE;
};

struct TableRefNode {
    std::string db;
    std::string table;
};

struct CreateDatabaseNode : ASTNode {
    std::string name;
};

struct DropDatabaseNode : ASTNode {
    std::string name;
};

struct UseDatabaseNode : ASTNode {
    std::string name;
};

struct CreateTableNode : ASTNode {
    TableRefNode table;
    std::vector<ColumnDefNode> columns;
};

struct DropTableNode : ASTNode {
    TableRefNode table;
};

struct InsertNode : ASTNode {
    TableRefNode table;
    std::vector<std::string> columns;
    std::vector<std::vector<Value>> rows;
};

struct UpdateNode : ASTNode {
    TableRefNode table;
    std::vector<std::pair<std::string, NodePtr>> assignments;
    NodePtr where;
};

struct DeleteNode : ASTNode {
    TableRefNode table;
    NodePtr where;
};

struct SelectNode : ASTNode {
    std::vector<SelectColumnNode> columns;
    TableRefNode table;
    NodePtr where;
};

struct RevertNode : ASTNode {
    TableRefNode table;
    std::string  timestamp;
};
