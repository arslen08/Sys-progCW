#include "dbms.hpp"
#include "executor.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// Выполняет одну SQL-команду: лексер => парсер => executor => печать.
// Все ошибки ловит внутри и печатает с префиксом "ERROR:".
// Не бросает исключения наружу.
static void executeOneCommand(const std::string& sql, Executor& exec) {
    // Пропускаем пустые команды (например после ";;" или одного ";").
    bool nonWhitespace = false;
    for (char c : sql) {
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            nonWhitespace = true;
            break;
        }
    }
    if (!nonWhitespace) return;

    try {
        Lexer  lexer(sql);
        auto   tokens = lexer.tokenize();

        Parser parser(std::move(tokens));
        auto   ast = parser.parse();

        std::string result = exec.execute(*ast);
        std::cout << result << "\n";
    } catch (const std::exception& e) {
        std::cout << "ERROR: " << e.what() << "\n";
    }
}

// Разбивает текст на отдельные команды по ';'.
// ';' внутри строкового литерала (между кавычками) НЕ считается концом команды.
static std::vector<std::string> splitBySemicolon(const std::string& text) {
    std::vector<std::string> commands;
    std::string current;
    bool inString = false;

    for (std::size_t i = 0; i < text.size(); ++i) {
        char c = text[i];

        if (c == '"') {
            // Простое переключение режима "внутри строки".
            // Экранирование кавычек \" парсер обработает сам, нам важна лишь
            // граница строкового литерала.
            inString = !inString;
            current += c;
        } else if (c == ';' && !inString) {
            commands.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    // Если в конце есть незавершённый кусок без ';' — отдаём как есть,
    // дальше уже executeOneCommand разберётся (скорее всего бросит).
    if (!current.empty()) {
        commands.push_back(current);
    }
    return commands;
}

// Интерактивный режим: читает строки до Ctrl+D, накапливает в буфер
// до встречи ';', потом выполняет каждую команду.
static void runInteractive(Executor& exec) {
    std::cout << "DBMS interactive mode. Type SQL commands, end each with ';'.\n";
    std::cout << "Press Ctrl+D to exit.\n";

    std::string buffer;
    while (true) {
        // Подсказка зависит от того, есть ли уже накопленный текст.
        std::cout << (buffer.empty() ? "dbms> " : "    > ");
        std::cout.flush();

        std::string line;
        if (!std::getline(std::cin, line)) {
            // Ctrl+D (EOF). Если в буфере что-то есть — попробуем выполнить.
            if (!buffer.empty()) {
                std::cout << "\n";
                for (const auto& cmd : splitBySemicolon(buffer)) {
                    executeOneCommand(cmd, exec);
                }
            }
            std::cout << "\nbye\n";
            return;
        }

        // Если строка пустая или из одних пробелов — добавляем перевод
        // строки в буфер ТОЛЬКО если буфер уже не пустой (мы в середине
        // многострочной команды). Иначе игнорируем — подсказка останется "dbms> ".
        bool lineHasContent = false;
        for (char c : line) {
            if (c != ' ' && c != '\t' && c != '\r') { lineHasContent = true; break; }
        }
        if (lineHasContent || !buffer.empty()) {
            buffer += line;
            buffer += "\n";
        }

        // Пока в буфере есть хотя бы один ';' — выполняем команды.
        // Может быть несколько ';' в одной строке.
        while (true) {
            auto cmds = splitBySemicolon(buffer);
            // splitBySemicolon вернёт N команд. Если последняя без ';' —
            // её мы оставим в буфере. Если все завершены ';' — последняя
            // будет пустой строкой.
            // Проще проверить: есть ли вообще ';' в буфере.
            bool hasSemicolon = false;
            bool inStr = false;
            for (char c : buffer) {
                if (c == '"') inStr = !inStr;
                else if (c == ';' && !inStr) { hasSemicolon = true; break; }
            }
            if (!hasSemicolon) break;

            // Выполняем все полные команды (всё до последнего ';' включительно).
            // Остаток после последнего ';' остаётся в буфере.
            std::size_t lastSemi = std::string::npos;
            inStr = false;
            for (std::size_t i = 0; i < buffer.size(); ++i) {
                if (buffer[i] == '"') inStr = !inStr;
                else if (buffer[i] == ';' && !inStr) lastSemi = i;
            }

            std::string toExecute = buffer.substr(0, lastSemi + 1);
            std::string remainder = buffer.substr(lastSemi + 1);

            for (const auto& cmd : splitBySemicolon(toExecute)) {
                executeOneCommand(cmd, exec);
            }

            // Чистим пробельные символы в начале остатка,
            // чтобы подсказка снова стала "dbms> ".
            std::size_t firstNonWs = 0;
            while (firstNonWs < remainder.size()) {
                char c = remainder[firstNonWs];
                if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
                ++firstNonWs;
            }
            buffer = remainder.substr(firstNonWs);
            break;
        }
    }
}

// Батч-режим: читает файл целиком, разбивает по ';', выполняет всё.
static void runBatch(const std::string& filename, Executor& exec) {
    std::ifstream file(filename);
    if (!file) {
        std::cerr << "ERROR: cannot open file \"" << filename << "\"\n";
        return;
    }

    std::stringstream ss;
    ss << file.rdbuf();
    std::string content = ss.str();

    for (const auto& cmd : splitBySemicolon(content)) {
        executeOneCommand(cmd, exec);
    }
}

int main(int argc, char* argv[]) {
    try {
        DBMS     dbms;
        Executor exec(dbms);

        if (argc == 1) {
            runInteractive(exec);
        } else if (argc == 2) {
            runBatch(argv[1], exec);
        } else {
            std::cerr << "Usage: " << argv[0] << " [script.sql]\n";
            return 1;
        }
        return 0;
    } catch (const std::exception& e) {
        // Сюда должны попадать только катастрофические ошибки
        // (нехватка памяти допустим). Обычные SQL-ошибки ловятся внутри.
        std::cerr << "FATAL: " << e.what() << "\n";
        return 1;
    }
}