#include "../include/executor.hpp"

#include "../include/iindex.hpp"
#include "../include/json_writer.hpp"
#include "revert.hpp"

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
    if (auto* n = dynamic_cast<const RevertNode*>(&node)) {
        return handleRevert(*n);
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

    // Если есть DEFAULT — конвертируем строку из AST в Value нужного типа.
    std::optional<Value> defVal;
    if (def.defaultValue.has_value()) {
        const std::string& s = *def.defaultValue;
        if (type == DataType::Int) {
            try {
                defVal = Value::makeInt(std::stoi(s));
            } catch (const std::exception&) {
                throw std::runtime_error(
                    "CREATE TABLE: DEFAULT для колонки \"" + def.name +
                    "\" должно быть целым числом, получено: " + s);
            }
        } else {
            defVal = Value::makeString(s);
        }
    }

    return Column(def.name, type, def.notNull, def.indexed, std::move(defVal));
}

std::string Executor::handleCreateDatabase(const CreateDatabaseNode& node) {
    dbms_.createDatabase(node.name);
    if (storage_) {
        storage_->saveDatabase(dbms_.getDatabase(node.name));
    }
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
    saveAfterModify(node.table);
    return "OK";
}

std::string Executor::handleDropTable(const DropTableNode& node) {
    Database& db = resolveDatabase(node.table);
    if (storage_) {
        storage_->removeTable(db.name(), node.table.table);
    }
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
        // Пропущенные колонки заполняем DEFAULT или NULL.
        std::vector<Value> full;
        full.reserve(schema.size());
        for (const Column& col : schema) {
            if (col.hasDefault()) {
                full.push_back(col.defaultValue());
            } else {
                full.push_back(Value::makeNull());
            }
        }
        // Переписываем явно указанные колонки.
        for (std::size_t i = 0; i < mapping.size(); ++i) {
            full[mapping[i]] = valuesRow[i];
        }
        table.insertRow(Row(std::move(full)));
    }
    saveAfterModify(node.table);
    return "OK";
}

