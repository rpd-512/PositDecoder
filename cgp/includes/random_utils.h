#ifndef RANDOM_UTILS_H
#define RANDOM_UTILS_H

#include "types.h"   // was #include "types" - missing extension, wouldn't compile

inline thread_local mt19937 gen(random_device{}());

inline int randint(int low, int high) {
    uniform_int_distribution<> dist(low, high);
    return dist(gen);
}

inline double uniform(double low, double high) {
    uniform_real_distribution<> dist(low, high);
    return dist(gen);
}

inline std::string random_string(size_t length) {
    const std::string charset = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::string result;
    result.resize(length);
    for (size_t i = 0; i < length; ++i) {
        result[i] = charset[randint(0, charset.size() - 1)];
    }
    return result;
}

#endif