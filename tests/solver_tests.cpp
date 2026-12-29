#include "core/FoundationDesigner.hpp"
#include "core/Solver.hpp"
#include "core/StdParser.hpp"
#include "core/StructuralModel.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>

using namespace stud;

static void checkNear(const char* name, double actual, double expected, double tol) {
    const double err = std::abs(actual - expected);
    std::cout << (err <= tol ? "[PASS] " : "[FAIL] ") << name
              << ": actual=" << actual << " expected=" << expected << " err=" << err << "\n";
    assert(err <= tol);
}

int main() {
    std::cout << "Testing backend: " << StructuralSolver::activeBackendName() << "\n\n";

    // Test 1: Cantilever under tip downward load P = -10 kN, L = 4 m
    {
        StructuralModel m;
        Material mat; mat.name = "STEEL"; mat.E = 2.0e8; mat.poisson = 0.3; mat.density = 0.0;
        m.materials.push_back(mat);
        auto sec = SectionProperty::makeRectangular(1, 0.30, 0.20, "R");
        m.properties.push_back(sec);
        m.nodes.push_back({1, 0, 0, 0});
        m.nodes.push_back({2, 4, 0, 0});
        m.beams.push_back({1, 1, 2, 1, "STEEL", 0.0});
        m.supports.push_back(Support::makeFixed(1));
        LoadCase lc; lc.id = 1; lc.title = "TIP Y";
        lc.nodalLoads.push_back({2, 0, -10.0, 0, 0, 0, 0});
        m.loadCases.push_back(lc);

        std::string err;
        assert(StructuralSolver::solve(m, err));
        const auto& r = m.results.caseResults.at(1);
        const double L = 4.0, P = 10.0;
        checkNear("Cantilever Y tip deflection", r.displacements.at(2)[1], -(P * L * L * L) / (3.0 * mat.E * sec.iz), 1e-8);
        checkNear("Cantilever Y tip rotation", r.displacements.at(2)[5], -(P * L * L) / (2.0 * mat.E * sec.iz), 1e-8);
        checkNear("Cantilever Y fixed reaction FY", r.reactions.at(1)[1], P, 1e-6);
        checkNear("Cantilever Y fixed reaction MZ", r.reactions.at(1)[5], P * L, 1e-6);
    }

    // Test 2: Cantilever under out-of-plane tip load FZ = 10 kN (verifies dw/dx = -theta_y)
    {
        StructuralModel m;
        Material mat; mat.name = "STEEL"; mat.E = 2.0e8; mat.poisson = 0.3; mat.density = 0.0;
        m.materials.push_back(mat);
        auto sec = SectionProperty::makeRectangular(1, 0.30, 0.20, "R");
        m.properties.push_back(sec);
        m.nodes.push_back({1, 0, 0, 0});
        m.nodes.push_back({2, 4, 0, 0});
        m.beams.push_back({1, 1, 2, 1, "STEEL", 0.0});
        m.supports.push_back(Support::makeFixed(1));
        LoadCase lc; lc.id = 1; lc.title = "TIP Z";
        lc.nodalLoads.push_back({2, 0, 0, 10.0, 0, 0, 0});
        m.loadCases.push_back(lc);

        std::string err;
        assert(StructuralSolver::solve(m, err));
        const auto& r = m.results.caseResults.at(1);
        const double L = 4.0, P = 10.0;
        checkNear("Cantilever Z tip deflection", r.displacements.at(2)[2], (P * L * L * L) / (3.0 * mat.E * sec.iy), 1e-8);
        checkNear("Cantilever Z tip rotation ry", r.displacements.at(2)[4], -(P * L * L) / (2.0 * mat.E * sec.iy), 1e-8);
        checkNear("Cantilever Z fixed reaction FZ", r.reactions.at(1)[2], -P, 1e-6);
        checkNear("Cantilever Z fixed reaction MY", r.reactions.at(1)[4], P * L, 1e-6);
    }

    // Test 3: Simply supported beam under UDL w = -12 kN/m, L = 6 m
    {
        StructuralModel m;
        Material mat; mat.name = "CONC"; mat.E = 2.5e7; mat.poisson = 0.2; mat.density = 0.0;
        m.materials.push_back(mat);
        auto sec = SectionProperty::makeRectangular(1, 0.50, 0.30, "B");
        m.properties.push_back(sec);
        m.nodes.push_back({1, 0, 0, 0});
        m.nodes.push_back({2, 6, 0, 0});
        m.beams.push_back({1, 1, 2, 1, "CONC", 0.0});
        m.supports.push_back(Support::makePinned(1));
        Support s2 = Support::makeRollerY(2);
        s2.fixed[2] = true; // restrain Z translation
        s2.fixed[3] = true; // restrain torsion
        m.supports.push_back(s2);
        LoadCase lc; lc.id = 1; lc.title = "UDL";
        lc.memberLoads.push_back({1, -12.0, MemberLoadDir::GY});
        m.loadCases.push_back(lc);

        std::string err;
        assert(StructuralSolver::solve(m, err));
        const auto& r = m.results.caseResults.at(1);
        const double L = 6.0, w = 12.0;
        checkNear("Simple beam reaction FY1", r.reactions.at(1)[1], 0.5 * w * L, 1e-6);
        checkNear("Simple beam midspan Mz", r.beamResults.at(1).samples[5].momentZ, (w * L * L) / 8.0, 1e-5);
        checkNear("Simple beam midspan defl", r.beamResults.at(1).samples[5].displacement.y,
                  -(5.0 * w * std::pow(L, 4)) / (384.0 * mat.E * sec.iz), 1e-7);
    }

    // Test 4: Fixed-fixed beam under UDL w = -12 kN/m, L = 6 m
    {
        StructuralModel m;
        Material mat; mat.name = "CONC"; mat.E = 2.5e7; mat.poisson = 0.2; mat.density = 0.0;
        m.materials.push_back(mat);
        auto sec = SectionProperty::makeRectangular(1, 0.50, 0.30, "B");
        m.properties.push_back(sec);
        m.nodes.push_back({1, 0, 0, 0});
        m.nodes.push_back({2, 6, 0, 0});
        m.beams.push_back({1, 1, 2, 1, "CONC", 0.0});
        m.supports.push_back(Support::makeFixed(1));
        m.supports.push_back(Support::makeFixed(2));
        LoadCase lc; lc.id = 1; lc.title = "UDL";
        lc.memberLoads.push_back({1, -12.0, MemberLoadDir::GY});
        m.loadCases.push_back(lc);

        std::string err;
        assert(StructuralSolver::solve(m, err));
        const auto& r = m.results.caseResults.at(1);
        const double L = 6.0, w = 12.0;
        checkNear("Fixed beam end Mz(0)", r.beamResults.at(1).samples[0].momentZ, -(w * L * L) / 12.0, 1e-5);
        checkNear("Fixed beam mid Mz(L/2)", r.beamResults.at(1).samples[5].momentZ, (w * L * L) / 24.0, 1e-5);
    }

    // Test 5: Portal space frame STD round-trip + equilibrium check
    {
        StructuralModel orig;
        orig.loadDefaultPortalFrame();
        const std::string stdText = StdParser::toStdText(orig);
        StructuralModel reparsed;
        const auto pr = StdParser::parseFromText(stdText, reparsed);
        assert(pr.ok);
        assert(reparsed.nodes.size() == orig.nodes.size());
        assert(reparsed.beams.size() == orig.beams.size());

        std::string err;
        assert(StructuralSolver::solve(reparsed, err));
        for (const auto& [cid, lcr] : reparsed.results.caseResults) {
            for (int d = 0; d < 3; ++d) {
                assert(std::abs(lcr.equilibrium.residual[d]) < 1e-5);
            }
            std::cout << "[PASS] Portal Frame LC " << cid << " equilibrium ok, max|d|="
                      << (lcr.maxDisplacement * 1000.0) << " mm\n";
        }
    }

    // Test 6: Isolated footing design (IS 456 & ACI 318) on portal frame LC 4
    {
        StructuralModel m;
        m.loadDefaultPortalFrame();
        std::string err;
        assert(StructuralSolver::solve(m, err));

        FoundationDesignParams p;
        p.code = FoundationCode::IS456;
        p.sbcKpa = 150.0;
        p.fckMpa = 25.0;
        p.fyMpa = 500.0;
        auto isRes = FoundationDesigner::designAll(m, 4, p);
        assert(isRes.footings.size() == 6);
        assert(isRes.passCount == 6);
        assert(isRes.totalConcreteVol > 0.0);
        for (const auto& f : isRes.footings) {
            assert(f.qMax <= f.qAllow);
            assert(f.oneWayRatio <= 1.0);
            assert(f.punchRatio <= 1.0);
            assert(f.spacingX >= 75 && f.spacingX <= 300);
        }
        std::cout << "[PASS] IS 456 footings: " << isRes.passCount << "/6 PASS, concrete="
                  << isRes.totalConcreteVol << " m^3\n";

        p.code = FoundationCode::ACI318;
        auto aciRes = FoundationDesigner::designAll(m, 4, p);
        assert(aciRes.footings.size() == 6);
        assert(aciRes.passCount == 6);
        std::cout << "[PASS] ACI 318 footings: " << aciRes.passCount << "/6 PASS, concrete="
                  << aciRes.totalConcreteVol << " m^3\n";
    }

    std::cout << "\nALL SOLVER TESTS PASSED!\n";
    return 0;
}
