// SAHUJI Cashier App - console point-of-sale for small shops.
//
// Build:  g++ -std=c++17 sahuji.cpp -o sahuji -lcrypto
//    or:  cmake -B build && cmake --build build
//
// Data files are kept in the current directory, or in $SAHUJI_DATA_DIR if set.
#include <iostream>

#include "sahuji_cli.hpp"

int main() {
    sahuji::App app(sahuji::Store::from_env(), std::cin, std::cout);
    return app.run();
}
