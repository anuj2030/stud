#pragma once

#include "core/StructuralModel.hpp"

#include <string>

namespace stud {

class StructuralSolver {
public:
    static std::string activeBackendName();
    static bool solve(StructuralModel& model, std::string& outError);
};

} // namespace stud
