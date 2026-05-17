#include "executor.hpp"

#include "json_writer.hpp"

#include <regex>
#include <stdexcept>
#include <typeinfo>
#include <utility>

// Диспетчер: по типу узла зовём нужный обработчик.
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
    if (auto* n = dynamic_cast<const DropTableNode*>(&node)) {
        return handleDropTable(*n);
    }
    if (auto* n = dynamic_cast<const InsertNode*>(&node)) {
        return handleInsert(*n);
    }
    if (auto* n = dynamic_cast<const SelectNode*>(&node)) {
        return handleSelect(*n);
    }
    if (auto* n = dynamic_cast<const DeleteNode*>(&node)) {
    return handleDelete(*n);
    }
    if (auto* n = dynamic_cast<const UpdateNode*>(&node)) {
    return handleUpdate(*n);
    }
    throw std::runtime_error(
        std::string("Executor: неизвестный тип AST-узла: ") + typeid(node).name());
}

// Берём БД из ссылки, либо текущую (USE).
Database& Executor::resolveDatabase(const TableRefNode& ref) {
    if (!ref.db.empty()) {
        return dbms_.getDatabase(ref.db);
    }
    return dbms_.currentDatabase();
}

Table& Executor::resolveTable(const TableRefNode& ref) {
    Database& db = resolveDatabase(ref);
    return db.getTable(ref.table);
}

// Описание колонки из AST → реальная колонка модели.
// INDEXED автоматически делает колонку NOT_NULL внутри Column.
Column Executor::makeColumn(const ColumnDefNode& def) {
    DataType type = (def.type == ColType::INT) ? DataType::Int : DataType::String;
    return Column(def.name, type, def.notNull, def.indexed);
    // defaultValue пока не используем — для доп. задания 10.
}

std::string Executor::handleCreateDatabase(const CreateDatabaseNode& node) {
    dbms_.createDatabase(node.name);
    return "OK";
}

std::string Executor::handleDropDatabase(const DropDatabaseNode& node) {
    dbms_.dropDatabase(node.name);
    return "OK";
}

std::string Executor::handleUseDatabase(const UseDatabaseNode& node) {
    dbms_.useDatabase(node.name);
    return "OK";
}

std::string Executor::handleCreateTable(const CreateTableNode& node) {
    Database& db = resolveDatabase(node.table);

    std::vector<Column> schema;
    schema.reserve(node.columns.size());
    for (const ColumnDefNode& def : node.columns) {
        schema.push_back(makeColumn(def));
    }
    db.createTable(node.table.table, std::move(schema));
    return "OK";
}

std::string Executor::handleDropTable(const DropTableNode& node) {
    Database& db = resolveDatabase(node.table);
    db.dropTable(node.table.table);
    return "OK";
}

std::string Executor::handleInsert(const InsertNode& node) {
    Table& table = resolveTable(node.table);
    const auto& schema = table.columns();

    // Имена колонок не указаны — порядок значений как в схеме.
    if (node.columns.empty()) {
        for (const auto& valuesRow : node.rows) {
            Row row(valuesRow);
            table.insertRow(std::move(row));
        }
        return "OK";
    }

    // Имена указаны — сопоставляем позиции с реальной схемой.
    std::vector<std::size_t> mapping;
    mapping.reserve(node.columns.size());
    for (const std::string& colName : node.columns) {
        auto idx = table.columnIndex(colName);
        if (!idx) {
            throw std::runtime_error(
                "INSERT: нет колонки \"" + colName +
                "\" в таблице \"" + table.name() + "\"");
        }
        mapping.push_back(*idx);
    }

    for (const auto& valuesRow : node.rows) {
        if (valuesRow.size() != node.columns.size()) {
            throw std::runtime_error("INSERT: число значений не совпадает с числом колонок");
        }
        // Пропущенные колонки заполняем NULL.
        std::vector<Value> full(schema.size(), Value::makeNull());
        for (std::size_t i = 0; i < mapping.size(); ++i) {
            full[mapping[i]] = valuesRow[i];
        }
        table.insertRow(Row(std::move(full)));
    }
    return "OK";
}

