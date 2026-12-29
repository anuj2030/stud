#include "core/FoundationDesigner.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace stud {

namespace {

constexpr double kPi = 3.14159265358979323846;

// IS 456:2000 Table 19 formula (SP 16 approximation) for shear strength tau_c (MPa)
double is456TauC(double fckMpa, double ptPercent) {
    const double pt = std::clamp(ptPercent, 0.15, 3.0);
    const double beta = std::max(1.0, (0.8 * fckMpa) / (6.89 * pt));
    return (0.85 * std::sqrt(0.8 * fckMpa) * (std::sqrt(1.0 + 5.0 * beta) - 1.0)) / (6.0 * beta);
}

// Required tensile reinforcement (mm^2) for a strip of width bMm, effective depth dMm,
// factored moment muKnM (kNm), concrete fck/f'c (MPa), steel fy (MPa).
double requiredSteelMm2(FoundationCode code, double muKnM, double bMm, double dMm,
                        double overallDMm, double fckMpa, double fyMpa) {
    const double minPct = (code == FoundationCode::IS456) ? 0.0012 : 0.0018;
    const double asMin = minPct * bMm * overallDMm;
    if (muKnM <= 1e-6 || dMm <= 1.0) return asMin;

    const double muNmm = muKnM * 1.0e6;
    if (code == FoundationCode::IS456) {
        // 0.87 fy As d (1 - As fy / (b d fck)) = Mu
        // Let k = Mu / (0.87 fy b d^2 * fck/fy) => standard quadratic
        const double disc = 1.0 - (4.598 * muNmm) / (fckMpa * bMm * dMm * dMm);
        if (disc <= 0.0) {
            // Section under-depth for singly reinforced bending
            return std::max(asMin, 0.04 * bMm * dMm);
        }
        const double as = (0.5 * fckMpa / fyMpa) * (1.0 - std::sqrt(disc)) * bMm * dMm;
        return std::max(as, asMin);
    } else {
        // ACI 318: phi * Mn = 0.90 * As * fy * (d - 0.5 * As * fy / (0.85 * f'c * b))
        const double coeff = (0.5 * fyMpa) / (0.85 * fckMpa * bMm);
        const double rhs = muNmm / (0.90 * fyMpa);
        // coeff * As^2 - d * As + rhs = 0
        const double disc = dMm * dMm - 4.0 * coeff * rhs;
        if (disc <= 0.0) {
            return std::max(asMin, 0.04 * bMm * dMm);
        }
        const double as = (dMm - std::sqrt(disc)) / (2.0 * coeff);
        return std::max(as, asMin);
    }
}

int practicalSpacingMm(double asPerMeterMm2, double barDiaMm) {
    const double areaOneBar = kPi * barDiaMm * barDiaMm / 4.0;
    const double raw = (asPerMeterMm2 > 1e-6) ? (1000.0 * areaOneBar / asPerMeterMm2) : 300.0;
    // Cap spacing at 300 mm and round DOWN to nearest 10 mm (minimum 75 mm)
    int sp = static_cast<int>(std::floor(std::min(raw, 300.0) / 10.0)) * 10;
    return std::max(75, sp);
}

std::string formatRebar(double barDiaMm, int spacingMm) {
    std::ostringstream os;
    os << "\xC3\x98" << static_cast<int>(std::round(barDiaMm)) << " @ " << spacingMm << " c/c";
    return os.str();
}

void inferColumnSize(const StructuralModel& model, int nodeId, double& outCx, double& outCz) {
    outCx = 0.45;
    outCz = 0.45;
    for (const auto& b : model.beams) {
        if (b.nodeI != nodeId && b.nodeJ != nodeId) continue;
        const Node* ni = model.findNode(b.nodeI);
        const Node* nj = model.findNode(b.nodeJ);
        if (!ni || !nj) continue;
        const Vec3 d = Vec3{nj->x - ni->x, nj->y - ni->y, nj->z - ni->z}.normalized();
        if (std::abs(d.y) > 0.85) {
            if (const SectionProperty* prop = model.findProperty(b.propertyId)) {
                outCx = std::max(0.15, prop->yd);
                outCz = std::max(0.15, prop->zd);
            }
            return;
        }
    }
}

} // namespace

