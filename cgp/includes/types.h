#ifndef TYPES_H
#define TYPES_H

#include <string>
#include <vector>
#include <array>
#include <algorithm>
#include <iostream>
#include <random>
#include <unordered_map>
#include <cstdint>
#include <stdexcept>

// The rest of this codebase (gate_info.h, random_utils.h) uses bare names
// like `string`, `mt19937`, `random_device` without a std:: prefix, so we
// pull std:: into scope here once, centrally, rather than repeating
// `using namespace std;` in every header.
using namespace std;

#endif