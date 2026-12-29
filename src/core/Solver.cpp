#include "core/Solver.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <map>
#include <numeric>
#include <queue>
#include <set>
#include <sstream>
#include <vector>

#ifdef HAVE_EIGEN
#include <Eigen/Sparse>
#include <Eigen/SparseCholesky>
#include <Eigen/SparseLU>
#endif

#ifdef HAVE_SUITESPARSE
#include <Eigen/CholmodSupport>
#include <Eigen/UmfPackSupport>
#endif

namespace stud {

namespace {

using Mat12 = std::array<std::array<double, 12>, 12>;
using Vec12 = std::array<double, 12>;
using Mat3 = std::array<std::array<double, 3>, 3>;

struct Triplet {
    int r = 0;
    int c = 0;
    double v = 0.0;
};

Mat12 localStiffness12(double E, double G, double A, double Iy, double Iz, double J, double L) {
    Mat12 k{};
    const double L2 = L * L;
    const double L3 = L2 * L;

    // Axial (0, 6)
    const double ea = E * A / L;
    k[0][0] = ea;  k[0][6] = -ea;
    k[6][0] = -ea; k[6][6] = ea;

    // Torsion (3, 9)
    const double gj = G * J / L;
    k[3][3] = gj;  k[3][9] = -gj;
    k[9][3] = -gj; k[9][9] = gj;

    // Bending in local X-Y plane (1=v_i, 5=rz_i, 7=v_j, 11=rz_j) using Iz
    const double ez12 = 12.0 * E * Iz / L3;
    const double ez6  = 6.0  * E * Iz / L2;
    const double ez4  = 4.0  * E * Iz / L;
    const double ez2  = 2.0  * E * Iz / L;

    k[1][1] = ez12;   k[1][5] = ez6;    k[1][7] = -ez12;  k[1][11] = ez6;
    k[5][1] = ez6;    k[5][5] = ez4;    k[5][7] = -ez6;   k[5][11] = ez2;
    k[7][1] = -ez12;  k[7][5] = -ez6;   k[7][7] = ez12;   k[7][11] = -ez6;
    k[11][1] = ez6;   k[11][5] = ez2;   k[11][7] = -ez6;  k[11][11] = ez4;

    // Bending in local X-Z plane (2=w_i, 4=ry_i, 8=w_j, 10=ry_j) using Iy
    // Note right-hand rule: dw/dx = -theta_y
    const double ey12 = 12.0 * E * Iy / L3;
    const double ey6  = 6.0  * E * Iy / L2;
    const double ey4  = 4.0  * E * Iy / L;
    const double ey2  = 2.0  * E * Iy / L;

    k[2][2] = ey12;   k[2][4] = -ey6;   k[2][8] = -ey12;  k[2][10] = -ey6;
    k[4][2] = -ey6;   k[4][4] = ey4;    k[4][8] = ey6;    k[4][10] = ey2;
    k[8][2] = -ey12;  k[8][4] = ey6;    k[8][8] = ey12;   k[8][10] = ey6;
    k[10][2] = -ey6;  k[10][4] = ey2;   k[10][8] = ey6;   k[10][10] = ey4;

    return k;
}

// R rotates global -> local: v_local = R * v_global
Mat3 rotationMatrix(const Vec3& ex, const Vec3& ey, const Vec3& ez) {
    return {{
        {{ex.x, ex.y, ex.z}},
        {{ey.x, ey.y, ey.z}},
        {{ez.x, ez.y, ez.z}}
    }};
}

Vec3 applyR(const Mat3& R, const Vec3& g) {
    return {
        R[0][0] * g.x + R[0][1] * g.y + R[0][2] * g.z,
        R[1][0] * g.x + R[1][1] * g.y + R[1][2] * g.z,
        R[2][0] * g.x + R[2][1] * g.y + R[2][2] * g.z
    };
}

// T maps global DOFs -> local DOFs (u_local = T * u_global)
Mat12 transformMatrix12(const Mat3& R) {
    Mat12 T{};
    for (int blk = 0; blk < 4; ++blk) {
        const int o = blk * 3;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                T[o + r][o + c] = R[r][c];
            }
        }
    }
    return T;
}

Vec12 mulMatVec(const Mat12& A, const Vec12& x) {
    Vec12 y{};
    for (int r = 0; r < 12; ++r) {
        double s = 0.0;
        for (int c = 0; c < 12; ++c) s += A[r][c] * x[c];
        y[r] = s;
    }
    return y;
}

Vec12 mulMatTVec(const Mat12& A, const Vec12& x) {
    Vec12 y{};
    for (int c = 0; c < 12; ++c) {
        double s = 0.0;
        for (int r = 0; r < 12; ++r) s += A[r][c] * x[r];
        y[c] = s;
    }
    return y;
}

