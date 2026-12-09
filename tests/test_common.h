#pragma once

#include <cstdlib>
#include <iostream>

#define AEGIS_CHECK(cond)                                                          \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::cerr << "CHECK FAILED at " << __FILE__ << ":" << __LINE__ << " -> " \
                      << #cond << "\n";                                            \
            std::abort();                                                          \
        }                                                                          \
    } while (0)
