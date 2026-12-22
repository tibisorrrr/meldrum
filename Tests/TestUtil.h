#pragma once
#include <cstdio>
#include <string>

static int g_failures = 0, g_checks = 0;

#define CHECK(cond)                                                                       \
    do                                                                                    \
    {                                                                                     \
        ++g_checks;                                                                       \
        if (! (cond))                                                                     \
        {                                                                                 \
            ++g_failures;                                                                 \
            std::printf ("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);               \
        }                                                                                 \
    } while (0)

#define CHECK_MSG(cond, msg)                                                              \
    do                                                                                    \
    {                                                                                     \
        ++g_checks;                                                                       \
        if (! (cond))                                                                     \
        {                                                                                 \
            ++g_failures;                                                                 \
            std::printf ("  FAIL %s:%d: %s  [%s]\n", __FILE__, __LINE__, #cond, std::string (msg).c_str()); \
        }                                                                                 \
    } while (0)

inline int finishTests (const char* name)
{
    std::printf ("%s: %d checks, %d failures\n", name, g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
