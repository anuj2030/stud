#pragma once

#include <array>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace stud {

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    double dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const {
        return {
            y * o.z - z * o.y,
            z * o.x - x * o.z,
            x * o.y - y * o.x
        };
    }
    double norm() const { return std::sqrt(x * x + y * y + z * z); }
    Vec3 normalized() const {
        const double n = norm();
        return (n > 1e-12) ? Vec3{x / n, y / n, z / n} : Vec3{0.0, 0.0, 0.0};
    }
};

struct JobInfo {
    std::string structureType = "SPACE";
    std::string jobName = "2-Bay 2-Story Portal Space Frame";
    std::string client = "";
    std::string engineer = "";
    std::string date = "29-Dec-26";
    std::string lengthUnit = "METER";
    std::string forceUnit = "KN";
};

struct Node {
    int id = 0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct Material {
    std::string name = "CONCRETE";
    double E = 2.5e7;       // kN/m^2
    double poisson = 0.2;
    double density = 25.0;  // kN/m^3 (unit weight)
    double alpha = 1e-5;
    double fy = 250000.0;   // kN/m^2 (yield / allowable reference)

    double shearModulus() const {
        return E / (2.0 * (1.0 + poisson));
    }
};

enum class SectionShape {
    Rectangular,
    Circular,
    ISection,
    Custom
};

struct SectionProperty {
    int id = 0;
    std::string name = "RECT 0.45x0.45";
    SectionShape shape = SectionShape::Rectangular;
    double yd = 0.45;  // Depth (along local Y)
    double zd = 0.45;  // Width (along local Z)
    double tf = 0.015; // Flange thickness (I-section)
    double tw = 0.010; // Web thickness (I-section)
    double ax = 0.0;   // Area (m^2)
    double iy = 0.0;   // Inertia about local Y (m^4)
    double iz = 0.0;   // Inertia about local Z (m^4)
    double ix = 0.0;   // Torsional constant J (m^4)

    void computeFromDimensions();
    static SectionProperty makeRectangular(int id, double yd, double zd, const std::string& name = "");
    static SectionProperty makeCircular(int id, double diameter, const std::string& name = "");
    static SectionProperty makeISection(int id, double d, double bf, double tf, double tw, const std::string& name = "");
    static SectionProperty makeCustom(int id, const std::string& name, double ax, double iz, double iy, double ix,
                                      double yd = 0.35, double zd = 0.25);
};

struct Beam {
    int id = 0;
    int nodeI = 0;
    int nodeJ = 0;
    int propertyId = 0;
    std::string materialName = "CONCRETE";
    double betaAngleDeg = 0.0;
};

enum class SupportType {
    Fixed,
    Pinned,
    RollerY,
    FixedBut
};

struct Support {
    int nodeId = 0;
    SupportType type = SupportType::Fixed;
    // true = restrained (fixed)
    std::array<bool, 6> fixed = {true, true, true, true, true, true}; // ux, uy, uz, rx, ry, rz

