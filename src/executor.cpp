#include "executor.hpp"

#include "json_writer.hpp"

#include <stdexcept>
#include <typeinfo>
#include <utility>
#include <regex>

//  Главный диспетчер

std::string Executor::execute(const ASTNode& node) {
    if (auto* n = dynamic_cast<const CreateDatabaseNode*>(&node)) {
        return handleCreateDatabase(*n);
    }
    if (auto* n = dynamic_cast<const DropDatabaseNode*>(&node)) {
        return handleDropDatabase(*n);
    }
    if (auto* n = dynamic_cast<const UseDatabaseNode*>(&node)) {
        return handleUseDatabase(*n);
    }
    if (auto* n = dynamic_cast<const CreateTableNode*>(&node)) {
        return handleCreateTable(*n);
    }
    if (auto* n = dynamic_cast<const InsertNode*>(&node)) {
        return handleInsert(*n);
    }
    if (auto* n = dynamic_cast<const SelectNode*>(&node)) {
        return handleSelect(*n);
    }
    throw std::runtime_error(
        std::string("Executor: unknown AST node type: ") + typeid(node).name());
}

//  Разрешение TableRef в конкретную таблицу

Table& Executor::resolveTable(const TableRef& ref) {
    Database* db = nullptr;
    if (ref.database.has_value()) {
        // Явная квалификация: db.table
        db = &dbms_.getDatabase(*ref.database);
    } else {
        // Используем текущую (USE)
        db = &dbms_.currentDatabase();
    }
    return db->getTable(ref.table);
}

//  Обработчики команд

std::string Executor::handleCreateDatabase(const CreateDatabaseNode& node) {
    dbms_.createDatabase(node.name());
    return "OK";
}

std::string Executor::handleDropDatabase(const DropDatabaseNode& node) {
    dbms_.dropDatabase(node.name());
    return "OK";
}

std::string Executor::handleUseDatabase(const UseDatabaseNode& node) {
    dbms_.useDatabase(node.name());
    return "OK";
}

std::string Executor::handleCreateTable(const CreateTableNode& node) {
    // в какой БД создаём таблицу.
    Database* db = nullptr;
    if (node.table().database.has_value()) {
        db = &dbms_.getDatabase(*node.table().database);
    } else {
        db = &dbms_.currentDatabase();
    }

    // капипаста схемы — у Database::createTable аргумент по значению,
    // а сам AST не меняем.
    std::vector<Column> schemaCopy = node.columns();
    db->createTable(node.table().table, std::move(schemaCopy));
    return "OK";
}

std::string Executor::handleInsert(const InsertNode& node) {
    Table& table = resolveTable(node.table());

    // Если colummNames пустой — порядок значений совпадает со схемой таблицы.
    // Если непустой — нужно сопоставить значения с колонками по имени,
    // а отсутствующие колонки заполнить NULL (если допустимо).

    const auto& schema = table.columns();

    if (node.columnNames().empty()) {
        // Простой путь: каждая строка как есть.
        for (const auto& valuesRow : node.rows()) {
            Row row(valuesRow);
            table.insertRow(std::move(row));
        }
        return "OK";
    }

    // Путь с явными именами колонок. Для каждого AST-имени находим индекс в схеме.
    std::vector<std::size_t> mapping;
    mapping.reserve(node.columnNames().size());
    for (const std::string& colName : node.columnNames()) {
        auto idx = table.columnIndex(colName);
        if (!idx) {
            throw std::runtime_error(
                "INSERT: no such column \"" + colName +
                "\" in table \"" + table.name() + "\"");
        }
        mapping.push_back(*idx);
    }

    for (const auto& valuesRow : node.rows()) {
        if (valuesRow.size() != node.columnNames().size()) {
            throw std::runtime_error(
                "INSERT: column count mismatch in VALUES");
        }

        // подготовка полной строки под схему: все позиции NULL по умолчанию.
        std::vector<Value> full(schema.size(), Value::makeNull());
        for (std::size_t i = 0; i < mapping.size(); ++i) {
            full[mapping[i]] = valuesRow[i];
        }
        table.insertRow(Row(std::move(full)));
    }
    return "OK";
}

