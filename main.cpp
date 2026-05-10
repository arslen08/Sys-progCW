#include "dbms.hpp"

#include <iostream>
#include <stdexcept>

int main(int argc, char* argv[]) {
    try {
        DBMS dbms;
        std::cout << "DBMS started.\n";

        // TODO: REPL для интерактивного режима (argc == 1)
        // TODO: батч-режим из файла (argc == 2)
        if (argc > 1) {
            std::cout << "Batch mode from file: " << argv[1]
                      << " (not implemented)\n";
        } else {
            std::cout << "Interactive mode (not implemented)\n";
        }

        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FATAL: " << e.what() << "\n";
        return 1;
    }
}