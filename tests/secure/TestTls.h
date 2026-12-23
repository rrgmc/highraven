#pragma once

#include "secure/TestServer.h"
#include "support/TestParts.h"

namespace highraven
{

// For the main() of a test that uses TLS, before anything else: takes the system's own TLS, or the
// one that HIGHRAVEN_TEST_TLS names. False when that one is not here, and then the test ends with
// kSkipped.
bool chooseTestTls();

inline constexpr int kSkipped = 77;

} // namespace highraven

// QTEST_GUILESS_MAIN with the choice of TLS.
#define HIGHRAVEN_TLS_TEST_MAIN(TestClass)                                                         \
    int main(int argc, char **argv)                                                                \
    {                                                                                              \
        QTest::Internal::callInitMain<TestClass>(); /* as QTEST_GUILESS_MAIN */                    \
        QCoreApplication app(argc, argv);                                                          \
        if (!highraven::chooseTestTls())                                                           \
            return highraven::kSkipped;                                                            \
        int result = 0;                                                                            \
        {                                                                                          \
            TestClass test;                                                                        \
            result =                                                                               \
                QTest::qExec(&test, highraven::testing::withPart(TestClass::staticMetaObject,      \
                                                                 QCoreApplication::arguments()));  \
        }                                                                                          \
        highraven::forgetTestIdentities();                                                         \
        return result;                                                                             \
    }
