#include "core/StructuralModel.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace stud {

namespace {
constexpr double kPi = 3.14159265358979323846;

double rectTorsionJ(double a, double b) {
    // Roark approximation: a >= b
    const double hi = std::max(a, b);
    const double lo = std::min(a, b);
    if (hi <= 0.0 || lo <= 0.0) return 0.0;
    const double r = lo / hi;
    return hi * std::pow(lo, 3.0) * (1.0 / 3.0 - 0.21 * r * (1.0 - std::pow(r, 4.0) / 12.0));
}
} // namespace

void SectionProperty::computeFromDimensions() {
    switch (shape) {
    case SectionShape::Rectangular:
        ax = yd * zd;
        iz = (zd * std::pow(yd, 3.0)) / 12.0; // strong axis bending in local X-Y plane
        iy = (yd * std::pow(zd, 3.0)) / 12.0;
        ix = rectTorsionJ(yd, zd);
        break;
    case SectionShape::Circular: {
        const double d = yd;
        zd = d;
        ax = kPi * d * d / 4.0;
        iz = kPi * std::pow(d, 4.0) / 64.0;
        iy = iz;
        ix = 2.0 * iz;
        break;
    }
    case SectionShape::ISection: {
        const double hw = std::max(0.0, yd - 2.0 * tf);
        ax = 2.0 * zd * tf + hw * tw;
        iz = (zd * std::pow(yd, 3.0) - (zd - tw) * std::pow(hw, 3.0)) / 12.0;
        iy = (2.0 * tf * std::pow(zd, 3.0) + hw * std::pow(tw, 3.0)) / 12.0;
        ix = (2.0 * zd * std::pow(tf, 3.0) + (yd - tf) * std::pow(tw, 3.0)) / 3.0;
        break;
    }
    case SectionShape::Custom:
        break;
    }
}

SectionProperty SectionProperty::makeRectangular(int id, double yd, double zd, const std::string& name) {
    SectionProperty p;
    p.id = id;
    p.shape = SectionShape::Rectangular;
    p.yd = yd;
    p.zd = zd;
    if (name.empty()) {
        std::ostringstream os;
        os << "PRIS YD " << std::fixed << std::setprecision(2) << yd << " ZD " << zd;
        p.name = os.str();
    } else {
        p.name = name;
    }
    p.computeFromDimensions();
    return p;
}

SectionProperty SectionProperty::makeCircular(int id, double diameter, const std::string& name) {
    SectionProperty p;
    p.id = id;
    p.shape = SectionShape::Circular;
    p.yd = diameter;
    p.zd = diameter;
    if (name.empty()) {
        std::ostringstream os;
        os << "PRIS YD " << std::fixed << std::setprecision(2) << diameter << " (CIRC)";
        p.name = os.str();
    } else {
        p.name = name;
    }
    p.computeFromDimensions();
    return p;
}

SectionProperty SectionProperty::makeISection(int id, double d, double bf, double tf, double tw, const std::string& name) {
    SectionProperty p;
    p.id = id;
    p.shape = SectionShape::ISection;
    p.yd = d;
    p.zd = bf;
    p.tf = tf;
    p.tw = tw;
    p.name = name.empty() ? "ISMB" : name;
    p.computeFromDimensions();
    return p;
}

SectionProperty SectionProperty::makeCustom(int id, const std::string& name, double ax, double iz, double iy, double ix,
                                            double yd, double zd) {
    SectionProperty p;
    p.id = id;
    p.shape = SectionShape::Custom;
    p.name = name;
    p.ax = ax;
    p.iz = iz;
    p.iy = iy;
    p.ix = ix;
    p.yd = yd;
    p.zd = zd;
    return p;
}

Support Support::makeFixed(int nodeId) {
    return Support{nodeId, SupportType::Fixed, {true, true, true, true, true, true}};
}

Support Support::makePinned(int nodeId) {
    return Support{nodeId, SupportType::Pinned, {true, true, true, false, false, false}};
}

Support Support::makeRollerY(int nodeId) {
    return Support{nodeId, SupportType::RollerY, {false, true, false, false, false, false}};
}

