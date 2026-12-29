#pragma once

#include "core/StructuralModel.hpp"

#include <string>
#include <vector>

namespace stud {

enum class FoundationCode {
    IS456,
    ACI318
};

struct FoundationDesignParams {
    FoundationCode code = FoundationCode::IS456;
    double sbcKpa = 150.0;        // Allowable safe bearing capacity (kN/m^2)
    double fckMpa = 25.0;         // Concrete compressive strength fck / f'c (MPa)
    double fyMpa = 500.0;         // Steel yield strength fy (MPa)
    double foundingDepthM = 1.50; // Founding depth Df below ground (m)
    double soilDensity = 18.0;    // Soil unit weight (kN/m^3)
    double concDensity = 25.0;    // Concrete unit weight (kN/m^3)
    double minDepthM = 0.45;      // Initial / minimum footing overall depth D (m)
    double maxDepthM = 2.00;      // Maximum footing depth during auto-sizing (m)
    double minWidthM = 1.20;      // Minimum footing side L / B (m)
    double maxWidthM = 8.00;      // Maximum footing side L / B (m)
    double dimStepM = 0.05;       // Rounding increment for L, B, D (m)
    double clearCoverMm = 50.0;   // Clear cover to bottom reinforcement (mm)
    double barDiaMm = 12.0;       // Bottom reinforcement bar diameter (mm)
    double loadFactor = 1.0;      // Factored multiplier applied to reactions for strength checks (1.0 if comb is already factored)
};

struct FootingResult {
    int nodeId = 0;
    Vec3 position{};
    double colX = 0.45;   // Column dimension along global X (m)
    double colZ = 0.45;   // Column dimension along global Z (m)
    double lengthX = 1.2; // Footing dimension L along global X (m)
    double widthZ = 1.2;  // Footing dimension B along global Z (m)
    double depth = 0.45;  // Overall footing depth D (m)
    double effDepth = 0.39; // Effective depth d (m)

    double axialP = 0.0;      // Service vertical load FY (kN, compression +)
    double momentBaseX = 0.0; // Base moment about X: |MX| + |FZ|*D (kNm)
    double momentBaseZ = 0.0; // Base moment about Z: |MZ| + |FX|*D (kNm)
    double qMax = 0.0;        // Max gross bearing pressure (kN/m^2)
    double qMin = 0.0;        // Min gross bearing pressure (kN/m^2)
    double qAllow = 0.0;      // Gross allowable bearing pressure at base (kN/m^2)
    double bearingRatio = 0.0;

    double oneWayRatio = 0.0;  // Max(X, Z) one-way shear utilization
    double punchRatio = 0.0;   // Two-way punching shear utilization

    double asX = 0.0;      // Required steel along X (mm^2/m width)
    double asZ = 0.0;      // Required steel along Z (mm^2/m width)
    int spacingX = 150;    // Provided bar spacing along X (mm)
    int spacingZ = 150;    // Provided bar spacing along Z (mm)
    std::string rebarX;    // e.g. "Ø12 @ 150 c/c"
    std::string rebarZ;

    double concreteVol = 0.0; // L * B * D (m^3)
    bool hasTension = false;  // true if qMin < 0 (partial uplift)
    std::string status = "PASS"; // "PASS", "FAIL", "UPLIFT"
    std::string note;
};

struct FoundationDesignSummary {
    int loadCaseId = 0;
    FoundationCode code = FoundationCode::IS456;
    std::vector<FootingResult> footings;
    double totalConcreteVol = 0.0;
    int passCount = 0;
    int failCount = 0;
    std::string log;
};

class FoundationDesigner {
public:
    static std::string codeName(FoundationCode code);
    static FoundationDesignSummary designAll(const StructuralModel& model,
                                             int loadCaseId,
                                             const FoundationDesignParams& params);
};

} // namespace stud
