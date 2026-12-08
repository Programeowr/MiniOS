#include "minios/kernel.hpp"
#include "minios/shell.hpp"

#include <iostream>

int main(int argc, char** argv) try {
    return minios::run_shell(argc, argv);
} catch (const std::exception& error) {
    std::cerr << "MiniOS error " << minios::printable(error.what()) << '\n';
    return 1;
}
