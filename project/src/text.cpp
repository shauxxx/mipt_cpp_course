#include "text.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace nano_edr {

namespace {
char ToLower(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool SameNoCase(char left, char right) {
    return ToLower(left) == ToLower(right);
}
}  // namespace

bool EqualLowerCase(const std::string& value1, const std::string& value2) {
    return std::ranges::equal(value1, value2, SameNoCase);
}

bool ContainsLowerCase(const std::string& value1, const std::string& value2) {
    if (value2.empty()) {
        return true;
    }
    return !std::ranges::search(value1, value2, SameNoCase).empty();
}

bool EndIsLowerCase(const std::string& value1, const std::string& value2) {
    if (value1.size() < value2.size()) {
        return false;
    }
    return std::equal(value2.rbegin(), value2.rend(), value1.rbegin(), SameNoCase);
}

bool StartIsLowerCase(const std::string& value2, const std::string& value1) {
    if (value1.size() < value2.size()) {
        return false;
    }
    return std::equal(value2.begin(), value2.end(), value1.begin(), SameNoCase);
}

}  // namespace nano_edr