std::string Executor::handleSelect(const SelectNode& node) {
    Table& table = resolveTable(node.table);
    const auto& fullSchema = table.columns();

    // Случай SELECT * — отдаём всё как есть.
    if (node.columns.size() == 1 && node.columns[0].isStar) {
        if (!node.where) {
            return rowsToJson(table.rows(), fullSchema);
        }
        std::vector<Row> filtered;
        for (const Row& row : table.rows()) {
            if (evalWhere(*node.where, row, fullSchema)) {
                filtered.push_back(row);
            }
        }
        return rowsToJson(filtered, fullSchema);
    }

    // SELECT с конкретными колонками. Заранее проверяем имена и
    // строим маппинг "позиция в выводе → позиция в исходной схеме".
    std::vector<std::size_t> mapping;
    mapping.reserve(node.columns.size());
    std::vector<Column> outSchema;
    outSchema.reserve(node.columns.size());

    for (const SelectColumnNode& sel : node.columns) {
        if (sel.isStar) {
            throw std::runtime_error(
                "SELECT: смешивать * и конкретные колонки нельзя");
        }
        auto idx = table.columnIndex(sel.name);
        if (!idx) {
            throw std::runtime_error(
                "SELECT: нет колонки \"" + sel.name +
                "\" в таблице \"" + table.name() + "\"");
        }
        mapping.push_back(*idx);

        // Если есть алиас — в выходной схеме колонка получает имя алиаса.
        const std::string& outName = sel.alias.has_value() ? *sel.alias : sel.name;
        outSchema.push_back(Column(outName, fullSchema[*idx].type()));
    }

    // Проходим строки: либо все, либо фильтрованные WHERE.
    std::vector<Row> outRows;
    for (const Row& row : table.rows()) {
        if (node.where && !evalWhere(*node.where, row, fullSchema)) {
            continue;
        }
        std::vector<Value> outValues;
        outValues.reserve(mapping.size());
        for (std::size_t i : mapping) {
            outValues.push_back(row.at(i));
        }
        outRows.emplace_back(std::move(outValues));
    }

    return rowsToJson(outRows, outSchema);
}

// Вычисляет значение листа выражения (литерал или колонка из строки).
Value Executor::evalExpression(const ASTNode& expr,
                               const Row& row,
                               const std::vector<Column>& schema) {
    if (auto* n = dynamic_cast<const IntLiteralNode*>(&expr)) {
        return Value::makeInt(n->value);
    }
    if (auto* n = dynamic_cast<const StringLiteralNode*>(&expr)) {
        return Value::makeString(n->value);
    }
    if (auto* n = dynamic_cast<const ColumnRefNode*>(&expr)) {
        for (std::size_t i = 0; i < schema.size(); ++i) {
            if (schema[i].name() == n->column) {
                return row.at(i);
            }
        }
        throw std::runtime_error("WHERE: нет колонки \"" + n->column + "\"");
    }
    throw std::runtime_error("WHERE: ожидался литерал или имя колонки");
}