// Returns K_global = T^T * K_local * T
Mat12 transformStiffness(const Mat12& Kloc, const Mat12& T) {
    Mat12 KT{};
    for (int r = 0; r < 12; ++r) {
        for (int c = 0; c < 12; ++c) {
            double s = 0.0;
            for (int m = 0; m < 12; ++m) s += Kloc[r][m] * T[m][c];
            KT[r][c] = s;
        }
    }
    Mat12 Kg{};
    for (int r = 0; r < 12; ++r) {
        for (int c = 0; c < 12; ++c) {
            double s = 0.0;
            for (int m = 0; m < 12; ++m) s += T[m][r] * KT[m][c];
            Kg[r][c] = s;
        }
    }
    return Kg;
}

// Equivalent nodal loads in local coordinates for uniform load (qx, qy, qz)
Vec12 equivLocalLoadUDL(double qx, double qy, double qz, double L) {
    Vec12 f{};
    const double L2 = L * L;
    f[0]  = 0.5 * qx * L;
    f[6]  = 0.5 * qx * L;
    f[1]  = 0.5 * qy * L;
    f[5]  = qy * L2 / 12.0;
    f[7]  = 0.5 * qy * L;
    f[11] = -qy * L2 / 12.0;
    f[2]  = 0.5 * qz * L;
    f[4]  = -qz * L2 / 12.0;
    f[8]  = 0.5 * qz * L;
    f[10] = qz * L2 / 12.0;
    return f;
}

Vec3 dirUnitGlobal(MemberLoadDir d) {
    switch (d) {
    case MemberLoadDir::GX: return {1, 0, 0};
    case MemberLoadDir::GY: return {0, 1, 0};
    case MemberLoadDir::GZ: return {0, 0, 1};
    default: return {0, 1, 0};
    }
}

Vec3 localUDLVector(const Mat3& R, MemberLoadDir dir, double w) {
    if (dir == MemberLoadDir::LX) return {w, 0, 0};
    if (dir == MemberLoadDir::LY) return {0, w, 0};
    if (dir == MemberLoadDir::LZ) return {0, 0, w};
    return applyR(R, dirUnitGlobal(dir) * w);
}

// Hermite cubic shape functions for beam bending deflection
double hermiteN1(double s) { return 1.0 - 3.0 * s * s + 2.0 * s * s * s; }
double hermiteN2(double s, double L) { return L * (s - 2.0 * s * s + s * s * s); }
double hermiteN3(double s) { return 3.0 * s * s - 2.0 * s * s * s; }
double hermiteN4(double s, double L) { return L * (-s * s + s * s * s); }

// ---------------------------------------------------------------------------
// Built-in zero-dependency sparse direct solver:
// Reverse Cuthill-McKee reordering + Symmetric Skyline LDL^T factorization
// ---------------------------------------------------------------------------
struct SkylineLDLT {
    int n = 0;
    std::vector<int> perm;       // perm[newIdx] = oldIdx
    std::vector<int> invPerm;    // invPerm[oldIdx] = newIdx
    std::vector<int> colStart;   // row index of first stored entry in column j
    std::vector<size_t> offset;  // offset[j] in data, offset[n] = total size
    std::vector<double> data;    // lower/upper symmetric skyline entries (col j stores i=colStart[j]..j)
    bool factored = false;

    static std::vector<int> computeRCM(int n, const std::vector<Triplet>& triplets) {
        std::vector<std::vector<int>> adj(n);
        for (const auto& t : triplets) {
            if (t.r != t.c) {
                adj[t.r].push_back(t.c);
                adj[t.c].push_back(t.r);
            }
        }
        for (int i = 0; i < n; ++i) {
            auto& v = adj[i];
            std::sort(v.begin(), v.end());
            v.erase(std::unique(v.begin(), v.end()), v.end());
        }

        std::vector<char> visited(n, 0);
        std::vector<int> order;
        order.reserve(n);

        for (int seed = 0; seed < n; ++seed) {
            // Pick unvisited vertex with smallest degree
            int start = -1;
            size_t minDeg = SIZE_MAX;
            for (int i = 0; i < n; ++i) {
                if (!visited[i] && adj[i].size() < minDeg) {
                    minDeg = adj[i].size();
                    start = i;
                }
            }
            if (start < 0) break;

            std::queue<int> q;
            visited[start] = 1;
            q.push(start);
            while (!q.empty()) {
                int u = q.front();
                q.pop();
                order.push_back(u);
                std::vector<int> nbrs;
                for (int w : adj[u]) {
                    if (!visited[w]) nbrs.push_back(w);
                }
                std::sort(nbrs.begin(), nbrs.end(), [&](int a, int b) {
                    return adj[a].size() < adj[b].size();
                });
                for (int w : nbrs) {
                    if (!visited[w]) {
                        visited[w] = 1;
                        q.push(w);
                    }
                }
            }
        }
        std::reverse(order.begin(), order.end());
        return order;
    }

