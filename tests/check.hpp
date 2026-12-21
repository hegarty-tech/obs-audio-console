#pragma once

#include <cstdio>

/* Plain checks: the bundled Qt has no QtTest, and assert() is compiled out of RelWithDebInfo. */
inline int g_failures = 0;

#define CHECK(expr)                                                                 \
	do {                                                                        \
		if (!(expr)) {                                                      \
			++g_failures;                                               \
			std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
		}                                                                   \
	} while (0)