// Рекурсивно вычисляет условие WHERE для конкретной строки.
bool Executor::evalWhere(const ASTNode& condition,
                         const Row& row,
                         const std::vector<Column>& schema) {
    if (auto* n = dynamic_cast<const BinaryOpNode*>(&condition)) {
        Value l = evalExpression(*n->left,  row, schema);
        Value r = evalExpression(*n->right, row, schema);
        switch (n->op) {
            case BinaryOpNode::Op::EQ:  return l.equals(r);
            case BinaryOpNode::Op::NEQ:
                // Любое сравнение с NULL → false (SQL-семантика).
                if (l.isNull() || r.isNull()) return false;
                return !l.equals(r);
            case BinaryOpNode::Op::LT:  return l.less(r);
            case BinaryOpNode::Op::GT:  return r.less(l);
            case BinaryOpNode::Op::LEQ:
                if (l.isNull() || r.isNull()) return false;
                return l.less(r) || l.equals(r);
            case BinaryOpNode::Op::GEQ:
                if (l.isNull() || r.isNull()) return false;
                return r.less(l) || l.equals(r);
        }
        throw std::runtime_error("WHERE: неизвестный оператор сравнения");
    }

    if (auto* n = dynamic_cast<const BetweenNode*>(&condition)) {
        // Полуинтервал [lower, upper).
        Value v  = evalExpression(*n->expr,  row, schema);
        Value lo = evalExpression(*n->lower, row, schema);
        Value hi = evalExpression(*n->upper, row, schema);
        if (v.isNull() || lo.isNull() || hi.isNull()) return false;
        bool geLow  = lo.less(v) || lo.equals(v);
        bool ltHigh = v.less(hi);
        return geLow && ltHigh;
    }

    if (auto* n = dynamic_cast<const LikeNode*>(&condition)) {
        Value v = evalExpression(*n->expr, row, schema);
        if (v.isNull()) return false;
        if (v.type() != DataType::String) {
            throw std::runtime_error("WHERE: LIKE работает только со строками");
        }
        try {
            std::regex re(n->pattern);
            return std::regex_match(v.asString(), re);
        } catch (const std::regex_error& e) {
            throw std::runtime_error(
                std::string("WHERE: некорректный regex в LIKE: ") + e.what());
        }
    }

    if (auto* n = dynamic_cast<const LogicalNode*>(&condition)) {
        bool l = evalWhere(*n->left,  row, schema);
        bool r = evalWhere(*n->right, row, schema);
        switch (n->op) {
            case LogicalNode::Op::AND: return l && r;
            case LogicalNode::Op::OR:  return l || r;
        }
        throw std::runtime_error("WHERE: неизвестный логический оператор");
    }

    throw std::runtime_error("WHERE: неподдерживаемый узел условия");
}

std::string Executor::handleDelete(const DeleteNode& node) {
    Table& table = resolveTable(node.table);

    // Собираем индексы строк, попадающих под WHERE.
    // Если WHERE нет — удаляем всё.
    std::vector<std::size_t> toDelete;
    for (std::size_t i = 0; i < table.rows().size(); ++i) {
        if (!node.where || evalWhere(*node.where, table.rows()[i], table.columns())) {
            toDelete.push_back(i);
        }
    }

    table.deleteRows(toDelete);
    return "OK";
}

std::string Executor::handleUpdate(const UpdateNode& node) {
    Table& table = resolveTable(node.table);
    const auto& schema = table.columns();

    // Заранее находим индексы колонок, которые будем менять.
    // Если колонки нет — ошибка до начала прохода по строкам.
    std::vector<std::size_t> assignIdx;
    assignIdx.reserve(node.assignments.size());
    for (const auto& assign : node.assignments) {
        auto idx = table.columnIndex(assign.first);
        if (!idx) {
            throw std::runtime_error(
                "UPDATE: нет колонки \"" + assign.first +
                "\" в таблице \"" + table.name() + "\"");
        }
        assignIdx.push_back(*idx);
    }

    // Проходим строки и меняем те, что попали под WHERE.
    for (std::size_t i = 0; i < table.rows().size(); ++i) {
        const Row& current = table.rows()[i];
        if (node.where && !evalWhere(*node.where, current, schema)) {
            continue;
        }

        // Готовим новую строку — копия текущей с переписанными значениями.
        Row newRow = current;
        for (std::size_t k = 0; k < node.assignments.size(); ++k) {
            Value newValue = evalExpression(*node.assignments[k].second, current, schema);
            newRow.at(assignIdx[k]) = std::move(newValue);
        }

        table.replaceRow(i, std::move(newRow));
    }
    return "OK";
}