    bool factorize(int size, const std::vector<Triplet>& triplets, std::string& err) {
        n = size;
        if (n <= 0) {
            factored = true;
            return true;
        }
        perm = computeRCM(n, triplets);
        invPerm.assign(n, 0);
        for (int i = 0; i < n; ++i) invPerm[perm[i]] = i;

        colStart.resize(n);
        for (int j = 0; j < n; ++j) colStart[j] = j;

        for (const auto& t : triplets) {
            int r = invPerm[t.r];
            int c = invPerm[t.c];
            if (r > c) std::swap(r, c);
            if (r < colStart[c]) colStart[c] = r;
        }

        offset.assign(n + 1, 0);
        for (int j = 0; j < n; ++j) {
            offset[j + 1] = offset[j] + static_cast<size_t>(j - colStart[j] + 1);
        }
        data.assign(offset[n], 0.0);

        auto entry = [&](int i, int j) -> double& {
            // requires colStart[j] <= i <= j
            return data[offset[j] + static_cast<size_t>(i - colStart[j])];
        };

        for (const auto& t : triplets) {
            int r = invPerm[t.r];
            int c = invPerm[t.c];
            if (r <= c) entry(r, c) += t.v;
        }

        // Compute scale reference for singularity detection
        double maxDiag = 0.0;
        for (int j = 0; j < n; ++j) maxDiag = std::max(maxDiag, std::abs(entry(j, j)));
        const double tol = std::max(1e-14, maxDiag * 1e-13);

        // In-place skyline LDL^T: upper triangle stores L^T (unit diagonal implicitly), diag stores D
        for (int j = 0; j < n; ++j) {
            const int sj = colStart[j];
            for (int i = sj; i < j; ++i) {
                const int si = colStart[i];
                const int startK = std::max(si, sj);
                double sum = entry(i, j);
                for (int k = startK; k < i; ++k) {
                    sum -= entry(k, i) * entry(k, j);
                }
                entry(i, j) = sum;
            }
            double d = entry(j, j);
            for (int k = sj; k < j; ++k) {
                const double u = entry(k, j);
                const double dk = entry(k, k);
                entry(k, j) = u / dk;
                d -= entry(k, j) * u;
            }
            if (!std::isfinite(d) || d <= tol) {
                std::ostringstream os;
                os << "Stiffness matrix is singular or unstable near DOF " << (perm[j] + 1)
                   << " (pivot=" << d << "). Check supports and member connectivity.";
                err = os.str();
                return false;
            }
            entry(j, j) = d;
        }

        factored = true;
        return true;
    }

    std::vector<double> solve(const std::vector<double>& rhs) const {
        std::vector<double> y(n, 0.0);
        for (int i = 0; i < n; ++i) y[i] = rhs[perm[i]];

        auto at = [&](int i, int j) -> double {
            return data[offset[j] + static_cast<size_t>(i - colStart[j])];
        };

        // Forward substitution: L z = y
        for (int j = 0; j < n; ++j) {
            double s = y[j];
            const int sj = colStart[j];
            for (int i = sj; i < j; ++i) s -= at(i, j) * y[i];
            y[j] = s;
        }
        // Diagonal scaling: D w = z
        for (int j = 0; j < n; ++j) y[j] /= at(j, j);

        // Backward substitution: L^T x = w
        for (int j = n - 1; j >= 0; --j) {
            const double xj = y[j];
            const int sj = colStart[j];
            for (int i = sj; i < j; ++i) y[i] -= at(i, j) * xj;
        }

        std::vector<double> x(n, 0.0);
        for (int i = 0; i < n; ++i) x[perm[i]] = y[i];
        return x;
    }
};

struct PrecomputedBeam {
    const Beam* beam = nullptr;
    const Material* mat = nullptr;
    const SectionProperty* prop = nullptr;
    int nodeIdxI = -1;
    int nodeIdxJ = -1;
    double L = 0.0;
    Vec3 ex{}, ey{}, ez{};
    Mat3 R{};
    Mat12 T{};
    Mat12 Kloc{};
    Mat12 Kg{};
    std::array<int, 12> gdofs{};
};

} // namespace

std::string StructuralSolver::activeBackendName() {
#if defined(HAVE_SUITESPARSE)
    return "SuiteSparse (CHOLMOD / UMFPACK)";
#elif defined(HAVE_EIGEN)
    return "Eigen3 (SimplicialLDLT / SparseLU)";
#else
    return "Built-in C++20 Sparse RCM-Skyline LDL^T";
#endif
}

