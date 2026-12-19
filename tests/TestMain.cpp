#include "TestFramework.h"

int main()
{
    int failedTests = 0;

    for (const auto& test : amt::test::registry())
    {
        const int before = amt::test::failureCount();
        std::cout << "[ RUN  ] " << test.name << "\n";

        try
        {
            test.body();
        }
        catch (const std::exception& e)
        {
            amt::test::reportFailure (__FILE__, __LINE__, std::string ("excepción: ") + e.what());
        }

        const bool ok = amt::test::failureCount() == before;
        if (! ok)
            ++failedTests;

        std::cout << (ok ? "[  OK  ] " : "[FALLO ] ") << test.name << "\n";
    }

    std::cout << "\n" << amt::test::registry().size() << " tests, " << failedTests << " fallidos\n";
    return failedTests == 0 ? 0 : 1;
}
