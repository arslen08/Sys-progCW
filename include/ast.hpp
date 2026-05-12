#pragma once

#include "column.hpp"
#include "value.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

// =====================================================================
//  МИНИМАЛЬНЫЙ AST для итерации executor.
//
//  Этот файл написан мной, Теймур, как заглушка под executor,
//  пока ты не предоставил полную версию ast.hpp.
//
//  Зафиксированные договорённости:
//    - TableRef как POD-структура, не узел AST.
//    - Литералы в INSERT — Value напрямую, не отдельные узлы.
//    - NullLiteralNode не нужен, NULL это Value::makeNull().
//
//  Не входит в этот заголовок (будет позже):
//    - WHERE-условия (ждём согласования с А).
//    - UPDATE, DELETE, DROP TABLE.
//    - Алиасы в SELECT.
//    - Агрегаты.
// =====================================================================

// Базовый класс всех AST-узлов. Используется для полиморфного хранения
// узлов в указателях и для dynamic_cast в executor'е.
class ASTNode {
public:
    virtual ~ASTNode() = default;
};

using NodePtr = std::unique_ptr<ASTNode>;

// Ссылка на таблицу: либо "table", либо "database.table".
struct TableRef {
    std::optional<std::string> database;
    std::string                table;
};

// ----- DDL: метаданные СУБД -----

class CreateDatabaseNode : public ASTNode {
public:
    explicit CreateDatabaseNode(std::string name) : name_(std::move(name)) {}
    const std::string& name() const { return name_; }
private:
    std::string name_;
};

class DropDatabaseNode : public ASTNode {
public:
    explicit DropDatabaseNode(std::string name) : name_(std::move(name)) {}
    const std::string& name() const { return name_; }
private:
    std::string name_;
};

class UseDatabaseNode : public ASTNode {
public:
    explicit UseDatabaseNode(std::string name) : name_(std::move(name)) {}
    const std::string& name() const { return name_; }
private:
    std::string name_;
};

// ----- DDL: таблицы -----

class CreateTableNode : public ASTNode {
public:
    CreateTableNode(TableRef table, std::vector<Column> columns)
        : table_(std::move(table)), columns_(std::move(columns)) {}

    const TableRef& table() const { return table_; }
    const std::vector<Column>& columns() const { return columns_; }
private:
    TableRef            table_;
    std::vector<Column> columns_;
};

// ----- DML: INSERT -----

class InsertNode : public ASTNode {
public:
    InsertNode(TableRef table,
               std::vector<std::string> columnNames,
               std::vector<std::vector<Value>> rows)
        : table_(std::move(table)),
          columnNames_(std::move(columnNames)),
          rows_(std::move(rows)) {}

    const TableRef& table() const { return table_; }

    // Список имён колонок, если в запросе они указаны (INSERT INTO t (a, b) VALUE ...).
    // Пустой вектор означает "колонки не перечислены" — INSERT по всем колонкам в их
    // объявленном порядке.
    const std::vector<std::string>& columnNames() const { return columnNames_; }

    // Список строк, каждая — список Value соответствующего размера.
    const std::vector<std::vector<Value>>& rows() const { return rows_; }

private:
    TableRef                        table_;
    std::vector<std::string>        columnNames_;
    std::vector<std::vector<Value>> rows_;
};

// SELECT * [WHERE condition]
class SelectNode : public ASTNode {
public:
    SelectNode(TableRef table, NodePtr whereCondition = nullptr)
        : table_(std::move(table)), whereCondition_(std::move(whereCondition)) {}

    const TableRef& table() const { return table_; }

    bool isStar() const { return true; }

    // nullptr если WHERE не указан. Иначе — корень дерева WHERE-условия.
    const ASTNode* whereCondition() const { return whereCondition_.get(); }

private:
    TableRef table_;
    NodePtr  whereCondition_;
};

// =====================================================================
//  Узлы для WHERE
// =====================================================================

// Литералы в WHERE — отдельные узлы (в отличие от INSERT, где Value напрямую).
// Это сделано для единообразия: левая и правая часть сравнения — оба NodePtr,
// что позволяет писать "col == col", "col == 5", "5 == col".

class IntLiteralNode : public ASTNode {
public:
    explicit IntLiteralNode(int v) : value_(v) {}
    int value() const { return value_; }
private:
    int value_;
};

class StringLiteralNode : public ASTNode {
public:
    explicit StringLiteralNode(std::string v) : value_(std::move(v)) {}
    const std::string& value() const { return value_; }
private:
    std::string value_;
};

class NullLiteralNode : public ASTNode {
    // Узел для NULL в WHERE: WHERE col == NULL. По SQL-семантике
    // такое сравнение всегда даёт false, но синтаксис должен парситься.
};

// Ссылка на колонку в выражении: WHERE age > 18  → ColumnRefNode("age").
class ColumnRefNode : public ASTNode {
public:
    explicit ColumnRefNode(std::string name) : name_(std::move(name)) {}
    const std::string& name() const { return name_; }
private:
    std::string name_;
};

// Операторы сравнения.
enum class CompareOp { EQ, NE, LT, GT, LE, GE };

// Сравнение двух выражений: left <op> right.
// Например, age > 18  → CompareNode{GT, ColumnRefNode("age"), IntLiteralNode(18)}.
class CompareNode : public ASTNode {
public:
    CompareNode(CompareOp op, NodePtr left, NodePtr right)
        : op_(op), left_(std::move(left)), right_(std::move(right)) {}
    CompareOp op() const { return op_; }
    const ASTNode& left() const { return *left_; }
    const ASTNode& right() const { return *right_; }
private:
    CompareOp op_;
    NodePtr left_;
    NodePtr right_;
};

// BETWEEN: expr BETWEEN lower AND upper. Полуинтервал [lower, upper).
class BetweenNode : public ASTNode {
public:
    BetweenNode(NodePtr expr, NodePtr lower, NodePtr upper)
        : expr_(std::move(expr)),
          lower_(std::move(lower)),
          upper_(std::move(upper)) {}
    const ASTNode& expr()  const { return *expr_; }
    const ASTNode& lower() const { return *lower_; }
    const ASTNode& upper() const { return *upper_; }
private:
    NodePtr expr_;
    NodePtr lower_;
    NodePtr upper_;
};

// LIKE: expr LIKE "regex_pattern". Pattern — строковый литерал (не выражение).
class LikeNode : public ASTNode {
public:
    LikeNode(NodePtr expr, std::string pattern)
        : expr_(std::move(expr)), pattern_(std::move(pattern)) {}
    const ASTNode& expr() const { return *expr_; }
    const std::string& pattern() const { return pattern_; }
private:
    NodePtr expr_;
    std::string pattern_;
};

// Логические операторы для составных условий.
enum class LogicOp { AND, OR };

// Логическое объединение двух условий: left <AND|OR> right.
class LogicalNode : public ASTNode {
public:
    LogicalNode(LogicOp op, NodePtr left, NodePtr right)
        : op_(op), left_(std::move(left)), right_(std::move(right)) {}
    LogicOp op() const { return op_; }
    const ASTNode& left() const { return *left_; }
    const ASTNode& right() const { return *right_; }
private:
    LogicOp op_;
    NodePtr left_;
    NodePtr right_;
};