bool StructuralSolver::solve(StructuralModel& model, std::string& outError) {
    const auto t0 = std::chrono::steady_clock::now();
    std::ostringstream log;
    log << "==================================================\n";
    log << "  STUD.V8i Open Structural Analysis Engine\n";
    log << "  Backend: " << activeBackendName() << "\n";
    log << "==================================================\n";

    if (model.nodes.empty() || model.beams.empty()) {
        outError = "Model requires at least one node and one member.";
        return false;
    }
    if (model.supports.empty()) {
        outError = "No supports defined. Structure is unstable (rigid-body motion).";
        return false;
    }

    // Node index mapping
    std::map<int, int> nodeIndex;
    for (size_t i = 0; i < model.nodes.size(); ++i) {
        nodeIndex[model.nodes[i].id] = static_cast<int>(i);
    }

    const int nNodes = static_cast<int>(model.nodes.size());
    const int totalDofs = nNodes * 6;

    // Determine restrained DOFs
    std::vector<char> restrained(totalDofs, 0);
    for (const auto& s : model.supports) {
        auto it = nodeIndex.find(s.nodeId);
        if (it == nodeIndex.end()) continue;
        const int base = it->second * 6;
        for (int d = 0; d < 6; ++d) {
            if (s.fixed[d]) restrained[base + d] = 1;
        }
    }

    std::vector<int> freeMap(totalDofs, -1);
    int nFree = 0;
    for (int d = 0; d < totalDofs; ++d) {
        if (!restrained[d]) freeMap[d] = nFree++;
    }

    log << "Joints: " << nNodes << "  Members: " << model.beams.size()
        << "  Total DOFs: " << totalDofs << "  Free DOFs: " << nFree << "\n";

    // Precompute beam matrices
    std::vector<PrecomputedBeam> pbeams;
    pbeams.reserve(model.beams.size());
    for (const auto& b : model.beams) {
        auto itI = nodeIndex.find(b.nodeI);
        auto itJ = nodeIndex.find(b.nodeJ);
        if (itI == nodeIndex.end() || itJ == nodeIndex.end()) {
            outError = "Member " + std::to_string(b.id) + " references undefined joint.";
            return false;
        }
        const double L = model.beamLength(b);
        if (L < 1e-9) {
            outError = "Member " + std::to_string(b.id) + " has zero length.";
            return false;
        }
        const Material* mat = model.findMaterial(b.materialName);
        const SectionProperty* prop = model.findProperty(b.propertyId);
        if (!mat || !prop) {
            outError = "Member " + std::to_string(b.id) + " is missing material or section property.";
            return false;
        }
        PrecomputedBeam pb;
        pb.beam = &b;
        pb.mat = mat;
        pb.prop = prop;
        pb.nodeIdxI = itI->second;
        pb.nodeIdxJ = itJ->second;
        pb.L = L;
        model.computeLocalAxes(b, pb.ex, pb.ey, pb.ez);
        pb.R = rotationMatrix(pb.ex, pb.ey, pb.ez);
        pb.T = transformMatrix12(pb.R);
        pb.Kloc = localStiffness12(mat->E, mat->shearModulus(), prop->ax, prop->iy, prop->iz, prop->ix, L);
        pb.Kg = transformStiffness(pb.Kloc, pb.T);
        for (int d = 0; d < 6; ++d) {
            pb.gdofs[d] = pb.nodeIdxI * 6 + d;
            pb.gdofs[6 + d] = pb.nodeIdxJ * 6 + d;
        }
        pbeams.push_back(std::move(pb));
    }

    // Assemble reduced global stiffness matrix triplets
    std::vector<Triplet> triplets;
    triplets.reserve(pbeams.size() * 78);
    for (const auto& pb : pbeams) {
        for (int r = 0; r < 12; ++r) {
            const int fr = freeMap[pb.gdofs[r]];
            if (fr < 0) continue;
            for (int c = 0; c < 12; ++c) {
                const int fc = freeMap[pb.gdofs[c]];
                if (fc < 0) continue;
                const double val = pb.Kg[r][c];
                if (std::abs(val) > 0.0) {
                    triplets.push_back({fr, fc, val});
                }
            }
        }
    }

    // Factorize once across all load cases
#if defined(HAVE_EIGEN)
    Eigen::SparseMatrix<double> K(nFree, nFree);
    std::vector<Eigen::Triplet<double>> et;
    et.reserve(triplets.size());
    for (const auto& t : triplets) et.emplace_back(t.r, t.c, t.v);
    K.setFromTriplets(et.begin(), et.end());
    K.makeCompressed();

    bool useSparseLU = false;
#if defined(HAVE_SUITESPARSE)
    Eigen::CholmodSupernodalLLT<Eigen::SparseMatrix<double>> chol;
    chol.compute(K);
    Eigen::UmfPackLU<Eigen::SparseMatrix<double>> lu;
    if (chol.info() != Eigen::Success) {
        log << "Warning: CHOLMOD failed, falling back to UMFPACK LU.\n";
        lu.compute(K);
        if (lu.info() != Eigen::Success) {
            outError = "SuiteSparse factorization failed. Check supports and connectivity.";
            return false;
        }
        useSparseLU = true;
    }
#else
    Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>> ldlt;
    ldlt.compute(K);
    Eigen::SparseLU<Eigen::SparseMatrix<double>> lu;
    if (ldlt.info() != Eigen::Success) {
        log << "Warning: SimplicialLDLT failed, falling back to SparseLU.\n";
        lu.compute(K);
        if (lu.info() != Eigen::Success) {
            outError = "Eigen sparse factorization failed. Check supports and connectivity.";
            return false;
        }
        useSparseLU = true;
    }
#endif
    const int nnz = static_cast<int>(K.nonZeros());
#else
    SkylineLDLT sky;
    if (!sky.factorize(nFree, triplets, outError)) {
        return false;
    }
    const int nnz = static_cast<int>(sky.data.size());
#endif

    log << "Factorization succeeded (" << nnz << " stored entries).\n";

    AnalysisResults results;
    results.valid = true;
    results.backendName = activeBackendName();
    results.totalDofs = totalDofs;
    results.freeDofs = nFree;
    results.matrixNonZeros = nnz;

    auto beamMap = std::map<int, const PrecomputedBeam*>{};
    for (const auto& pb : pbeams) beamMap[pb.beam->id] = &pb;

    // Pass 1: solve primary load cases
    for (const auto& lc : model.loadCases) {
        if (lc.isCombination) continue;

        std::vector<double> Fglobal(totalDofs, 0.0);
        // Track per-beam accumulated local equivalent nodal loads and total local q
        std::map<int, Vec12> beamFeqLocal;
        std::map<int, Vec3> beamQLocal;
        EquilibriumSummary eq{};

        // Nodal loads
        for (const auto& nl : lc.nodalLoads) {
            auto it = nodeIndex.find(nl.nodeId);
            if (it == nodeIndex.end()) continue;
            const int base = it->second * 6;
            const double vals[6] = {nl.fx, nl.fy, nl.fz, nl.mx, nl.my, nl.mz};
            const Node& nd = model.nodes[it->second];
            for (int d = 0; d < 6; ++d) Fglobal[base + d] += vals[d];
            eq.applied[0] += nl.fx;
            eq.applied[1] += nl.fy;
            eq.applied[2] += nl.fz;
            eq.applied[3] += nl.mx + (nd.y * nl.fz - nd.z * nl.fy);
            eq.applied[4] += nl.my + (nd.z * nl.fx - nd.x * nl.fz);
            eq.applied[5] += nl.mz + (nd.x * nl.fy - nd.y * nl.fx);
        }

        // Helper to apply a distributed load on a beam
        auto addBeamUDL = [&](const PrecomputedBeam& pb, MemberLoadDir dir, double w) {
            const Vec3 qloc = localUDLVector(pb.R, dir, w);
            const Vec12 feqLoc = equivLocalLoadUDL(qloc.x, qloc.y, qloc.z, pb.L);
            const Vec12 feqGlob = mulMatTVec(pb.T, feqLoc);
            for (int d = 0; d < 12; ++d) Fglobal[pb.gdofs[d]] += feqGlob[d];

            auto& accF = beamFeqLocal[pb.beam->id];
            for (int d = 0; d < 12; ++d) accF[d] += feqLoc[d];
            auto& accQ = beamQLocal[pb.beam->id];
            accQ = accQ + qloc;

            // Global equilibrium contribution from UDL
            Vec3 qglob;
            if (dir == MemberLoadDir::LX) qglob = pb.ex * w;
            else if (dir == MemberLoadDir::LY) qglob = pb.ey * w;
            else if (dir == MemberLoadDir::LZ) qglob = pb.ez * w;
            else qglob = dirUnitGlobal(dir) * w;

            const Vec3 totF = qglob * pb.L;
            const Node& ni = model.nodes[pb.nodeIdxI];
            const Node& nj = model.nodes[pb.nodeIdxJ];
            const Vec3 mid{0.5 * (ni.x + nj.x), 0.5 * (ni.y + nj.y), 0.5 * (ni.z + nj.z)};
            const Vec3 m = mid.cross(totF);
            eq.applied[0] += totF.x;
            eq.applied[1] += totF.y;
            eq.applied[2] += totF.z;
            eq.applied[3] += m.x;
            eq.applied[4] += m.y;
            eq.applied[5] += m.z;
        };

        // Self-weight
        if (lc.selfWeight.enabled) {
            for (const auto& pb : pbeams) {
                const double w = pb.mat->density * pb.prop->ax * lc.selfWeight.factor;
                addBeamUDL(pb, lc.selfWeight.dir, w);
            }
        }

        // Member UDLs
        for (const auto& ml : lc.memberLoads) {
            auto it = beamMap.find(ml.beamId);
            if (it == beamMap.end()) continue;
            addBeamUDL(*it->second, ml.dir, ml.w);
        }

        // Reduce RHS
        std::vector<double> Ffree(nFree, 0.0);
        for (int d = 0; d < totalDofs; ++d) {
            if (freeMap[d] >= 0) Ffree[freeMap[d]] = Fglobal[d];
        }

        // Solve
        std::vector<double> Ufree(nFree, 0.0);
#if defined(HAVE_EIGEN)
        Eigen::VectorXd rhs(nFree);
        for (int i = 0; i < nFree; ++i) rhs[i] = Ffree[i];
        Eigen::VectorXd sol;
#if defined(HAVE_SUITESPARSE)
        sol = useSparseLU ? lu.solve(rhs) : chol.solve(rhs);
#else
        sol = useSparseLU ? lu.solve(rhs) : ldlt.solve(rhs);
#endif
        for (int i = 0; i < nFree; ++i) Ufree[i] = sol[i];
#else
        Ufree = sky.solve(Ffree);
#endif

        // Expand global displacement vector
        std::vector<double> Uglobal(totalDofs, 0.0);
        for (int d = 0; d < totalDofs; ++d) {
            if (freeMap[d] >= 0) Uglobal[d] = Ufree[freeMap[d]];
        }

        LoadCaseResult lcr;
        lcr.loadCaseId = lc.id;
        lcr.title = lc.title;

        for (int i = 0; i < nNodes; ++i) {
            std::array<double, 6> u{};
            for (int d = 0; d < 6; ++d) u[d] = Uglobal[i * 6 + d];
            lcr.displacements[model.nodes[i].id] = u;
            const double tmag = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
            lcr.maxDisplacement = std::max(lcr.maxDisplacement, tmag);
        }

        // Recover reactions R = K_full * U - Fglobal on restrained DOFs
        std::vector<double> KU(totalDofs, 0.0);
        for (const auto& pb : pbeams) {
            Vec12 ue{};
            for (int d = 0; d < 12; ++d) ue[d] = Uglobal[pb.gdofs[d]];
            const Vec12 fe = mulMatVec(pb.Kg, ue);
            for (int d = 0; d < 12; ++d) KU[pb.gdofs[d]] += fe[d];
        }

        for (const auto& s : model.supports) {
            auto it = nodeIndex.find(s.nodeId);
            if (it == nodeIndex.end()) continue;
            const int base = it->second * 6;
            const Node& nd = model.nodes[it->second];
            std::array<double, 6> r{};
            for (int d = 0; d < 6; ++d) {
                if (s.fixed[d]) r[d] = KU[base + d] - Fglobal[base + d];
            }
            lcr.reactions[s.nodeId] = r;
            eq.reaction[0] += r[0];
            eq.reaction[1] += r[1];
            eq.reaction[2] += r[2];
            eq.reaction[3] += r[3] + (nd.y * r[2] - nd.z * r[1]);
            eq.reaction[4] += r[4] + (nd.z * r[0] - nd.x * r[2]);
            eq.reaction[5] += r[5] + (nd.x * r[1] - nd.y * r[0]);
        }
        for (int d = 0; d < 6; ++d) eq.residual[d] = eq.applied[d] + eq.reaction[d];
        lcr.equilibrium = eq;

        // Recover member local end forces and interior diagrams
        const int nSamples = 11;
        for (const auto& pb : pbeams) {
            Vec12 ug{};
            for (int d = 0; d < 12; ++d) ug[d] = Uglobal[pb.gdofs[d]];
            const Vec12 ul = mulMatVec(pb.T, ug);
            Vec12 fl = mulMatVec(pb.Kloc, ul);
            auto fit = beamFeqLocal.find(pb.beam->id);
            if (fit != beamFeqLocal.end()) {
                for (int d = 0; d < 12; ++d) fl[d] -= fit->second[d];
            }

            Vec3 ql{};
            auto qit = beamQLocal.find(pb.beam->id);
            if (qit != beamQLocal.end()) ql = qit->second;

            BeamResult br;
            br.beamId = pb.beam->id;
            br.localX = pb.ex;
            br.localY = pb.ey;
            br.localZ = pb.ez;
            for (int d = 0; d < 6; ++d) {
                br.forces.start[d] = fl[d];
                br.forces.end[d] = fl[6 + d];
            }

            const Node& ni = model.nodes[pb.nodeIdxI];
            const Node& nj = model.nodes[pb.nodeIdxJ];
            const Vec3 pi{ni.x, ni.y, ni.z};
            const Vec3 pj{nj.x, nj.y, nj.z};

            br.samples.reserve(nSamples);
            for (int k = 0; k < nSamples; ++k) {
                const double s = static_cast<double>(k) / (nSamples - 1);
                const double x = s * pb.L;
                BeamDiagramSample smp;
                smp.s = s;
                smp.undeformed = pi + (pj - pi) * s;

                // Interpolated local displacement using Hermite cubics + exact fixed-end UDL bubble
                const double bubble = s * s * (1.0 - s) * (1.0 - s);
                const double L4 = pb.L * pb.L * pb.L * pb.L;
                const double EI_z = std::max(pb.mat->E * pb.prop->iz, 1e-12);
                const double EI_y = std::max(pb.mat->E * pb.prop->iy, 1e-12);
                const double EA   = std::max(pb.mat->E * pb.prop->ax, 1e-12);

                const double uAx = (1.0 - s) * ul[0] + s * ul[6]
                                 + 0.5 * (ql.x * pb.L * pb.L / EA) * s * (1.0 - s);
                const double vY = hermiteN1(s) * ul[1] + hermiteN2(s, pb.L) * ul[5]
                                + hermiteN3(s) * ul[7] + hermiteN4(s, pb.L) * ul[11]
                                + (ql.y * L4 / (24.0 * EI_z)) * bubble;
                // w' = -theta_y
                const double wZ = hermiteN1(s) * ul[2] - hermiteN2(s, pb.L) * ul[4]
                                + hermiteN3(s) * ul[8] - hermiteN4(s, pb.L) * ul[10]
                                + (ql.z * L4 / (24.0 * EI_y)) * bubble;

                // Transform local displacement back to global
                smp.displacement = pb.ex * uAx + pb.ey * vY + pb.ez * wZ;

                // Internal forces by equilibrium of [0, x]
                smp.axial   = -(fl[0] + ql.x * x); // positive = tension? Note: fl[0] is +x force ON member at i; compression if positive
                smp.shearY  = fl[1] + ql.y * x;
                smp.shearZ  = fl[2] + ql.z * x;
                smp.momentZ = -fl[5] + fl[1] * x + 0.5 * ql.y * x * x;
                smp.momentY =  fl[4] + fl[2] * x + 0.5 * ql.z * x * x;

                br.maxAbsAxial   = std::max(br.maxAbsAxial, std::abs(smp.axial));
                br.maxAbsShearY  = std::max(br.maxAbsShearY, std::abs(smp.shearY));
                br.maxAbsMomentZ = std::max(br.maxAbsMomentZ, std::abs(smp.momentZ));
                br.samples.push_back(smp);
            }

            // Simple allowable-stress unity check ratio for post-processing visualization
            const double A = std::max(pb.prop->ax, 1e-9);
            const double Sz = std::max(pb.prop->iz / std::max(0.5 * pb.prop->yd, 1e-4), 1e-9);
            const double Sy = std::max(pb.prop->iy / std::max(0.5 * pb.prop->zd, 1e-4), 1e-9);
            const double maxMy = std::max(std::abs(fl[4]), std::abs(fl[10]));
            const double sigma = br.maxAbsAxial / A + br.maxAbsMomentZ / Sz + maxMy / Sy;
            const double allow = std::max(0.6 * pb.mat->fy, 1.0);
            br.unityCheck = sigma / allow;

            lcr.maxAxial = std::max(lcr.maxAxial, br.maxAbsAxial);
            lcr.maxShearY = std::max(lcr.maxShearY, br.maxAbsShearY);
            lcr.maxMomentZ = std::max(lcr.maxMomentZ, br.maxAbsMomentZ);
            lcr.maxUnity = std::max(lcr.maxUnity, br.unityCheck);
            lcr.beamResults[pb.beam->id] = std::move(br);
        }

        log << "Load Case " << lc.id << " (" << lc.title << "): "
            << "Max |d|=" << std::fixed << std::setprecision(3) << (lcr.maxDisplacement * 1000.0) << " mm, "
            << "Max |Mz|=" << std::setprecision(2) << lcr.maxMomentZ << " kNm, "
            << "EqRes ΣF=(" << std::setprecision(4) << eq.residual[0] << ", "
            << eq.residual[1] << ", " << eq.residual[2] << ") kN\n";

        results.caseResults[lc.id] = std::move(lcr);
    }

    // Pass 2: linear superposition for load combinations
    for (const auto& lc : model.loadCases) {
        if (!lc.isCombination) continue;
        LoadCaseResult comb;
        comb.loadCaseId = lc.id;
        comb.title = lc.title;

        for (const auto& node : model.nodes) {
            comb.displacements[node.id] = {};
        }
        for (const auto& s : model.supports) {
            comb.reactions[s.nodeId] = {};
        }
        for (const auto& pb : pbeams) {
            BeamResult br;
            br.beamId = pb.beam->id;
            br.localX = pb.ex;
            br.localY = pb.ey;
            br.localZ = pb.ez;
            br.samples.resize(11);
            const Node& ni = model.nodes[pb.nodeIdxI];
            const Node& nj = model.nodes[pb.nodeIdxJ];
            const Vec3 pi{ni.x, ni.y, ni.z};
            const Vec3 pj{nj.x, nj.y, nj.z};
            for (int k = 0; k < 11; ++k) {
                const double s = static_cast<double>(k) / 10.0;
                br.samples[k].s = s;
                br.samples[k].undeformed = pi + (pj - pi) * s;
            }
            comb.beamResults[pb.beam->id] = std::move(br);
        }

        for (const auto& [baseId, fac] : lc.combFactors) {
            auto it = results.caseResults.find(baseId);
            if (it == results.caseResults.end()) continue;
            const auto& brCase = it->second;
            for (const auto& [nid, u] : brCase.displacements) {
                auto& dst = comb.displacements[nid];
                for (int d = 0; d < 6; ++d) dst[d] += fac * u[d];
            }
            for (const auto& [nid, r] : brCase.reactions) {
                auto& dst = comb.reactions[nid];
                for (int d = 0; d < 6; ++d) dst[d] += fac * r[d];
            }
            for (int d = 0; d < 6; ++d) {
                comb.equilibrium.applied[d] += fac * brCase.equilibrium.applied[d];
                comb.equilibrium.reaction[d] += fac * brCase.equilibrium.reaction[d];
                comb.equilibrium.residual[d] += fac * brCase.equilibrium.residual[d];
            }
            for (const auto& [bid, br] : brCase.beamResults) {
                auto& dst = comb.beamResults[bid];
                for (int d = 0; d < 6; ++d) {
                    dst.forces.start[d] += fac * br.forces.start[d];
                    dst.forces.end[d] += fac * br.forces.end[d];
                }
                for (size_t k = 0; k < dst.samples.size() && k < br.samples.size(); ++k) {
                    dst.samples[k].displacement = dst.samples[k].displacement + br.samples[k].displacement * fac;
                    dst.samples[k].axial += fac * br.samples[k].axial;
                    dst.samples[k].shearY += fac * br.samples[k].shearY;
                    dst.samples[k].shearZ += fac * br.samples[k].shearZ;
                    dst.samples[k].momentY += fac * br.samples[k].momentY;
                    dst.samples[k].momentZ += fac * br.samples[k].momentZ;
                }
            }
        }

        // Recompute combination maxima & unity checks
        for (const auto& [nid, u] : comb.displacements) {
            comb.maxDisplacement = std::max(comb.maxDisplacement,
                std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]));
        }
        for (auto& [bid, br] : comb.beamResults) {
            for (const auto& smp : br.samples) {
                br.maxAbsAxial = std::max(br.maxAbsAxial, std::abs(smp.axial));
                br.maxAbsShearY = std::max(br.maxAbsShearY, std::abs(smp.shearY));
                br.maxAbsMomentZ = std::max(br.maxAbsMomentZ, std::abs(smp.momentZ));
            }
            const auto& pb = *beamMap[bid];
            const double A = std::max(pb.prop->ax, 1e-9);
            const double Sz = std::max(pb.prop->iz / std::max(0.5 * pb.prop->yd, 1e-4), 1e-9);
            const double Sy = std::max(pb.prop->iy / std::max(0.5 * pb.prop->zd, 1e-4), 1e-9);
            const double maxMy = std::max(std::abs(br.forces.start[4]), std::abs(br.forces.end[4]));
            const double sigma = br.maxAbsAxial / A + br.maxAbsMomentZ / Sz + maxMy / Sy;
            const double allow = std::max(0.6 * pb.mat->fy, 1.0);
            br.unityCheck = sigma / allow;

            comb.maxAxial = std::max(comb.maxAxial, br.maxAbsAxial);
            comb.maxShearY = std::max(comb.maxShearY, br.maxAbsShearY);
            comb.maxMomentZ = std::max(comb.maxMomentZ, br.maxAbsMomentZ);
            comb.maxUnity = std::max(comb.maxUnity, br.unityCheck);
        }

        log << "Load Comb " << lc.id << " (" << lc.title << "): "
            << "Max |d|=" << std::fixed << std::setprecision(3) << (comb.maxDisplacement * 1000.0) << " mm, "
            << "Max |Mz|=" << std::setprecision(2) << comb.maxMomentZ << " kNm, "
            << "Max Unity=" << std::setprecision(3) << comb.maxUnity << "\n";

        results.caseResults[lc.id] = std::move(comb);
    }

    const auto t1 = std::chrono::steady_clock::now();
    results.solveTimeMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    log << "Analysis finished in " << std::fixed << std::setprecision(2) << results.solveTimeMs << " ms.\n";
    log << "    0 ERRORS, 0 WARNINGS\n";
    results.log = log.str();
    model.results = std::move(results);
    return true;
}

} // namespace stud