std::string Executor::handleSelect(const SelectNode& node) {
    Table& table = resolveTable(node.table());

    // Если WHERE нет — отдаём все строки.
    if (!node.whereCondition()) {
        return rowsToJson(table.rows(), table.columns());
    }

    // С WHERE: фильтруем построчно.
    std::vector<Row> filtered;
    for (const Row& row : table.rows()) {
        if (evalWhere(*node.whereCondition(), row, table.columns())) {
            filtered.push_back(row);
        }
    }
    return rowsToJson(filtered, table.columns());
}

// ---------------------------------------------------------------------
//  Вычисление выражений и WHERE
// ---------------------------------------------------------------------

Value Executor::evalExpression(const ASTNode& expr,
                               const Row& row,
                               const std::vector<Column>& schema) {
    if (auto* n = dynamic_cast<const IntLiteralNode*>(&expr)) {
        return Value::makeInt(n->value());
    }
    if (auto* n = dynamic_cast<const StringLiteralNode*>(&expr)) {
        return Value::makeString(n->value());
    }
    if (dynamic_cast<const NullLiteralNode*>(&expr)) {
        return Value::makeNull();
    }
    if (auto* n = dynamic_cast<const ColumnRefNode*>(&expr)) {
        // Ищем колонку по имени в схеме.
        for (std::size_t i = 0; i < schema.size(); ++i) {
            if (schema[i].name() == n->name()) {
                return row.at(i);
            }
        }
        throw std::runtime_error(
            "WHERE: no such column \"" + n->name() + "\"");
    }
    throw std::runtime_error(
        "WHERE: expected literal or column reference in expression");
}

bool Executor::evalWhere(const ASTNode& condition,
                         const Row& row,
                         const std::vector<Column>& schema) {
    // Сравнение: left <op> right.
    if (auto* n = dynamic_cast<const CompareNode*>(&condition)) {
        Value l = evalExpression(n->left(),  row, schema);
        Value r = evalExpression(n->right(), row, schema);
        switch (n->op()) {
            case CompareOp::EQ: return l.equals(r);
            case CompareOp::NE:
                // != это not(==), но если одно из NULL — всё равно false.
                if (l.isNull() || r.isNull()) return false;
                return !l.equals(r);
            case CompareOp::LT: return l.less(r);
            case CompareOp::GT: return r.less(l);
            case CompareOp::LE:
                // <= это (l < r) || (l == r), с NULL обоих false.
                if (l.isNull() || r.isNull()) return false;
                return l.less(r) || l.equals(r);
            case CompareOp::GE:
                if (l.isNull() || r.isNull()) return false;
                return r.less(l) || l.equals(r);
        }
        throw std::runtime_error("WHERE: unknown compare op");
    }

    // BETWEEN — полуинтервал [lower, upper).
    if (auto* n = dynamic_cast<const BetweenNode*>(&condition)) {
        Value v   = evalExpression(n->expr(),  row, schema);
        Value lo  = evalExpression(n->lower(), row, schema);
        Value hi  = evalExpression(n->upper(), row, schema);
        if (v.isNull() || lo.isNull() || hi.isNull()) return false;
        // v >= lo  &&  v < hi
        bool geLow  = lo.less(v) || lo.equals(v);
        bool ltHigh = v.less(hi);
        return geLow && ltHigh;
    }

    // LIKE — regex.
    if (auto* n = dynamic_cast<const LikeNode*>(&condition)) {
        Value v = evalExpression(n->expr(), row, schema);
        if (v.isNull()) return false;
        if (v.type() != DataType::String) {
            throw std::runtime_error(
                "WHERE: LIKE expects string operand");
        }
        try {
            std::regex re(n->pattern());
            return std::regex_match(v.asString(), re);
        } catch (const std::regex_error& e) {
            throw std::runtime_error(
                std::string("WHERE: invalid regex in LIKE: ") + e.what());
        }
    }

    // Логические операторы — AND / OR.
    if (auto* n = dynamic_cast<const LogicalNode*>(&condition)) {
        bool l = evalWhere(n->left(),  row, schema);
        bool r = evalWhere(n->right(), row, schema);
        switch (n->op()) {
            case LogicOp::AND: return l && r;
            case LogicOp::OR:  return l || r;
        }
        throw std::runtime_error("WHERE: unknown logical op");
    }

    throw std::runtime_error("WHERE: unsupported condition node");
}