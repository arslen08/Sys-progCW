#pragma once

#include "ast.hpp"
#include "dbms.hpp"

#include <string>
#include <optional>

class Executor {
public:
    explicit Executor(DBMS& dbms) : dbms_(dbms) {}

    std::string execute(const ASTNode& node);

private:
    // Разрешение TableRefNode → конкретная таблица в DBMS.
    Table& resolveTable(const TableRefNode& ref);

    // Если в TableRefNode указан db — берём её. Иначе — текущую (USE).
    Database& resolveDatabase(const TableRefNode& ref);

    // Конвертация AST-узла описания колонки в реальный Column для модели.
    Column makeColumn(const ColumnDefNode& def);

    // Обработчики команд.
    std::string handleCreateDatabase(const CreateDatabaseNode& node);
    std::string handleDropDatabase  (const DropDatabaseNode& node);
    std::string handleUseDatabase   (const UseDatabaseNode& node);
    std::string handleCreateTable   (const CreateTableNode& node);
    std::string handleDropTable     (const DropTableNode& node);
    std::string handleInsert        (const InsertNode& node);
    std::string handleSelect        (const SelectNode& node);

    // Вычисление выражений и WHERE.
    Value evalExpression(const ASTNode& expr,
                         const Row& row,
                         const std::vector<Column>& schema);
    bool evalWhere(const ASTNode& condition,
                   const Row& row,
                   const std::vector<Column>& schema);

    DBMS& dbms_;

    // Пытается оптимизировать WHERE через индекс. Если получилось —
    // возвращает список row_id подходящих строк. Если нет (условие не сводится
    // к работе с индексом, или колонка не индексирована) — возвращает nullopt,
    // тогда вызывающий код идёт в полный скан.
    std::optional<std::vector<std::size_t>>
    tryUseIndex(const ASTNode& condition, const Table& table);

    std::string handleDelete(const DeleteNode& node);
    std::string handleUpdate(const UpdateNode& node);
};