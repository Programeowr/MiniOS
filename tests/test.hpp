#pragma once
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::cerr << __FILE__ << ':' << __LINE__ << ": " << #condition << '\n'; \
        std::exit(EXIT_FAILURE); \
    } \
} while (false)

class TestStorage {
public:
    TestStorage() {
        auto temporary = std::string(MINIOS_PROJECT_ROOT) + "/.minios-test-XXXXXX";
        if (!::mkdtemp(temporary.data())) throw std::runtime_error("cannot create test storage directory");
        path = temporary;
    }
    ~TestStorage() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
    TestStorage(const TestStorage&) = delete;
    TestStorage& operator=(const TestStorage&) = delete;
    std::string name() const { return path.filename().string(); }
    std::filesystem::path path;
};
