#pragma once

#include "core/StructuralModel.hpp"

#include <string>
#include <vector>

namespace stud {

struct ParseResult {
    bool ok = true;
    std::vector<std::string> warnings;
    std::vector<std::string> errors;
};

class StdParser {
public:
    static std::string toStdText(const StructuralModel& model);
    static ParseResult parseFromText(const std::string& text, StructuralModel& outModel);
};

} // namespace stud