std::string FoundationDesigner::codeName(FoundationCode code) {
    return (code == FoundationCode::IS456) ? "IS 456:2000" : "ACI 318-19";
}

FoundationDesignSummary FoundationDesigner::designAll(const StructuralModel& model,
                                                      int loadCaseId,
                                                      const FoundationDesignParams& params) {
    FoundationDesignSummary summary;
    summary.loadCaseId = loadCaseId;
    summary.code = params.code;

    std::ostringstream log;
    log << "==================================================\n";
    log << "  Isolated Footing Design (" << codeName(params.code) << ")\n";
    log << "  Load Case: " << loadCaseId
        << "  SBC=" << std::fixed << std::setprecision(1) << params.sbcKpa << " kN/m^2"
        << "  fck/f'c=" << params.fckMpa << " MPa  fy=" << params.fyMpa << " MPa"
        << "  LF=" << std::setprecision(2) << params.loadFactor << "\n";
    log << "==================================================\n";

    if (!model.results.valid) {
        summary.log = "Run structural analysis first (F5) to compute support reactions.\n";
        return summary;
    }
    auto itCase = model.results.caseResults.find(loadCaseId);
    if (itCase == model.results.caseResults.end()) {
        summary.log = "Active load case has no solved reactions.\n";
        return summary;
    }

    const auto& lcr = itCase->second;
    const double step = std::max(0.05, params.dimStepM);
    const double minW = std::max(0.60, params.minWidthM);
    const double maxW = std::max(minW, params.maxWidthM);
    const double minD = std::max(0.25, params.minDepthM);
    const double maxD = std::max(minD, params.maxDepthM);

    for (const auto& [nodeId, rx] : lcr.reactions) {
        const Node* nd = model.findNode(nodeId);
        if (!nd) continue;

        FootingResult fr;
        fr.nodeId = nodeId;
        fr.position = {nd->x, nd->y, nd->z};
        inferColumnSize(model, nodeId, fr.colX, fr.colZ);

        // Upward support reaction FY is compression on the footing
        fr.axialP = rx[1];
        const double fx = std::abs(rx[0]);
        const double fz = std::abs(rx[2]);
        const double mx = std::abs(rx[3]);
        const double mz = std::abs(rx[5]);

        if (fr.axialP <= 1e-3) {
            fr.lengthX = minW;
            fr.widthZ = minW;
            fr.depth = minD;
            fr.effDepth = std::max(0.10, minD - (params.clearCoverMm + params.barDiaMm) / 1000.0);
            fr.concreteVol = fr.lengthX * fr.widthZ * fr.depth;
            fr.status = "UPLIFT";
            fr.note = "Net uplift reaction — check tie/anchor or tension pile.";
            summary.footings.push_back(fr);
            summary.totalConcreteVol += fr.concreteVol;
            ++summary.failCount;
            log << "J" << nodeId << ": UPLIFT (FY=" << std::setprecision(1) << fr.axialP << " kN)\n";
            continue;
        }

        // Aspect ratio follows column aspect ratio so overhangs are roughly equal
        const double aspect = std::clamp(fr.colX / std::max(0.15, fr.colZ), 0.7, 1.5);
        double L = minW;
        double B = minW;
        double D = minD;

        // Initial area estimate including 10% self-weight allowance
        const double sbcEff = std::max(20.0, params.sbcKpa);
        const double reqArea = (1.10 * fr.axialP) / sbcEff;
        const double initB = std::max(minW, std::sqrt(reqArea / aspect));
        B = std::ceil(initB / step) * step;
        L = std::ceil((B * aspect) / step) * step;

        // Step 1: Size L x B for soil bearing pressure (at base depth D)
        auto evalBearing = [&](double lVal, double bVal, double dVal, double& qMax, double& qMin, double& qAllow,
                               double& mbX, double& mbZ) {
            const double A = lVal * bVal;
            const double soilOver = std::max(0.0, params.foundingDepthM - dVal);
            // Gross allowable pressure = Net SBC + overburden
            qAllow = params.sbcKpa + params.soilDensity * soilOver;
            const double pSelf = params.concDensity * A * dVal + params.soilDensity * std::max(0.0, A - fr.colX * fr.colZ) * soilOver;
            const double pTot = fr.axialP + pSelf;
            mbX = mx + fz * dVal;
            mbZ = mz + fx * dVal;
            const double Zx = (lVal * bVal * bVal) / 6.0;
            const double Zz = (bVal * lVal * lVal) / 6.0;
            const double qAvg = pTot / A;
            const double dq = mbX / Zx + mbZ / Zz;
            qMax = qAvg + dq;
            qMin = qAvg - dq;
        };

        bool bearingOk = false;
        for (int iter = 0; iter < 200; ++iter) {
            double qMax = 0, qMin = 0, qAllow = 0, mbX = 0, mbZ = 0;
            evalBearing(L, B, D, qMax, qMin, qAllow, mbX, mbZ);
            if (qMax <= qAllow && qMin >= 0.0) {
                bearingOk = true;
                break;
            }
            if (L >= maxW && B >= maxW) break;
            // Grow the dimension resisting the larger bending moment (or both if balanced)
            if ((mbZ / std::max(1.0, L)) >= (mbX / std::max(1.0, B)) && L < maxW) {
                L = std::min(maxW, L + step);
            } else if (B < maxW) {
                B = std::min(maxW, B + step);
            } else {
                L = std::min(maxW, L + step);
            }
        }

        // Step 2: Auto-size overall depth D for one-way and two-way (punching) shear
        bool shearOk = false;
        double dEff = 0.0;
        double oneWayRatio = 0.0;
        double punchRatio = 0.0;
        double asXPerM = 0.0;
        double asZPerM = 0.0;

        for (D = minD; D <= maxD + 1e-6; D += step) {
            dEff = D - (params.clearCoverMm + params.barDiaMm) / 1000.0;
            if (dEff < 0.15) continue;

            double qMax = 0, qMin = 0, qAllow = 0, mbX = 0, mbZ = 0;
            evalBearing(L, B, D, qMax, qMin, qAllow, mbX, mbZ);

            // Factored net upward soil pressure for structural strength design
            const double A = L * B;
            const double Zx = (L * B * B) / 6.0;
            const double Zz = (B * L * L) / 6.0;
            const double quAvg = params.loadFactor * (fr.axialP / A);
            const double quMax = params.loadFactor * (fr.axialP / A + mbX / Zx + mbZ / Zz);
            // Conservative linear pressure used across cantilever strips
            const double quDesign = 0.5 * (quAvg + quMax);

            // Bending moments at column faces (kNm per full width B or L)
            const double cantX = std::max(0.0, 0.5 * (L - fr.colX));
            const double cantZ = std::max(0.0, 0.5 * (B - fr.colZ));
            const double muX = quDesign * B * (0.5 * cantX * cantX);
            const double muZ = quDesign * L * (0.5 * cantZ * cantZ);

            const double asXTot = requiredSteelMm2(params.code, muX, B * 1000.0, dEff * 1000.0,
                                                   D * 1000.0, params.fckMpa, params.fyMpa);
            const double asZTot = requiredSteelMm2(params.code, muZ, L * 1000.0, dEff * 1000.0,
                                                   D * 1000.0, params.fckMpa, params.fyMpa);
            asXPerM = asXTot / B;
            asZPerM = asZTot / L;

            // One-way shear at dEff from column face
            const double shearSpanX = std::max(0.0, cantX - dEff);
            const double shearSpanZ = std::max(0.0, cantZ - dEff);
            const double vuX = quDesign * B * shearSpanX; // kN
            const double vuZ = quDesign * L * shearSpanZ; // kN

            // Punching shear at dEff/2 from column face
            const double px = fr.colX + dEff;
            const double pz = fr.colZ + dEff;
            const double b0 = 2.0 * (px + pz); // m
            const double vup = std::max(0.0, quAvg * (A - px * pz)); // kN

            const double ptX = (100.0 * asXTot) / (B * 1000.0 * dEff * 1000.0);
            const double ptZ = (100.0 * asZTot) / (L * 1000.0 * dEff * 1000.0);

            if (params.code == FoundationCode::IS456) {
                const double tauVX = (vuX * 1000.0) / (B * 1000.0 * dEff * 1000.0); // MPa
                const double tauVZ = (vuZ * 1000.0) / (L * 1000.0 * dEff * 1000.0);
                const double tauCX = is456TauC(params.fckMpa, ptX);
                const double tauCZ = is456TauC(params.fckMpa, ptZ);
                oneWayRatio = std::max(tauVX / tauCX, tauVZ / tauCZ);

                const double betaC = std::min(fr.colX, fr.colZ) / std::max(fr.colX, fr.colZ);
                const double ks = std::min(1.0, 0.5 + betaC);
                const double tauCP = ks * 0.25 * std::sqrt(params.fckMpa);
                const double tauVP = (vup * 1000.0) / (b0 * 1000.0 * dEff * 1000.0);
                punchRatio = tauVP / tauCP;
            } else {
                // ACI 318-19 (SI units: MPa, mm)
                const double phiVcX = (0.75 * 0.17 * std::sqrt(params.fckMpa) * (B * 1000.0) * (dEff * 1000.0)) / 1000.0;
                const double phiVcZ = (0.75 * 0.17 * std::sqrt(params.fckMpa) * (L * 1000.0) * (dEff * 1000.0)) / 1000.0;
                oneWayRatio = std::max(vuX / std::max(1e-6, phiVcX), vuZ / std::max(1e-6, phiVcZ));

                const double beta = std::max(fr.colX, fr.colZ) / std::max(0.05, std::min(fr.colX, fr.colZ));
                const double vc1 = 0.33;
                const double vc2 = 0.17 * (1.0 + 2.0 / beta);
                const double vc3 = 0.083 * (40.0 * dEff / b0 + 2.0);
                const double vcPunch = std::min({vc1, vc2, vc3}) * std::sqrt(params.fckMpa);
                const double phiVcP = (0.75 * vcPunch * (b0 * 1000.0) * (dEff * 1000.0)) / 1000.0;
                punchRatio = vup / std::max(1e-6, phiVcP);
            }

            if (oneWayRatio <= 1.0 && punchRatio <= 1.0) {
                shearOk = true;
                break;
            }
        }
        if (D > maxD) D = maxD;

        double qMax = 0, qMin = 0, qAllow = 0, mbX = 0, mbZ = 0;
        evalBearing(L, B, D, qMax, qMin, qAllow, mbX, mbZ);

        fr.lengthX = L;
        fr.widthZ = B;
        fr.depth = D;
        fr.effDepth = dEff;
        fr.momentBaseX = mbX;
        fr.momentBaseZ = mbZ;
        fr.qMax = qMax;
        fr.qMin = qMin;
        fr.qAllow = qAllow;
        fr.bearingRatio = qMax / std::max(1.0, qAllow);
        fr.hasTension = (qMin < -1e-3);
        fr.oneWayRatio = oneWayRatio;
        fr.punchRatio = punchRatio;
        fr.asX = asXPerM;
        fr.asZ = asZPerM;
        fr.spacingX = practicalSpacingMm(asXPerM, params.barDiaMm);
        fr.spacingZ = practicalSpacingMm(asZPerM, params.barDiaMm);
        fr.rebarX = formatRebar(params.barDiaMm, fr.spacingX);
        fr.rebarZ = formatRebar(params.barDiaMm, fr.spacingZ);
        fr.concreteVol = L * B * D;

        if (bearingOk && shearOk && !fr.hasTension && fr.bearingRatio <= 1.0) {
            fr.status = "PASS";
            ++summary.passCount;
        } else {
            fr.status = "FAIL";
            ++summary.failCount;
            if (!bearingOk || fr.bearingRatio > 1.0) fr.note += "Bearing exceeded. ";
            if (fr.hasTension) fr.note += "Partial uplift (qMin < 0). ";
            if (!shearOk) fr.note += "Shear exceeded at max D. ";
        }

        summary.totalConcreteVol += fr.concreteVol;
        summary.footings.push_back(fr);

        log << "J" << nodeId << ": "
            << std::fixed << std::setprecision(2) << L << "x" << B << "x" << D << " m | "
            << "P=" << std::setprecision(1) << fr.axialP << " kN | "
            << "qMax=" << qMax << "/" << qAllow << " kPa | "
            << "1W=" << std::setprecision(2) << oneWayRatio
            << " P=" << punchRatio << " | "
            << fr.rebarX << " | " << fr.status << "\n";
    }

    log << "Summary: " << summary.passCount << " PASS, " << summary.failCount << " FAIL, "
        << "Total Concrete = " << std::fixed << std::setprecision(2) << summary.totalConcreteVol << " m^3\n";
    summary.log = log.str();
    return summary;
}

} // namespace stud