    static Support makeFixed(int nodeId);
    static Support makePinned(int nodeId);
    static Support makeRollerY(int nodeId);
    std::string typeLabel() const;
};

struct NodalLoad {
    int nodeId = 0;
    double fx = 0.0, fy = 0.0, fz = 0.0;
    double mx = 0.0, my = 0.0, mz = 0.0;
};

enum class MemberLoadDir {
    GX,
    GY,
    GZ,
    LX,
    LY,
    LZ
};

struct MemberUDL {
    int beamId = 0;
    double w = 0.0; // kN/m (signed in direction)
    MemberLoadDir dir = MemberLoadDir::GY;
};

struct SelfWeight {
    bool enabled = false;
    MemberLoadDir dir = MemberLoadDir::GY;
    double factor = -1.0;
};

struct LoadCase {
    int id = 0;
    std::string type = "Dead";
    std::string title = "DEAD LOAD";
    bool isCombination = false;
    SelfWeight selfWeight;
    std::vector<NodalLoad> nodalLoads;
    std::vector<MemberUDL> memberLoads;
    // For combinations: pair<baseLoadCaseId, factor>
    std::vector<std::pair<int, double>> combFactors;
};

struct BeamEndForces {
    // Local member axes: 0=N (axial), 1=Vy (shear Y), 2=Vz (shear Z),
    // 3=T (torsion), 4=My (moment Y), 5=Mz (moment Z)
    std::array<double, 6> start{};
    std::array<double, 6> end{};
};

struct BeamDiagramSample {
    double s = 0.0; // normalized position 0..1
    Vec3 undeformed{};
    Vec3 displacement{}; // global displacement (ux, uy, uz)
    double axial = 0.0;
    double shearY = 0.0;
    double shearZ = 0.0;
    double momentY = 0.0;
    double momentZ = 0.0;
};

struct BeamResult {
    int beamId = 0;
    BeamEndForces forces;
    std::vector<BeamDiagramSample> samples;
    double maxAbsMomentZ = 0.0;
    double maxAbsShearY = 0.0;
    double maxAbsAxial = 0.0;
    double unityCheck = 0.0;
    Vec3 localX{1, 0, 0};
    Vec3 localY{0, 1, 0};
    Vec3 localZ{0, 0, 1};
};

struct EquilibriumSummary {
    std::array<double, 6> applied{};
    std::array<double, 6> reaction{};
    std::array<double, 6> residual{};
};

struct LoadCaseResult {
    int loadCaseId = 0;
    std::string title;
    std::map<int, std::array<double, 6>> displacements; // nodeId -> ux,uy,uz,rx,ry,rz
    std::map<int, std::array<double, 6>> reactions;     // nodeId -> FX,FY,FZ,MX,MY,MZ
    std::map<int, BeamResult> beamResults;              // beamId -> BeamResult
    EquilibriumSummary equilibrium;
    double maxDisplacement = 0.0;
    double maxMomentZ = 0.0;
    double maxShearY = 0.0;
    double maxAxial = 0.0;
    double maxUnity = 0.0;
};

struct AnalysisResults {
    bool valid = false;
    std::string backendName = "None";
    int totalDofs = 0;
    int freeDofs = 0;
    int matrixNonZeros = 0;
    double solveTimeMs = 0.0;
    std::string log;
    std::map<int, LoadCaseResult> caseResults; // loadCaseId -> LoadCaseResult
};

class StructuralModel {
public:
    JobInfo job;
    std::vector<Node> nodes;
    std::vector<Beam> beams;
    std::vector<Material> materials;
    std::vector<SectionProperty> properties;
    std::vector<Support> supports;
    std::vector<LoadCase> loadCases;
    std::string analysisCommand = "PERFORM ANALYSIS PRINT ALL";
    AnalysisResults results;

    void clear();
    void loadDefaultPortalFrame();

    const Node* findNode(int id) const;
    Node* findNode(int id);
    const Beam* findBeam(int id) const;
    Beam* findBeam(int id);
    const Material* findMaterial(const std::string& name) const;
    const SectionProperty* findProperty(int id) const;
    SectionProperty* findProperty(int id);
    const Support* findSupport(int nodeId) const;
    Support* findSupport(int nodeId);
    const LoadCase* findLoadCase(int id) const;
    LoadCase* findLoadCase(int id);

    double beamLength(const Beam& b) const;
    bool computeLocalAxes(const Beam& b, Vec3& ex, Vec3& ey, Vec3& ez) const;
    void computeBoundingBox(Vec3& outMin, Vec3& outMax) const;
    int nextNodeId() const;
    int nextBeamId() const;
    int nextPropertyId() const;
    int nextLoadCaseId() const;
};

std::string memberLoadDirToString(MemberLoadDir d);
MemberLoadDir stringToMemberLoadDir(const std::string& s);

} // namespace stud