std::string Support::typeLabel() const {
    if (fixed[0] && fixed[1] && fixed[2] && fixed[3] && fixed[4] && fixed[5]) return "FIXED";
    if (fixed[0] && fixed[1] && fixed[2] && !fixed[3] && !fixed[4] && !fixed[5]) return "PINNED";
    if (!fixed[0] && fixed[1] && !fixed[2] && !fixed[3] && !fixed[4] && !fixed[5]) return "ROLLER Y";
    return "FIXED BUT";
}

void StructuralModel::clear() {
    nodes.clear();
    beams.clear();
    materials.clear();
    properties.clear();
    supports.clear();
    loadCases.clear();
    results = AnalysisResults{};
}

void StructuralModel::loadDefaultPortalFrame() {
    clear();
    job = JobInfo{};
    job.jobName = "2-Bay 2-Story Portal Space Frame";
    job.structureType = "SPACE";
    job.lengthUnit = "METER";
    job.forceUnit = "KN";
    job.date = "29-Dec-26";

    // Materials
    Material concrete;
    concrete.name = "CONCRETE";
    concrete.E = 2.5e7;
    concrete.poisson = 0.2;
    concrete.density = 25.0;
    concrete.fy = 25000.0;
    materials.push_back(concrete);

    Material steel;
    steel.name = "STEEL";
    steel.E = 2.05e8;
    steel.poisson = 0.3;
    steel.density = 78.5;
    steel.fy = 250000.0;
    materials.push_back(steel);

    // Sections
    properties.push_back(SectionProperty::makeRectangular(1, 0.45, 0.45, "COL 450x450"));
    properties.push_back(SectionProperty::makeRectangular(2, 0.50, 0.30, "BEAM 500x300"));
    properties.push_back(SectionProperty::makeISection(3, 0.300, 0.140, 0.0124, 0.0075, "ISMB 300"));

    // 3x2 grid x 3 levels (18 joints)
    const double xs[3] = {0.0, 6.0, 12.0};
    const double zs[2] = {0.0, 5.0};
    const double ys[3] = {0.0, 3.5, 7.0};
    int id = 1;
    for (int iy = 0; iy < 3; ++iy) {
        for (int iz = 0; iz < 2; ++iz) {
            for (int ix = 0; ix < 3; ++ix) {
                nodes.push_back({id++, xs[ix], ys[iy], zs[iz]});
            }
        }
    }

    int bid = 1;
    // Columns (story 1 & story 2)
    for (int i = 1; i <= 6; ++i) {
        beams.push_back({bid++, i, i + 6, 1, "CONCRETE", 0.0});
    }
    for (int i = 7; i <= 12; ++i) {
        beams.push_back({bid++, i, i + 6, 1, "CONCRETE", 0.0});
    }
    // Level 1 beams (X then Z)
    beams.push_back({bid++, 7, 8, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 8, 9, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 10, 11, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 11, 12, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 7, 10, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 8, 11, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 9, 12, 2, "CONCRETE", 0.0});
    // Level 2 beams (X then Z)
    beams.push_back({bid++, 13, 14, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 14, 15, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 16, 17, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 17, 18, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 13, 16, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 14, 17, 2, "CONCRETE", 0.0});
    beams.push_back({bid++, 15, 18, 2, "CONCRETE", 0.0});

    // Supports at ground level
    for (int i = 1; i <= 6; ++i) {
        supports.push_back(Support::makeFixed(i));
    }

    // Load Case 1: Dead Load
    LoadCase dl;
    dl.id = 1;
    dl.type = "Dead";
    dl.title = "DEAD LOAD";
    dl.selfWeight = {true, MemberLoadDir::GY, -1.0};
    for (int b = 13; b <= 16; ++b) dl.memberLoads.push_back({b, -18.0, MemberLoadDir::GY});
    for (int b = 17; b <= 19; ++b) dl.memberLoads.push_back({b, -12.0, MemberLoadDir::GY});
    for (int b = 20; b <= 23; ++b) dl.memberLoads.push_back({b, -12.0, MemberLoadDir::GY});
    for (int b = 24; b <= 26; ++b) dl.memberLoads.push_back({b, -8.0, MemberLoadDir::GY});
    loadCases.push_back(dl);

    // Load Case 2: Live Load
    LoadCase ll;
    ll.id = 2;
    ll.type = "Live";
    ll.title = "LIVE LOAD";
    for (int b = 13; b <= 16; ++b) ll.memberLoads.push_back({b, -10.0, MemberLoadDir::GY});
    for (int b = 17; b <= 19; ++b) ll.memberLoads.push_back({b, -6.0, MemberLoadDir::GY});
    for (int b = 20; b <= 23; ++b) ll.memberLoads.push_back({b, -6.0, MemberLoadDir::GY});
    for (int b = 24; b <= 26; ++b) ll.memberLoads.push_back({b, -4.0, MemberLoadDir::GY});
    loadCases.push_back(ll);

    // Load Case 3: Lateral Wind X
    LoadCase wl;
    wl.id = 3;
    wl.type = "Wind";
    wl.title = "LATERAL WIND X";
    wl.nodalLoads.push_back({7, 22.0, 0.0, 0.0, 0.0, 0.0, 0.0});
    wl.nodalLoads.push_back({10, 22.0, 0.0, 0.0, 0.0, 0.0, 0.0});
    wl.nodalLoads.push_back({13, 30.0, 0.0, 0.0, 0.0, 0.0, 0.0});
    wl.nodalLoads.push_back({16, 30.0, 0.0, 0.0, 0.0, 0.0, 0.0});
    loadCases.push_back(wl);

    // Load Comb 4: 1.2DL + 1.2LL + 1.2WL
    LoadCase comb;
    comb.id = 4;
    comb.type = "Combination";
    comb.title = "1.2DL + 1.2LL + 1.2WL";
    comb.isCombination = true;
    comb.combFactors = {{1, 1.2}, {2, 1.2}, {3, 1.2}};
    loadCases.push_back(comb);
}

