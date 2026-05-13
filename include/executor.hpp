#pragma once

#include "ast.hpp"
#include "dbms.hpp"

#include <string>

// Executor выполняет AST-команды над DBMS.
//
// Использование:
//   Executor exec(dbms);
//   std::string result = exec.execute(*ast_root);
//
// Возвращаемая строка:
//   - SELECT → JSON-массив объектов (см. json_writer).
//   - Прочие команды → "OK" или пустая строка (на усмотрение REPL'а).
//
// При ошибке (синтаксис/семантика/время выполнения) executor бросает
// std::runtime_error с информативным сообщением. Верхний уровень
// (REPL/main) ловит и печатает.
class Executor {
public:
    explicit Executor(DBMS& dbms) : dbms_(dbms) {}

    std::string execute(const ASTNode& node);

private:
    // Разрешение TableRef → конкретная таблица в DBMS.
    // Если TableRef содержит database — используется она.
    // Иначе берётся текущая (USE), и если её нет — бросаем.
    Table& resolveTable(const TableRef& ref);

    // Обработчики конкретных команд.
    std::string handleCreateDatabase(const CreateDatabaseNode& node);
    std::string handleDropDatabase  (const DropDatabaseNode& node);
    std::string handleUseDatabase   (const UseDatabaseNode& node);
    std::string handleCreateTable   (const CreateTableNode& node);
    std::string handleInsert        (const InsertNode& node);
    std::string handleSelect        (const SelectNode& node);
    // Вычисление значения произвольного выражения в контексте строки.
    // expr — узел AST, обычно ColumnRefNode или литерал.
    // row, schema — текущая строка и схема таблицы.
    Value evalExpression(const ASTNode& expr, const Row& row, const std::vector<Column>& schema);

    // Вычисление WHERE-условия для конкретной строки. Возвращает true/false.
    bool evalWhere(const ASTNode& condition, const Row& row, const std::vector<Column>& schema);

    DBMS& dbms_;
};