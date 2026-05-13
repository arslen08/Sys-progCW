#pragma once

#include "column.hpp"
#include "row.hpp"
#include "value.hpp"

#include <string>
#include <vector>

// Утилиты сериализации в JSON.
// Используются для форматирования результата SELECT согласно требованию:
// "Результатом успешного запроса выборки является массив объектов в формате JSON".

// Одно значение → JSON-литерал.
//   int   → "42"
//   string→ "\"hello\""  (с экранированием спецсимволов)
//   NULL  → "null"
std::string valueToJson(const Value& value);

// Одна строка таблицы → JSON-объект.
// Имена колонок берутся из schema. Длина row должна совпадать со schema,
// иначе бросается std::runtime_error.
std::string rowToJson(const Row& row, const std::vector<Column>& schema);

// Список строк → JSON-массив объектов. Это и есть финальный вид вывода SELECT.
std::string rowsToJson(const std::vector<Row>& rows,
                       const std::vector<Column>& schema);