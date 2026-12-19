#pragma once

// Mini framework de tests sin dependencias externas.

#include <cmath>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace amt::test
{
    struct TestCase
    {
        std::string name;
        std::function<void()> body;
    };

    inline std::vector<TestCase>& registry()
    {
        static std::vector<TestCase> tests;
        return tests;
    }

    inline int& failureCount()
    {
        static int failures = 0;
        return failures;
    }

    struct Registrar
    {
        Registrar (const char* name, std::function<void()> body)
        {
            registry().push_back ({ name, std::move (body) });
        }
    };

    inline void reportFailure (const char* file, int line, const std::string& message)
    {
        ++failureCount();
        std::cerr << "  FALLO " << file << ":" << line << "  " << message << "\n";
    }
}

#define AMT_CONCAT_INNER(a, b) a##b
#define AMT_CONCAT(a, b) AMT_CONCAT_INNER(a, b)

#define TEST_CASE(name)                                                              \
    static void AMT_CONCAT(amtTest_, __LINE__)();                                    \
    static const amt::test::Registrar AMT_CONCAT(amtReg_, __LINE__) (name, &AMT_CONCAT(amtTest_, __LINE__)); \
    static void AMT_CONCAT(amtTest_, __LINE__)()

#define CHECK(cond)                                                                  \
    do { if (! (cond)) amt::test::reportFailure (__FILE__, __LINE__, "CHECK(" #cond ")"); } while (false)

// Como CHECK, pero si falla termina la prueba (para no seguir con datos que no existen)
#define REQUIRE(cond)                                                                \
    do { if (! (cond)) { amt::test::reportFailure (__FILE__, __LINE__, "REQUIRE(" #cond ")"); return; } } while (false)

#define CHECK_NEAR(actual, expected, tolerance)                                      \
    do {                                                                             \
        const double amtA = static_cast<double> (actual);                            \
        const double amtE = static_cast<double> (expected);                          \
        if (! (std::abs (amtA - amtE) <= static_cast<double> (tolerance)))           \
            amt::test::reportFailure (__FILE__, __LINE__,                            \
                std::string (#actual) + " = " + std::to_string (amtA)                \
                + ", esperado " + std::to_string (amtE) + " ± " + std::to_string (static_cast<double> (tolerance))); \
    } while (false)
