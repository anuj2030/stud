#include "core/StdParser.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

namespace stud {

namespace {

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::vector<std::string> splitTokens(const std::string& s) {
    std::vector<std::string> out;
    std::istringstream is(s);
    std::string t;
    while (is >> t) out.push_back(t);
    return out;
}

std::vector<std::string> splitStatements(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : line) {
        if (c == ';') {
            auto t = trim(cur);
            if (!t.empty()) out.push_back(t);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    auto t = trim(cur);
    if (!t.empty()) out.push_back(t);
    return out;
}

bool isNumber(const std::string& s) {
    if (s.empty()) return false;
    char* end = nullptr;
    (void)std::strtod(s.c_str(), &end);
    return end && *end == '\0';
}

bool parseInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    out = static_cast<int>(v);
    return true;
}

bool parseDouble(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (!end || *end != '\0') return false;
    out = v;
    return true;
}

// Expands STUD ID lists like "1 TO 6 9 12 TO 14" or "ALL"
std::vector<int> expandIdList(const std::vector<std::string>& toks, size_t& idx,
                              const std::vector<int>& allIds,
                              const std::set<std::string>& stopKeywords) {
    std::vector<int> ids;
    while (idx < toks.size()) {
        std::string u = upper(toks[idx]);
        if (stopKeywords.count(u)) break;
        if (u == "ALL") {
            ids.insert(ids.end(), allIds.begin(), allIds.end());
            ++idx;
            continue;
        }
        int a = 0;
        if (parseInt(toks[idx], a)) {
            if (idx + 2 < toks.size() && upper(toks[idx + 1]) == "TO") {
                int b = 0;
                if (parseInt(toks[idx + 2], b)) {
                    int step = 1;
                    idx += 3;
                    if (idx + 1 < toks.size() && upper(toks[idx]) == "BY") {
                        int st = 1;
                        if (parseInt(toks[idx + 1], st) && st > 0) {
                            step = st;
                            idx += 2;
                        }
                    }
                    if (a <= b) {
                        for (int k = a; k <= b; k += step) ids.push_back(k);
                    } else {
                        for (int k = a; k >= b; k -= step) ids.push_back(k);
                    }
                    continue;
                }
            }
            ids.push_back(a);
            ++idx;
            continue;
        }
        break;
    }
    return ids;
}

} // namespace

std::string StdParser::toStdText(const StructuralModel& model) {
    std::ostringstream os;
    os << "STUD " << (model.job.structureType.empty() ? "SPACE" : upper(model.job.structureType)) << "\n";
    os << "START JOB INFORMATION\n";
    os << "ENGINEER DATE " << model.job.date << "\n";
    if (!model.job.jobName.empty()) os << "JOB NAME " << model.job.jobName << "\n";
    if (!model.job.client.empty()) os << "JOB CLIENT " << model.job.client << "\n";
    if (!model.job.engineer.empty()) os << "ENGINEER NAME " << model.job.engineer << "\n";
    os << "END JOB INFORMATION\n";
    os << "INPUT WIDTH 79\n";
    os << "UNIT " << model.job.lengthUnit << " " << model.job.forceUnit << "\n";

    os << "JOINT COORDINATES\n";
    for (size_t i = 0; i < model.nodes.size(); ++i) {
        const auto& n = model.nodes[i];
        os << n.id << " " << std::fixed << std::setprecision(4)
           << n.x << " " << n.y << " " << n.z;
        if ((i + 1) % 3 == 0 || i + 1 == model.nodes.size()) os << "\n";
        else os << "; ";
    }

    os << "MEMBER INCIDENCES\n";
    for (size_t i = 0; i < model.beams.size(); ++i) {
        const auto& b = model.beams[i];
        os << b.id << " " << b.nodeI << " " << b.nodeJ;
        if ((i + 1) % 5 == 0 || i + 1 == model.beams.size()) os << "\n";
        else os << "; ";
    }

    if (!model.materials.empty()) {
        os << "DEFINE MATERIAL START\n";
        for (const auto& m : model.materials) {
            os << "ISOTROPIC " << m.name << "\n";
            os << "E " << std::scientific << std::setprecision(5) << m.E << "\n";
            os << "POISSON " << std::fixed << std::setprecision(4) << m.poisson << "\n";
            os << "DENSITY " << std::fixed << std::setprecision(3) << m.density << "\n";
            os << "ALPHA " << std::scientific << std::setprecision(3) << m.alpha << "\n";
        }
        os << "END DEFINE MATERIAL\n";
    }

    if (!model.properties.empty()) {
        os << "MEMBER PROPERTY\n";
        std::map<int, std::vector<int>> propMembers;
        for (const auto& b : model.beams) propMembers[b.propertyId].push_back(b.id);
        for (const auto& p : model.properties) {
            auto it = propMembers.find(p.id);
            if (it == propMembers.end() || it->second.empty()) continue;
            for (size_t k = 0; k < it->second.size(); ++k) {
                os << it->second[k] << (k + 1 < it->second.size() ? " " : "");
            }
            if (p.shape == SectionShape::Rectangular) {
                os << " PRIS YD " << std::fixed << std::setprecision(4) << p.yd
                   << " ZD " << p.zd << "\n";
            } else if (p.shape == SectionShape::Circular) {
                os << " PRIS YD " << std::fixed << std::setprecision(4) << p.yd << "\n";
            } else {
                os << " PRIS AX " << std::scientific << std::setprecision(5) << p.ax
                   << " IX " << p.ix << " IY " << p.iy << " IZ " << p.iz << "\n";
            }
        }
    }

    if (!model.materials.empty() && !model.beams.empty()) {
        os << "CONSTANTS\n";
        std::map<std::string, std::vector<int>> matMembers;
        for (const auto& b : model.beams) matMembers[b.materialName].push_back(b.id);
        for (const auto& kv : matMembers) {
            os << "MATERIAL " << kv.first << " MEMB ";
            for (size_t k = 0; k < kv.second.size(); ++k) {
                os << kv.second[k] << (k + 1 < kv.second.size() ? " " : "");
            }
            os << "\n";
        }
    }

    if (!model.supports.empty()) {
        os << "SUPPORTS\n";
        for (const auto& s : model.supports) {
            const std::string lbl = s.typeLabel();
            if (lbl == "FIXED" || lbl == "PINNED") {
                os << s.nodeId << " " << lbl << "\n";
            } else {
                os << s.nodeId << " FIXED BUT";
                const char* dofNames[6] = {"FX", "FY", "FZ", "MX", "MY", "MZ"};
                for (int d = 0; d < 6; ++d) {
                    if (!s.fixed[d]) os << " " << dofNames[d];
                }
                os << "\n";
            }
        }
    }

    for (const auto& lc : model.loadCases) {
        if (lc.isCombination) {
            os << "LOAD COMB " << lc.id << " " << lc.title << "\n";
            for (size_t i = 0; i < lc.combFactors.size(); ++i) {
                os << lc.combFactors[i].first << " " << std::fixed << std::setprecision(3)
                   << lc.combFactors[i].second
                   << (i + 1 < lc.combFactors.size() ? " " : "\n");
            }
            continue;
        }
        os << "LOAD " << lc.id << " LOADTYPE " << lc.type << " TITLE " << lc.title << "\n";
        if (lc.selfWeight.enabled) {
            os << "SELFWEIGHT " << memberLoadDirToString(lc.selfWeight.dir)
               << " " << std::fixed << std::setprecision(3) << lc.selfWeight.factor << "\n";
        }
        if (!lc.nodalLoads.empty()) {
            os << "JOINT LOAD\n";
            for (const auto& nl : lc.nodalLoads) {
                os << nl.nodeId;
                if (std::abs(nl.fx) > 1e-12) os << " FX " << nl.fx;
                if (std::abs(nl.fy) > 1e-12) os << " FY " << nl.fy;
                if (std::abs(nl.fz) > 1e-12) os << " FZ " << nl.fz;
                if (std::abs(nl.mx) > 1e-12) os << " MX " << nl.mx;
                if (std::abs(nl.my) > 1e-12) os << " MY " << nl.my;
                if (std::abs(nl.mz) > 1e-12) os << " MZ " << nl.mz;
                os << "\n";
            }
        }
        if (!lc.memberLoads.empty()) {
            os << "MEMBER LOAD\n";
            for (const auto& ml : lc.memberLoads) {
                os << ml.beamId << " UNI " << memberLoadDirToString(ml.dir)
                   << " " << std::fixed << std::setprecision(3) << ml.w << "\n";
            }
        }
    }

    os << (model.analysisCommand.empty() ? "PERFORM ANALYSIS PRINT ALL" : model.analysisCommand) << "\n";
    os << "FINISH\n";
    return os.str();
}

ParseResult StdParser::parseFromText(const std::string& text, StructuralModel& outModel) {
    ParseResult res;
    StructuralModel model;
    model.job = outModel.job;

    enum class Section {
        None,
        JobInfo,
        JointCoords,
        MemberIncidences,
        DefineMaterial,
        MemberProperty,
        Constants,
        Supports,
        LoadCase,
        JointLoad,
        MemberLoad,
        LoadComb
    };

    Section sec = Section::None;
    Material* activeMat = nullptr;
    LoadCase* activeLoad = nullptr;
    std::string pendingMatName;

    std::istringstream iss(text);
    std::string rawLine;
    int lineNo = 0;

    auto allNodeIds = [&]() {
        std::vector<int> ids;
        for (const auto& n : model.nodes) ids.push_back(n.id);
        return ids;
    };
    auto allBeamIds = [&]() {
        std::vector<int> ids;
        for (const auto& b : model.beams) ids.push_back(b.id);
        return ids;
    };

    while (std::getline(iss, rawLine)) {
        ++lineNo;
        // Strip comments starting with '*'
        auto starPos = rawLine.find('*');
        if (starPos != std::string::npos) rawLine = rawLine.substr(0, starPos);
        std::string line = trim(rawLine);
        if (line.empty()) continue;

        std::string uline = upper(line);

        // Top-level section headers
        if (uline.rfind("STUD ", 0) == 0) {
            auto toks = splitTokens(uline);
            if (toks.size() >= 2) model.job.structureType = toks[1];
            sec = Section::None;
            continue;
        }
        if (uline.rfind("START JOB INFORMATION", 0) == 0) { sec = Section::JobInfo; continue; }
        if (uline.rfind("END JOB INFORMATION", 0) == 0) { sec = Section::None; continue; }
        if (uline.rfind("INPUT WIDTH", 0) == 0) continue;
        if (uline.rfind("UNIT ", 0) == 0) {
            auto toks = splitTokens(uline);
            if (toks.size() >= 3) {
                model.job.lengthUnit = toks[1];
                model.job.forceUnit = toks[2];
            }
            continue;
        }
        if (uline == "JOINT COORDINATES") { sec = Section::JointCoords; continue; }
        if (uline == "MEMBER INCIDENCES") { sec = Section::MemberIncidences; continue; }
        if (uline.rfind("DEFINE MATERIAL START", 0) == 0) { sec = Section::DefineMaterial; continue; }
        if (uline.rfind("END DEFINE MATERIAL", 0) == 0) { sec = Section::None; activeMat = nullptr; continue; }
        if (uline.rfind("MEMBER PROPERTY", 0) == 0) { sec = Section::MemberProperty; continue; }
        if (uline == "CONSTANTS") { sec = Section::Constants; continue; }
        if (uline == "SUPPORTS") { sec = Section::Supports; continue; }
        if (uline.rfind("PERFORM ANALYSIS", 0) == 0) { model.analysisCommand = line; sec = Section::None; continue; }
        if (uline == "FINISH") { break; }

        if (uline.rfind("LOAD COMB ", 0) == 0) {
            auto toks = splitTokens(line);
            LoadCase lc;
            lc.isCombination = true;
            lc.type = "Combination";
            if (toks.size() >= 3) parseInt(toks[2], lc.id);
            if (toks.size() >= 4) {
                std::string t;
                for (size_t k = 3; k < toks.size(); ++k) {
                    if (!t.empty()) t += " ";
                    t += toks[k];
                }
                lc.title = t;
            }
            model.loadCases.push_back(lc);
            activeLoad = &model.loadCases.back();
            sec = Section::LoadComb;
            continue;
        }
        if (uline.rfind("LOAD ", 0) == 0) {
            auto toks = splitTokens(line);
            LoadCase lc;
            if (toks.size() >= 2) parseInt(toks[1], lc.id);
            lc.type = "None";
            lc.title = "LOAD CASE " + std::to_string(lc.id);
            for (size_t k = 2; k < toks.size(); ++k) {
                std::string uk = upper(toks[k]);
                if (uk == "LOADTYPE" && k + 1 < toks.size()) {
                    lc.type = toks[k + 1];
                    ++k;
                } else if (uk == "TITLE" && k + 1 < toks.size()) {
                    std::string t;
                    for (size_t j = k + 1; j < toks.size(); ++j) {
                        if (!t.empty()) t += " ";
                        t += toks[j];
                    }
                    lc.title = t;
                    break;
                }
            }
            model.loadCases.push_back(lc);
            activeLoad = &model.loadCases.back();
            sec = Section::LoadCase;
            continue;
        }
        if (activeLoad && (uline == "JOINT LOAD" || uline == "MEMBER LOAD")) {
            sec = (uline == "JOINT LOAD") ? Section::JointLoad : Section::MemberLoad;
            continue;
        }
        if (activeLoad && uline.rfind("SELFWEIGHT", 0) == 0) {
            auto toks = splitTokens(uline);
            activeLoad->selfWeight.enabled = true;
            if (toks.size() >= 2) activeLoad->selfWeight.dir = stringToMemberLoadDir(toks[1]);
            if (toks.size() >= 3) parseDouble(toks[2], activeLoad->selfWeight.factor);
            continue;
        }

        // Section body parsing
        switch (sec) {
        case Section::JobInfo: {
            if (uline.rfind("JOB NAME ", 0) == 0) model.job.jobName = trim(line.substr(9));
            else if (uline.rfind("JOB CLIENT ", 0) == 0) model.job.client = trim(line.substr(11));
            else if (uline.rfind("ENGINEER NAME ", 0) == 0) model.job.engineer = trim(line.substr(14));
            else if (uline.rfind("ENGINEER DATE ", 0) == 0) model.job.date = trim(line.substr(14));
            break;
        }
        case Section::JointCoords: {
            for (const auto& stmt : splitStatements(line)) {
                auto toks = splitTokens(stmt);
                if (toks.size() >= 4) {
                    Node n;
                    if (parseInt(toks[0], n.id) && parseDouble(toks[1], n.x) &&
                        parseDouble(toks[2], n.y) && parseDouble(toks[3], n.z)) {
                        if (auto* existing = model.findNode(n.id)) *existing = n;
                        else model.nodes.push_back(n);
                    } else {
                        res.warnings.push_back("Line " + std::to_string(lineNo) + ": invalid joint coordinate '" + stmt + "'");
                    }
                }
            }
            break;
        }
        case Section::MemberIncidences: {
            for (const auto& stmt : splitStatements(line)) {
                auto toks = splitTokens(stmt);
                if (toks.size() >= 3) {
                    Beam b;
                    if (parseInt(toks[0], b.id) && parseInt(toks[1], b.nodeI) && parseInt(toks[2], b.nodeJ)) {
                        if (auto* existing = model.findBeam(b.id)) *existing = b;
                        else model.beams.push_back(b);
                    } else {
                        res.warnings.push_back("Line " + std::to_string(lineNo) + ": invalid member incidence '" + stmt + "'");
                    }
                }
            }
            break;
        }
        case Section::DefineMaterial: {
            auto toks = splitTokens(line);
            if (toks.size() >= 2 && upper(toks[0]) == "ISOTROPIC") {
                Material m;
                m.name = upper(toks[1]);
                model.materials.push_back(m);
                activeMat = &model.materials.back();
            } else if (activeMat && toks.size() >= 2) {
                std::string k = upper(toks[0]);
                double val = 0.0;
                if (parseDouble(toks[1], val)) {
                    if (k == "E") activeMat->E = val;
                    else if (k == "POISSON") activeMat->poisson = val;
                    else if (k == "DENSITY") activeMat->density = val;
                    else if (k == "ALPHA") activeMat->alpha = val;
                }
            }
            break;
        }
        case Section::MemberProperty: {
            auto toks = splitTokens(line);
            size_t idx = 0;
            const std::set<std::string> stops = {"PRIS", "PRISMATIC", "TABLE", "UPTABLE"};
            auto ids = expandIdList(toks, idx, allBeamIds(), stops);
            if (ids.empty() || idx >= toks.size()) break;

            std::string kind = upper(toks[idx++]);
            SectionProperty prop;
            prop.id = model.nextPropertyId();
            if (kind == "PRIS" || kind == "PRISMATIC") {
                bool hasYd = false, hasZd = false, hasCustom = false;
                double yd = 0.3, zd = 0.3, ax = 0.0, ix = 0.0, iy = 0.0, iz = 0.0;
                while (idx + 1 < toks.size()) {
                    std::string k = upper(toks[idx]);
                    double v = 0.0;
                    if (!parseDouble(toks[idx + 1], v)) { ++idx; continue; }
                    if (k == "YD") { yd = v; hasYd = true; }
                    else if (k == "ZD") { zd = v; hasZd = true; }
                    else if (k == "AX") { ax = v; hasCustom = true; }
                    else if (k == "IX") { ix = v; hasCustom = true; }
                    else if (k == "IY") { iy = v; hasCustom = true; }
                    else if (k == "IZ") { iz = v; hasCustom = true; }
                    idx += 2;
                }
                if (hasCustom) {
                    prop = SectionProperty::makeCustom(prop.id, "PRIS GENERAL", ax, iz, iy, ix);
                } else if (hasYd && hasZd) {
                    prop = SectionProperty::makeRectangular(prop.id, yd, zd);
                } else if (hasYd) {
                    prop = SectionProperty::makeCircular(prop.id, yd);
                } else {
                    prop = SectionProperty::makeRectangular(prop.id, 0.3, 0.3);
                }
            } else {
                res.warnings.push_back("Line " + std::to_string(lineNo) + ": unsupported property keyword '" + kind + "', using default 0.3x0.3");
                prop = SectionProperty::makeRectangular(prop.id, 0.3, 0.3);
            }
            model.properties.push_back(prop);
            for (int bid : ids) {
                if (Beam* b = model.findBeam(bid)) b->propertyId = prop.id;
            }
            break;
        }
        case Section::Constants: {
            auto toks = splitTokens(line);
            if (toks.size() >= 3 && upper(toks[0]) == "MATERIAL") {
                std::string matName = upper(toks[1]);
                size_t idx = 2;
                if (upper(toks[idx]) == "MEMB") ++idx;
                auto ids = expandIdList(toks, idx, allBeamIds(), {});
                for (int bid : ids) {
                    if (Beam* b = model.findBeam(bid)) b->materialName = matName;
                }
            }
            break;
        }
        case Section::Supports: {
            auto toks = splitTokens(line);
            size_t idx = 0;
            const std::set<std::string> stops = {"FIXED", "PINNED", "ROLLER", "ENFORCED"};
            auto ids = expandIdList(toks, idx, allNodeIds(), stops);
            if (ids.empty() || idx >= toks.size()) break;
            std::string stype = upper(toks[idx++]);
            for (int nid : ids) {
                Support s = Support::makeFixed(nid);
                if (stype == "PINNED") {
                    s = Support::makePinned(nid);
                } else if (stype == "ROLLER") {
                    s = Support::makeRollerY(nid);
                } else if (stype == "FIXED" && idx < toks.size() && upper(toks[idx]) == "BUT") {
                    s.type = SupportType::FixedBut;
                    for (size_t k = idx + 1; k < toks.size(); ++k) {
                        std::string rel = upper(toks[k]);
                        if (rel == "FX") s.fixed[0] = false;
                        else if (rel == "FY") s.fixed[1] = false;
                        else if (rel == "FZ") s.fixed[2] = false;
                        else if (rel == "MX") s.fixed[3] = false;
                        else if (rel == "MY") s.fixed[4] = false;
                        else if (rel == "MZ") s.fixed[5] = false;
                    }
                }
                if (Support* existing = model.findSupport(nid)) *existing = s;
                else model.supports.push_back(s);
            }
            break;
        }
        case Section::JointLoad: {
            if (!activeLoad) break;
            auto toks = splitTokens(line);
            size_t idx = 0;
            const std::set<std::string> stops = {"FX", "FY", "FZ", "MX", "MY", "MZ"};
            auto ids = expandIdList(toks, idx, allNodeIds(), stops);
            NodalLoad nl;
            while (idx + 1 < toks.size()) {
                std::string k = upper(toks[idx]);
                double v = 0.0;
                if (!parseDouble(toks[idx + 1], v)) { ++idx; continue; }
                if (k == "FX") nl.fx = v;
                else if (k == "FY") nl.fy = v;
                else if (k == "FZ") nl.fz = v;
                else if (k == "MX") nl.mx = v;
                else if (k == "MY") nl.my = v;
                else if (k == "MZ") nl.mz = v;
                idx += 2;
            }
            for (int nid : ids) {
                NodalLoad copy = nl;
                copy.nodeId = nid;
                activeLoad->nodalLoads.push_back(copy);
            }
            break;
        }
        case Section::MemberLoad: {
            if (!activeLoad) break;
            auto toks = splitTokens(line);
            size_t idx = 0;
            const std::set<std::string> stops = {"UNI", "UNIFORM"};
            auto ids = expandIdList(toks, idx, allBeamIds(), stops);
            if (idx >= toks.size()) break;
            std::string lkind = upper(toks[idx++]);
            if (lkind == "UNI" || lkind == "UNIFORM") {
                MemberLoadDir dir = MemberLoadDir::GY;
                double w = 0.0;
                if (idx < toks.size() && !isNumber(toks[idx])) {
                    dir = stringToMemberLoadDir(upper(toks[idx++]));
                }
                if (idx < toks.size() && parseDouble(toks[idx], w)) {
                    for (int bid : ids) {
                        activeLoad->memberLoads.push_back({bid, w, dir});
                    }
                }
            } else {
                res.warnings.push_back("Line " + std::to_string(lineNo) + ": unsupported member load type '" + lkind + "'");
            }
            break;
        }
        case Section::LoadComb: {
            if (!activeLoad) break;
            auto toks = splitTokens(line);
            for (size_t k = 0; k + 1 < toks.size(); k += 2) {
                int cid = 0;
                double fac = 1.0;
                if (parseInt(toks[k], cid) && parseDouble(toks[k + 1], fac)) {
                    activeLoad->combFactors.push_back({cid, fac});
                }
            }
            break;
        }
        case Section::LoadCase:
        case Section::None:
            break;
        }
    }

    (void)pendingMatName;

    if (model.nodes.empty()) {
        res.ok = false;
        res.errors.push_back("No joints defined in JOINT COORDINATES.");
        return res;
    }
    if (model.beams.empty()) {
        res.ok = false;
        res.errors.push_back("No members defined in MEMBER INCIDENCES.");
        return res;
    }
    if (model.materials.empty()) {
        model.materials.push_back(Material{});
    }
    if (model.properties.empty()) {
        model.properties.push_back(SectionProperty::makeRectangular(1, 0.35, 0.35, "DEFAULT 350x350"));
    }
    for (auto& b : model.beams) {
        if (b.propertyId == 0) b.propertyId = model.properties.front().id;
        if (b.materialName.empty()) b.materialName = model.materials.front().name;
    }

    outModel = std::move(model);
    return res;
}

} // namespace stud
