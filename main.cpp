#include "dbms.hpp"
#include "executor.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// Глобальный лог-стрим для access-логов.
// Открывается в main() при старте программы.
static std::ofstream g_accessLog;

// Возвращает текущее время как строку "YYYY-MM-DD HH:MM:SS.mmm".
static std::string formatTimestamp(std::chrono::system_clock::time_point tp) {
    auto t  = std::chrono::system_clock::to_time_t(tp);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  tp.time_since_epoch()) % 1000;
    std::tm tm = *std::localtime(&t);
    std::ostringstream out;
    out << std::put_time(&tm, "%Y-%m-%d %H:%M:%S")
        << '.' << std::setfill('0') << std::setw(3) << ms.count();
    return out.str();
}

// Заменяет кавычки и переводы строк в тексте SQL чтобы лог оставался однострочным.
static std::string escapeForLog(const std::string& sql) {
    std::string out;
    out.reserve(sql.size());
    for (char c : sql) {
        if (c == '\n')      out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += " ";
        else if (c == '"')  out += "\\\"";
        else                out += c;
    }
    return out;
}

// Пишет одну строку в access.log. Если лог не открыт — тихо игнорирует.
static void writeAccessLog(std::chrono::system_clock::time_point start,
                           std::chrono::system_clock::time_point end,
                           const std::string& sql,
                           const std::string& status,
                           const std::string& errorMsg) {
    if (!g_accessLog.is_open()) return;

    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    g_accessLog
        << formatTimestamp(start)
        << " | client=local"
        << " | handler=main"
        << " | duration=" << duration.count() << "ms"
        << " | status=" << status
        << " | sql=\"" << escapeForLog(sql) << "\"";
    if (!errorMsg.empty()) {
        g_accessLog << " | error=\"" << escapeForLog(errorMsg) << "\"";
    }
    g_accessLog << "\n";
    g_accessLog.flush();
}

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

    auto start = std::chrono::system_clock::now();

    try {
        Lexer  lexer(sql);
        auto   tokens = lexer.tokenize();

        Parser parser(std::move(tokens));
        auto   ast = parser.parse();

        std::string result = exec.execute(*ast);
        std::cout << result << "\n";

        auto end = std::chrono::system_clock::now();
        writeAccessLog(start, end, sql, "OK", "");
    } catch (const std::exception& e) {
        std::cout << "ERROR: " << e.what() << "\n";

        auto end = std::chrono::system_clock::now();
        writeAccessLog(start, end, sql, "ERROR", e.what());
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
            inString = !inString;
            current += c;
        } else if (c == ';' && !inString) {
            commands.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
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
        std::cout << (buffer.empty() ? "dbms> " : "    > ");
        std::cout.flush();

        std::string line;
        if (!std::getline(std::cin, line)) {
            if (!buffer.empty()) {
                std::cout << "\n";
                for (const auto& cmd : splitBySemicolon(buffer)) {
                    executeOneCommand(cmd, exec);
                }
            }
            std::cout << "\nbye\n";
            return;
        }

        bool lineHasContent = false;
        for (char c : line) {
            if (c != ' ' && c != '\t' && c != '\r') {
                lineHasContent = true;
                break;
            }
        }
        if (lineHasContent || !buffer.empty()) {
            buffer += line;
            buffer += "\n";
        }

        while (true) {
            bool hasSemicolon = false;
            bool inStr = false;
            for (char c : buffer) {
                if (c == '"') inStr = !inStr;
                else if (c == ';' && !inStr) { hasSemicolon = true; break; }
            }
            if (!hasSemicolon) break;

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
        // Открываем access-лог на append.
        // Файл создаётся если не существует, иначе дописываем в конец.
        g_accessLog.open("access.log", std::ios::out | std::ios::app);
        if (!g_accessLog.is_open()) {
            std::cerr << "WARNING: не удалось открыть access.log, "
                         "логирование отключено\n";
        }

        DBMS dbms;
        Storage storage("data");
        storage.loadAll(dbms);
        JournalStorage journal("data/journal.log");
        Executor exec(dbms, &journal, &storage);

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
        std::cerr << "FATAL: " << e.what() << "\n";
        return 1;
    }
}