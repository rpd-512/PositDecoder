#ifndef RANDOM_UTILS_H
#define RANDOM_UTILS_H

#include "types"

inline thread_local mt19937 gen(random_device{}());

int randint(int low, int high) {
    uniform_int_distribution<> dist(low, high);
    return dist(gen);
}

double uniform(double low, double high) {
    uniform_real_distribution<> dist(low, high);
    return dist(gen);
}

string random_string(size_t length) {
    const string charset = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    string result;
    result.resize(length);
    for (size_t i = 0; i < length; ++i) {
        result[i] = charset[randint(0, charset.size() - 1)];
    }
    return result;
}

#endif