const Node* StructuralModel::findNode(int id) const {
    for (const auto& n : nodes) if (n.id == id) return &n;
    return nullptr;
}

Node* StructuralModel::findNode(int id) {
    for (auto& n : nodes) if (n.id == id) return &n;
    return nullptr;
}

const Beam* StructuralModel::findBeam(int id) const {
    for (const auto& b : beams) if (b.id == id) return &b;
    return nullptr;
}

Beam* StructuralModel::findBeam(int id) {
    for (auto& b : beams) if (b.id == id) return &b;
    return nullptr;
}

const Material* StructuralModel::findMaterial(const std::string& name) const {
    for (const auto& m : materials) {
        if (m.name == name) return &m;
    }
    return materials.empty() ? nullptr : &materials.front();
}

const SectionProperty* StructuralModel::findProperty(int id) const {
    for (const auto& p : properties) if (p.id == id) return &p;
    return properties.empty() ? nullptr : &properties.front();
}

SectionProperty* StructuralModel::findProperty(int id) {
    for (auto& p : properties) if (p.id == id) return &p;
    return properties.empty() ? nullptr : &properties.front();
}

const Support* StructuralModel::findSupport(int nodeId) const {
    for (const auto& s : supports) if (s.nodeId == nodeId) return &s;
    return nullptr;
}

Support* StructuralModel::findSupport(int nodeId) {
    for (auto& s : supports) if (s.nodeId == nodeId) return &s;
    return nullptr;
}

const LoadCase* StructuralModel::findLoadCase(int id) const {
    for (const auto& lc : loadCases) if (lc.id == id) return &lc;
    return nullptr;
}

LoadCase* StructuralModel::findLoadCase(int id) {
    for (auto& lc : loadCases) if (lc.id == id) return &lc;
    return nullptr;
}

double StructuralModel::beamLength(const Beam& b) const {
    const Node* ni = findNode(b.nodeI);
    const Node* nj = findNode(b.nodeJ);
    if (!ni || !nj) return 0.0;
    const Vec3 d{nj->x - ni->x, nj->y - ni->y, nj->z - ni->z};
    return d.norm();
}