// Вычисляет значение листа выражения (литерал или колонка из строки).
Value Executor::evalExpression(const ASTNode& expr,
                               const Row& row,
                               const std::vector<Column>& schema) {
    if (auto* n = dynamic_cast<const IntLiteralNode*>(&expr)) {
        return Value::makeInt(n->value);
    }
    if (auto* n = dynamic_cast<const StringLiteralNode*>(&expr)) {
        return Value::makeString(*n->value);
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

// Пытается ускорить WHERE через индекс.
std::optional<std::vector<std::size_t>>
Executor::tryUseIndex(const ASTNode& condition, const Table& table) {
    // Случай 1: col == const или const == col.
    if (auto* n = dynamic_cast<const BinaryOpNode*>(&condition)) {
        if (n->op != BinaryOpNode::Op::EQ) {
            return std::nullopt;
        }

        const ColumnRefNode* colNode = nullptr;
        const ASTNode*       litNode = nullptr;

        if (auto* c = dynamic_cast<const ColumnRefNode*>(n->left.get())) {
            colNode = c;
            litNode = n->right.get();
        } else if (auto* c = dynamic_cast<const ColumnRefNode*>(n->right.get())) {
            colNode = c;
            litNode = n->left.get();
        }

        if (!colNode) return std::nullopt;

        const IIndex* idx = table.getIndex(colNode->column);
        if (!idx) return std::nullopt;

        Value key = Value::makeNull();
        if (auto* l = dynamic_cast<const IntLiteralNode*>(litNode)) {
            key = Value::makeInt(l->value);
        } else if (auto* l = dynamic_cast<const StringLiteralNode*>(litNode)) {
            key = Value::makeString(*l->value);
        } else {
            return std::nullopt;
        }

        std::vector<std::size_t> result;
        auto found = idx->findEqual(key);
        if (found) {
            result.push_back(*found);
        }
        return result;
    }

    // Случай 2: col BETWEEN low AND high, где low и high — литералы.
    if (auto* n = dynamic_cast<const BetweenNode*>(&condition)) {
        auto* colNode = dynamic_cast<const ColumnRefNode*>(n->expr.get());
        if (!colNode) return std::nullopt;

        const IIndex* idx = table.getIndex(colNode->column);
        if (!idx) return std::nullopt;

        auto litToValue = [](const ASTNode* node) -> std::optional<Value> {
            if (auto* l = dynamic_cast<const IntLiteralNode*>(node))
                return Value::makeInt(l->value);
            if (auto* l = dynamic_cast<const StringLiteralNode*>(node))
                return Value::makeString(*l->value);
            return std::nullopt;
        };

        auto lo = litToValue(n->lower.get());
        auto hi = litToValue(n->upper.get());
        if (!lo || !hi) return std::nullopt;

        return idx->findRange(*lo, *hi);
    }

    return std::nullopt;
}

std::string Executor::handleSelect(const SelectNode& node) {
    Table& table = resolveTable(node.table);
    const auto& fullSchema = table.columns();

    // Сначала собираем отфильтрованные строки (с WHERE или без, через индекс или сканом).
    auto getFilteredRows = [&]() -> std::vector<Row> {
        if (!node.where) {
            return table.rows();
        }
        auto indexed = tryUseIndex(*node.where, table);
        if (indexed) {
            std::vector<Row> filtered;
            filtered.reserve(indexed->size());
            for (std::size_t row_id : *indexed) {
                if (row_id < table.rows().size()) {
                    filtered.push_back(table.rows()[row_id]);
                }
            }
            return filtered;
        }
        std::vector<Row> filtered;
        for (const Row& row : table.rows()) {
            if (evalWhere(*node.where, row, fullSchema)) {
                filtered.push_back(row);
            }
        }
        return filtered;
    };

    std::vector<Row> filtered = getFilteredRows();

    // Проверяем — есть ли среди выбранных колонок агрегаты.
    bool hasAggregate = false;
    bool hasNonAggregate = false;
    for (const SelectColumnNode& sel : node.columns) {
        if (sel.isStar) {
            hasNonAggregate = true;
        } else if (sel.aggregate != SelectColumnNode::Aggregate::NONE) {
            hasAggregate = true;
        } else {
            hasNonAggregate = true;
        }
    }

    // Смешивать агрегаты и обычные колонки нельзя (SQL-семантика).
    if (hasAggregate && hasNonAggregate) {
        throw std::runtime_error(
            "SELECT: нельзя смешивать агрегаты и обычные колонки");
    }

    // --- АГРЕГАТНЫЙ ПУТЬ ---
    if (hasAggregate) {
        // Готовим выходную схему и одну строку с агрегатами.
        std::vector<Column> outSchema;
        std::vector<Value>  outRow;
        outSchema.reserve(node.columns.size());
        outRow.reserve(node.columns.size());

        for (const SelectColumnNode& sel : node.columns) {
            // Имя в JSON: алиас если есть, иначе "SUM(col)", "COUNT(col)", "AVG(col)".
            std::string aggName;
            switch (sel.aggregate) {
                case SelectColumnNode::Aggregate::SUM:   aggName = "SUM";   break;
                case SelectColumnNode::Aggregate::COUNT: aggName = "COUNT"; break;
                case SelectColumnNode::Aggregate::AVG:   aggName = "AVG";   break;
                default: aggName = ""; break;
            }
            std::string outName = sel.alias.has_value()
                ? *sel.alias
                : (aggName + "(" + sel.name + ")");

            // Находим индекс колонки в схеме.
            auto idx = table.columnIndex(sel.name);
            if (!idx) {
                throw std::runtime_error(
                    "SELECT: нет колонки \"" + sel.name +
                    "\" в таблице \"" + table.name() + "\"");
            }
            const Column& srcCol = fullSchema[*idx];

            // SUM и AVG работают только с INT.
            if ((sel.aggregate == SelectColumnNode::Aggregate::SUM ||
                 sel.aggregate == SelectColumnNode::Aggregate::AVG) &&
                srcCol.type() != DataType::Int) {
                throw std::runtime_error(
                    "SELECT: " + aggName + " работает только с INT-колонками");
            }

            // Считаем агрегат по отфильтрованным строкам.
            long long sum   = 0;
            long long count = 0;
            for (const Row& row : filtered) {
                const Value& v = row.at(*idx);
                if (v.isNull()) continue;  // NULL игнорируется в агрегатах
                ++count;
                if (sel.aggregate == SelectColumnNode::Aggregate::SUM ||
                    sel.aggregate == SelectColumnNode::Aggregate::AVG) {
                    sum += v.asInt();
                }
            }

            // Формируем результат.
            Value result = Value::makeNull();
            DataType outType = DataType::Int;
            switch (sel.aggregate) {
                case SelectColumnNode::Aggregate::SUM:
                    result = Value::makeInt(static_cast<int>(sum));
                    break;
                case SelectColumnNode::Aggregate::COUNT:
                    result = Value::makeInt(static_cast<int>(count));
                    break;
                case SelectColumnNode::Aggregate::AVG:
                    // Деление на 0 → 0 (упрощение).
                    if (count == 0) {
                        result = Value::makeInt(0);
                    } else {
                        result = Value::makeInt(static_cast<int>(sum / count));
                    }
                    break;
                default:
                    break;
            }

            outSchema.push_back(Column(outName, outType));
            outRow.push_back(result);
        }

        // Возвращаем JSON с одной строкой.
        std::vector<Row> outRows;
        outRows.emplace_back(std::move(outRow));
        return rowsToJson(outRows, outSchema);
    }

    // --- ОБЫЧНЫЙ ПУТЬ (как было раньше) ---
    auto buildJson = [&](const std::vector<Row>& rows) -> std::string {
        if (node.columns.size() == 1 && node.columns[0].isStar) {
            return rowsToJson(rows, fullSchema);
        }

        std::vector<std::size_t> mapping;
        std::vector<Column>      outSchema;
        mapping.reserve(node.columns.size());
        outSchema.reserve(node.columns.size());

        for (const SelectColumnNode& sel : node.columns) {
            if (sel.isStar) {
                throw std::runtime_error("SELECT: смешивать * и колонки нельзя");
            }
            auto idx = table.columnIndex(sel.name);
            if (!idx) {
                throw std::runtime_error(
                    "SELECT: нет колонки \"" + sel.name +
                    "\" в таблице \"" + table.name() + "\"");
            }
            mapping.push_back(*idx);
            const std::string& outName = sel.alias.has_value() ? *sel.alias : sel.name;
            outSchema.push_back(Column(outName, fullSchema[*idx].type()));
        }

        std::vector<Row> outRows;
        outRows.reserve(rows.size());
        for (const Row& row : rows) {
            std::vector<Value> outValues;
            outValues.reserve(mapping.size());
            for (std::size_t i : mapping) {
                outValues.push_back(row.at(i));
            }
            outRows.emplace_back(std::move(outValues));
        }
        return rowsToJson(outRows, outSchema);
    };

    return buildJson(filtered);
}

std::string Executor::handleDelete(const DeleteNode& node) {
    Table& table = resolveTable(node.table);

    std::vector<std::size_t> toDelete;
    for (std::size_t i = 0; i < table.rows().size(); ++i) {
        if (!node.where || evalWhere(*node.where, table.rows()[i], table.columns())) {
            toDelete.push_back(i);
        }
    }

    table.deleteRows(toDelete);
    saveAfterModify(node.table);
    return "OK";
}

std::string Executor::handleUpdate(const UpdateNode& node) {
    Table& table = resolveTable(node.table);
    const auto& schema = table.columns();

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

    for (std::size_t i = 0; i < table.rows().size(); ++i) {
        const Row& current = table.rows()[i];
        if (node.where && !evalWhere(*node.where, current, schema)) {
            continue;
        }

        Row newRow = current;
        for (std::size_t k = 0; k < node.assignments.size(); ++k) {
            Value newValue = evalExpression(*node.assignments[k].second, current, schema);
            newRow.at(assignIdx[k]) = std::move(newValue);
        }

        table.replaceRow(i, std::move(newRow));
    }
    saveAfterModify(node.table);
    return "OK";
}

void Executor::saveAfterModify(const TableRefNode& ref) {
    if (!storage_) return;
    Database& db = resolveDatabase(ref);
    storage_->saveTable(db.name(), db.getTable(ref.table));
}

std::string Executor::handleRevert(const RevertNode& node) {
    if (!journal_)
        throw std::runtime_error("REVERT: журнал не подключён");
    Database& db = resolveDatabase(node.table);
    auto tp = Revert::parseTimestamp(node.timestamp);
    Revert::revertTable(db, node.table.table, tp, *journal_);
    saveAfterModify(node.table);
    return "OK";
}