bool StructuralModel::computeLocalAxes(const Beam& b, Vec3& ex, Vec3& ey, Vec3& ez) const {
    const Node* ni = findNode(b.nodeI);
    const Node* nj = findNode(b.nodeJ);
    if (!ni || !nj) return false;
    Vec3 d{nj->x - ni->x, nj->y - ni->y, nj->z - ni->z};
    const double len = d.norm();
    if (len < 1e-12) return false;

    ex = d * (1.0 / len);

    // STUD Y-up convention:
    // For non-vertical members, local z is horizontal (ex x global Y).
    // For vertical members (parallel to global Y), local z aligns with global Z.
    const Vec3 globalY{0.0, 1.0, 0.0};
    if (std::abs(ex.dot(globalY)) > 0.999) {
        // Vertical member
        if (ex.y > 0.0) {
            ez = Vec3{0.0, 0.0, 1.0};
            ey = ez.cross(ex).normalized();
        } else {
            ez = Vec3{0.0, 0.0, 1.0};
            ey = ez.cross(ex).normalized();
        }
    } else {
        ez = ex.cross(globalY).normalized();
        ey = ez.cross(ex).normalized();
    }

    if (std::abs(b.betaAngleDeg) > 1e-9) {
        const double rad = b.betaAngleDeg * kPi / 180.0;
        const double c = std::cos(rad);
        const double s = std::sin(rad);
        const Vec3 newY = ey * c + ez * s;
        const Vec3 newZ = ey * (-s) + ez * c;
        ey = newY.normalized();
        ez = newZ.normalized();
    }
    return true;
}

void StructuralModel::computeBoundingBox(Vec3& outMin, Vec3& outMax) const {
    if (nodes.empty()) {
        outMin = {0.0, 0.0, 0.0};
        outMax = {10.0, 5.0, 5.0};
        return;
    }
    outMin = {nodes[0].x, nodes[0].y, nodes[0].z};
    outMax = outMin;
    for (const auto& n : nodes) {
        outMin.x = std::min(outMin.x, n.x);
        outMin.y = std::min(outMin.y, n.y);
        outMin.z = std::min(outMin.z, n.z);
        outMax.x = std::max(outMax.x, n.x);
        outMax.y = std::max(outMax.y, n.y);
        outMax.z = std::max(outMax.z, n.z);
    }
}

int StructuralModel::nextNodeId() const {
    int m = 0;
    for (const auto& n : nodes) m = std::max(m, n.id);
    return m + 1;
}

int StructuralModel::nextBeamId() const {
    int m = 0;
    for (const auto& b : beams) m = std::max(m, b.id);
    return m + 1;
}

int StructuralModel::nextPropertyId() const {
    int m = 0;
    for (const auto& p : properties) m = std::max(m, p.id);
    return m + 1;
}

int StructuralModel::nextLoadCaseId() const {
    int m = 0;
    for (const auto& lc : loadCases) m = std::max(m, lc.id);
    return m + 1;
}

std::string memberLoadDirToString(MemberLoadDir d) {
    switch (d) {
    case MemberLoadDir::GX: return "GX";
    case MemberLoadDir::GY: return "GY";
    case MemberLoadDir::GZ: return "GZ";
    case MemberLoadDir::LX: return "X";
    case MemberLoadDir::LY: return "Y";
    case MemberLoadDir::LZ: return "Z";
    }
    return "GY";
}

MemberLoadDir stringToMemberLoadDir(const std::string& s) {
    if (s == "GX") return MemberLoadDir::GX;
    if (s == "GY") return MemberLoadDir::GY;
    if (s == "GZ") return MemberLoadDir::GZ;
    if (s == "X" || s == "LX") return MemberLoadDir::LX;
    if (s == "Y" || s == "LY") return MemberLoadDir::LY;
    if (s == "Z" || s == "LZ") return MemberLoadDir::LZ;
    return MemberLoadDir::GY;
}

} // namespace stud
