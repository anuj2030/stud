#include "gl/Viewport3D.hpp"

#include <QMouseEvent>
#include <QOpenGLContext>
#include <QPainter>
#include <QSurfaceFormat>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>

namespace stud {

namespace {
constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

QVector3D toQ(const Vec3& v) {
    return QVector3D(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
}

float pointToSegmentDistSq(const QPointF& p, const QPointF& a, const QPointF& b) {
    const QPointF ab = b - a;
    const float lenSq = static_cast<float>(ab.x() * ab.x() + ab.y() * ab.y());
    if (lenSq < 1e-4f) {
        const QPointF d = p - a;
        return static_cast<float>(d.x() * d.x() + d.y() * d.y());
    }
    const QPointF ap = p - a;
    float t = static_cast<float>((ap.x() * ab.x() + ap.y() * ab.y()) / lenSq);
    t = std::clamp(t, 0.0f, 1.0f);
    const QPointF closest = a + ab * t;
    const QPointF d = p - closest;
    return static_cast<float>(d.x() * d.x() + d.y() * d.y());
}
} // namespace

Viewport3D::Viewport3D(QWidget* parent) : QOpenGLWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(360, 260);
}

Viewport3D::~Viewport3D() {
    if (!glReady_) return;
    makeCurrent();
    vboLines_.destroy();
    vboTris_.destroy();
    vboPoints_.destroy();
    vaoLines_.destroy();
    vaoTris_.destroy();
    vaoPoints_.destroy();
    shader_.reset();
    doneCurrent();
}

void Viewport3D::setModel(StructuralModel* model) {
    model_ = model;
    footings_.clear();
    selectedNodes_.clear();
    selectedBeams_.clear();
    beamDrawStartNode_ = -1;
    hoveredNodeId_ = -1;
    hoveredBeamId_ = -1;
    sceneDirty_ = true;
    zoomFit();
    update();
}

void Viewport3D::setFootings(const std::vector<FootingResult>& footings) {
    footings_ = footings;
    rebuildScene();
}

void Viewport3D::rebuildScene() {
    sceneDirty_ = true;
    if (!model_) {
        lineVerts_.clear();
        triVerts_.clear();
        pointVerts_.clear();
        update();
        return;
    }

    lineVerts_.clear();
    triVerts_.clear();
    pointVerts_.clear();

    Vec3 bbMin, bbMax;
    model_->computeBoundingBox(bbMin, bbMax);
    const Vec3 bbSize = bbMax - bbMin;
    const double span = std::max({bbSize.x, bbSize.y, bbSize.z, 4.0});

    // 1. Ground XZ grid
    if (opts_.showGrid) {
        const float gridStep = (span > 30.0) ? 2.0f : 1.0f;
        const float minX = static_cast<float>(std::floor((bbMin.x - 2.0) / gridStep) * gridStep);
        const float maxX = static_cast<float>(std::ceil((bbMax.x + 2.0) / gridStep) * gridStep);
        const float minZ = static_cast<float>(std::floor((bbMin.z - 2.0) / gridStep) * gridStep);
        const float maxZ = static_cast<float>(std::ceil((bbMax.z + 2.0) / gridStep) * gridStep);
        const float gy = static_cast<float>(bbMin.y);
        const QVector4D minorCol(0.76f, 0.80f, 0.85f, 0.65f);
        const QVector4D majorCol(0.58f, 0.64f, 0.72f, 0.85f);

        for (float x = minX; x <= maxX + 0.001f; x += gridStep) {
            const bool major = (std::abs(std::fmod(x, gridStep * 5.0f)) < 0.01f);
            addLine(lineVerts_, {x, gy, minZ}, {x, gy, maxZ}, major ? majorCol : minorCol);
        }
        for (float z = minZ; z <= maxZ + 0.001f; z += gridStep) {
            const bool major = (std::abs(std::fmod(z, gridStep * 5.0f)) < 0.01f);
            addLine(lineVerts_, {minX, gy, z}, {maxX, gy, z}, major ? majorCol : minorCol);
        }
    }

    // 2. Origin world axes
    if (opts_.showAxes) {
        const float aLen = static_cast<float>(span * 0.14);
        addLine(lineVerts_, {0, 0, 0}, {aLen, 0, 0}, {0.82f, 0.18f, 0.18f, 1.0f});
        addLine(lineVerts_, {0, 0, 0}, {0, aLen, 0}, {0.15f, 0.62f, 0.22f, 1.0f});
        addLine(lineVerts_, {0, 0, 0}, {0, 0, aLen}, {0.14f, 0.36f, 0.82f, 1.0f});
    }

    // Active post-processing case
    const LoadCaseResult* lcr = nullptr;
    if (model_->results.valid) {
        auto it = model_->results.caseResults.find(opts_.activeLoadCaseId);
        if (it != model_->results.caseResults.end()) lcr = &it->second;
        else if (!model_->results.caseResults.empty()) lcr = &model_->results.caseResults.begin()->second;
    }

    // Auto-scale factors for deformed shape and diagrams
    const double autoDefScale = (lcr && lcr->maxDisplacement > 1e-9)
                                ? (span * 0.08 / lcr->maxDisplacement) * opts_.deformScale
                                : 1.0;
    const double autoBmdScale = (lcr && lcr->maxMomentZ > 1e-9)
                                ? (span * 0.09 / lcr->maxMomentZ) * opts_.diagramScale
                                : 0.01;
    const double autoSfdScale = (lcr && lcr->maxShearY > 1e-9)
                                ? (span * 0.08 / lcr->maxShearY) * opts_.diagramScale
                                : 0.01;

    // 3. Members
    for (const auto& b : model_->beams) {
        const Node* ni = model_->findNode(b.nodeI);
        const Node* nj = model_->findNode(b.nodeJ);
        if (!ni || !nj) continue;
        const Vec3 pi{ni->x, ni->y, ni->z};
        const Vec3 pj{nj->x, nj->y, nj->z};
        Vec3 ex, ey, ez;
        if (!model_->computeLocalAxes(b, ex, ey, ez)) continue;

        const bool isSel = (selectedBeams_.count(b.id) > 0);
        const bool isHover = (b.id == hoveredBeamId_ &&
                              (toolMode_ == ToolMode::AssignBeamCursor || toolMode_ == ToolMode::BeamsCursor));
        QVector4D baseCol(0.18f, 0.30f, 0.48f, 1.0f);
        if (opts_.showUnityColors && lcr) {
            auto rit = lcr->beamResults.find(b.id);
            if (rit != lcr->beamResults.end()) baseCol = unityColor(rit->second.unityCheck);
        }
        if (opts_.showDeformed && lcr) {
            baseCol = QVector4D(0.55f, 0.60f, 0.66f, 0.55f);
        }
        if (isHover) baseCol = QVector4D(0.95f, 0.52f, 0.08f, 1.0f);
        if (isSel) baseCol = QVector4D(0.92f, 0.14f, 0.14f, 1.0f);

        // Centerline
        addLine(lineVerts_, toQ(pi), toQ(pj), baseCol);

        // 3D Extruded solid prism (STUD 3D Rendered / Structural Section mode)
        if (opts_.extruded3D && !opts_.showDeformed && !opts_.showBMD && !opts_.showSFD) {
            const SectionProperty* prop = model_->findProperty(b.propertyId);
            const double yd = prop ? prop->yd : 0.35;
            const double zd = prop ? prop->zd : 0.25;
            QVector4D solidCol = isSel
                ? QVector4D(0.92f, 0.22f, 0.20f, 1.0f)
                : (isHover ? QVector4D(0.95f, 0.60f, 0.16f, 0.96f)
                           : ((opts_.showUnityColors && lcr) ? baseCol : QVector4D(0.46f, 0.62f, 0.78f, 0.96f)));
            addPrismMember(triVerts_, pi, pj, ex, ey, ez, yd, zd, solidCol);
        }

        // Deformed shape curve
        if (opts_.showDeformed && lcr) {
            auto rit = lcr->beamResults.find(b.id);
            if (rit != lcr->beamResults.end()) {
                const auto& smps = rit->second.samples;
                const QVector4D defCol(0.05f, 0.38f, 0.85f, 1.0f);
                for (size_t k = 1; k < smps.size(); ++k) {
                    const Vec3 a = smps[k - 1].undeformed + smps[k - 1].displacement * autoDefScale;
                    const Vec3 c = smps[k].undeformed + smps[k].displacement * autoDefScale;
                    addLine(lineVerts_, toQ(a), toQ(c), defCol);
                }
            }
        }

        // Bending Moment Diagram (Mz)
        if (opts_.showBMD && lcr) {
            auto rit = lcr->beamResults.find(b.id);
            if (rit != lcr->beamResults.end()) {
                const auto& br = rit->second;
                const auto& smps = br.samples;
                const QVector4D fillCol(0.86f, 0.28f, 0.22f, 0.42f);
                const QVector4D edgeCol(0.75f, 0.12f, 0.10f, 1.0f);
                for (size_t k = 1; k < smps.size(); ++k) {
                    const QVector3D u0 = toQ(smps[k - 1].undeformed);
                    const QVector3D u1 = toQ(smps[k].undeformed);
                    const QVector3D d0 = u0 + toQ(br.localY * (-smps[k - 1].momentZ * autoBmdScale));
                    const QVector3D d1 = u1 + toQ(br.localY * (-smps[k].momentZ * autoBmdScale));
                    addQuad(triVerts_, u0, u1, d1, d0, fillCol);
                    addLine(lineVerts_, d0, d1, edgeCol);
                    if (k == 1) addLine(lineVerts_, u0, d0, edgeCol);
                    if (k + 1 == smps.size()) addLine(lineVerts_, u1, d1, edgeCol);
                }
            }
        }

        // Shear Force Diagram (Fy)
        if (opts_.showSFD && lcr) {
            auto rit = lcr->beamResults.find(b.id);
            if (rit != lcr->beamResults.end()) {
                const auto& br = rit->second;
                const auto& smps = br.samples;
                const QVector4D fillCol(0.14f, 0.56f, 0.32f, 0.40f);
                const QVector4D edgeCol(0.08f, 0.44f, 0.22f, 1.0f);
                for (size_t k = 1; k < smps.size(); ++k) {
                    const QVector3D u0 = toQ(smps[k - 1].undeformed);
                    const QVector3D u1 = toQ(smps[k].undeformed);
                    const QVector3D d0 = u0 + toQ(br.localY * (smps[k - 1].shearY * autoSfdScale));
                    const QVector3D d1 = u1 + toQ(br.localY * (smps[k].shearY * autoSfdScale));
                    addQuad(triVerts_, u0, u1, d1, d0, fillCol);
                    addLine(lineVerts_, d0, d1, edgeCol);
                    if (k == 1) addLine(lineVerts_, u0, d0, edgeCol);
                    if (k + 1 == smps.size()) addLine(lineVerts_, u1, d1, edgeCol);
                }
            }
        }
    }

    // 4. Nodes as GL points (plus highlight box for selected/hovered nodes)
    for (const auto& n : model_->nodes) {
        const bool isSel = (selectedNodes_.count(n.id) > 0) || (n.id == beamDrawStartNode_);
        const bool isHover = (n.id == hoveredNodeId_ &&
                              (toolMode_ == ToolMode::AssignNodeCursor ||
                               toolMode_ == ToolMode::AddBeamCursor ||
                               toolMode_ == ToolMode::NodesCursor));
        const QVector4D col = isSel ? QVector4D(0.95f, 0.10f, 0.10f, 1.0f)
                                    : (isHover ? QVector4D(0.95f, 0.52f, 0.08f, 1.0f)
                                               : QVector4D(0.10f, 0.14f, 0.20f, 1.0f));
        pointVerts_.push_back({
            static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z),
            0.0f, 1.0f, 0.0f,
            col.x(), col.y(), col.z(), col.w()
        });
        if (isSel || isHover) {
            const float hs = static_cast<float>(span * (isSel ? 0.015 : 0.012));
            addBox(triVerts_, {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)},
                   {hs, 0, 0}, {0, hs, 0}, {0, 0, hs}, col);
        }
    }

    // 5. Supports
    if (opts_.showSupports) {
        const float supH = static_cast<float>(span * 0.04);
        for (const auto& s : model_->supports) {
            const Node* n = model_->findNode(s.nodeId);
            if (!n) continue;
            const QVector3D pos(static_cast<float>(n->x), static_cast<float>(n->y), static_cast<float>(n->z));
            const std::string lbl = s.typeLabel();
            if (lbl == "FIXED") {
                addBox(triVerts_, pos - QVector3D(0, supH * 0.45f, 0),
                       {supH * 0.55f, 0, 0}, {0, supH * 0.42f, 0}, {0, 0, supH * 0.55f},
                       {0.25f, 0.30f, 0.38f, 1.0f});
            } else if (lbl == "PINNED") {
                addPyramid(triVerts_, pos, supH * 0.55f, supH * 0.85f, {0.20f, 0.46f, 0.68f, 1.0f});
            } else {
                addPyramid(triVerts_, pos, supH * 0.50f, supH * 0.70f, {0.35f, 0.58f, 0.32f, 1.0f});
                addLine(lineVerts_, pos + QVector3D(-supH * 0.6f, -supH * 0.85f, 0),
                        pos + QVector3D(supH * 0.6f, -supH * 0.85f, 0), {0.15f, 0.45f, 0.20f, 1.0f});
            }
        }
    }

    // 5b. Designed 3D concrete isolated footings
    if (opts_.showFootings && !footings_.empty()) {
        for (const auto& f : footings_) {
            const float hx = static_cast<float>(0.5 * f.lengthX);
            const float hy = static_cast<float>(0.5 * f.depth);
            const float hz = static_cast<float>(0.5 * f.widthZ);
            const QVector3D center(
                static_cast<float>(f.position.x),
                static_cast<float>(f.position.y) - hy,
                static_cast<float>(f.position.z));

            const bool isSel = (selectedNodes_.count(f.nodeId) > 0);
            QVector4D col(0.68f, 0.71f, 0.74f, 0.94f); // concrete grey
            if (f.status == "FAIL" || f.status == "UPLIFT") {
                col = QVector4D(0.86f, 0.30f, 0.26f, 0.94f);
            } else if (isSel) {
                col = QVector4D(0.92f, 0.62f, 0.22f, 0.96f);
            }
            addBox(triVerts_, center, {hx, 0, 0}, {0, hy, 0}, {0, 0, hz}, col);

            // Crisp dark edge outline around footing pad
            const QVector4D edge = isSel ? QVector4D(0.80f, 0.16f, 0.10f, 1.0f)
                                         : QVector4D(0.28f, 0.32f, 0.38f, 1.0f);
            const QVector3D p000 = center + QVector3D(-hx, -hy, -hz);
            const QVector3D p100 = center + QVector3D( hx, -hy, -hz);
            const QVector3D p101 = center + QVector3D( hx, -hy,  hz);
            const QVector3D p001 = center + QVector3D(-hx, -hy,  hz);
            const QVector3D p010 = center + QVector3D(-hx,  hy, -hz);
            const QVector3D p110 = center + QVector3D( hx,  hy, -hz);
            const QVector3D p111 = center + QVector3D( hx,  hy,  hz);
            const QVector3D p011 = center + QVector3D(-hx,  hy,  hz);
            addLine(lineVerts_, p000, p100, edge); addLine(lineVerts_, p100, p101, edge);
            addLine(lineVerts_, p101, p001, edge); addLine(lineVerts_, p001, p000, edge);
            addLine(lineVerts_, p010, p110, edge); addLine(lineVerts_, p110, p111, edge);
            addLine(lineVerts_, p111, p011, edge); addLine(lineVerts_, p011, p010, edge);
            addLine(lineVerts_, p000, p010, edge); addLine(lineVerts_, p100, p110, edge);
            addLine(lineVerts_, p101, p111, edge); addLine(lineVerts_, p001, p011, edge);
        }
    }

    // 6. Loads for active load case
    if (opts_.showLoads) {
        const LoadCase* lc = model_->findLoadCase(opts_.activeLoadCaseId);
        if (lc && !lc->isCombination) {
            const float arrowLen = static_cast<float>(span * 0.085);
            const QVector4D loadCol(0.08f, 0.48f, 0.16f, 1.0f);
            const QVector4D jointCol(0.76f, 0.12f, 0.56f, 1.0f);

            for (const auto& nl : lc->nodalLoads) {
                const Node* n = model_->findNode(nl.nodeId);
                if (!n) continue;
                const QVector3D f(static_cast<float>(nl.fx), static_cast<float>(nl.fy), static_cast<float>(nl.fz));
                if (f.length() > 1e-6f) {
                    const QVector3D pos(static_cast<float>(n->x), static_cast<float>(n->y), static_cast<float>(n->z));
                    addArrow(lineVerts_, triVerts_, pos, -f.normalized(), arrowLen * 1.15f, jointCol);
                }
            }
            for (const auto& ml : lc->memberLoads) {
                const Beam* b = model_->findBeam(ml.beamId);
                if (!b) continue;
                const Node* ni = model_->findNode(b->nodeI);
                const Node* nj = model_->findNode(b->nodeJ);
                if (!ni || !nj) continue;
                const Vec3 pi{ni->x, ni->y, ni->z};
                const Vec3 pj{nj->x, nj->y, nj->z};
                Vec3 ex, ey, ez;
                model_->computeLocalAxes(*b, ex, ey, ez);

                Vec3 dir{0, -1, 0};
                if (ml.dir == MemberLoadDir::GX) dir = {1, 0, 0};
                else if (ml.dir == MemberLoadDir::GY) dir = {0, 1, 0};
                else if (ml.dir == MemberLoadDir::GZ) dir = {0, 0, 1};
                else if (ml.dir == MemberLoadDir::LX) dir = ex;
                else if (ml.dir == MemberLoadDir::LY) dir = ey;
                else if (ml.dir == MemberLoadDir::LZ) dir = ez;
                if (ml.w < 0.0) dir = dir * -1.0;

                const QVector3D d = toQ(dir).normalized();
                const int nArrows = 5;
                QVector3D prevTail;
                for (int k = 0; k < nArrows; ++k) {
                    const double s = static_cast<double>(k) / (nArrows - 1);
                    const QVector3D tip = toQ(pi + (pj - pi) * s);
                    const QVector3D tail = tip - d * (arrowLen * 0.72f);
                    addArrow(lineVerts_, triVerts_, tip, -d, arrowLen * 0.72f, loadCol);
                    if (k > 0) addLine(lineVerts_, prevTail, tail, loadCol);
                    prevTail = tail;
                }
            }
        }
    }

    if (glReady_) {
        makeCurrent();
        uploadBuffer(vboLines_, lineVerts_);
        uploadBuffer(vboTris_, triVerts_);
        uploadBuffer(vboPoints_, pointVerts_);
        doneCurrent();
        sceneDirty_ = false;
    }
    update();
}

void Viewport3D::initializeGL() {
    initializeOpenGLFunctions();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const bool isES = QOpenGLContext::currentContext()->isOpenGLES();

    const char* vsES = R"(
        #version 300 es
        precision highp float;
        layout(location = 0) in vec3 aPos;
        layout(location = 1) in vec3 aNormal;
        layout(location = 2) in vec4 aColor;
        uniform mat4 uMVP;
        uniform float uPointSize;
        out vec3 vNormal;
        out vec4 vColor;
        void main() {
            gl_Position = uMVP * vec4(aPos, 1.0);
            gl_PointSize = uPointSize;
            vNormal = aNormal;
            vColor = aColor;
        }
    )";

    const char* fsES = R"(
        #version 300 es
        precision mediump float;
        in vec3 vNormal;
        in vec4 vColor;
        uniform int uLit;
        uniform vec3 uLightDir;
        out vec4 fragColor;
        void main() {
            if (uLit == 1) {
                vec3 n = normalize(vNormal);
                float diff = abs(dot(n, normalize(uLightDir)));
                float shade = 0.42 + 0.58 * diff;
                fragColor = vec4(vColor.rgb * shade, vColor.a);
            } else {
                fragColor = vColor;
            }
        }
    )";

    const char* vsCore = R"(
        #version 330 core
        layout(location = 0) in vec3 aPos;
        layout(location = 1) in vec3 aNormal;
        layout(location = 2) in vec4 aColor;
        uniform mat4 uMVP;
        uniform float uPointSize;
        out vec3 vNormal;
        out vec4 vColor;
        void main() {
            gl_Position = uMVP * vec4(aPos, 1.0);
            gl_PointSize = uPointSize;
            vNormal = aNormal;
            vColor = aColor;
        }
    )";

    const char* fsCore = R"(
        #version 330 core
        in vec3 vNormal;
        in vec4 vColor;
        uniform int uLit;
        uniform vec3 uLightDir;
        out vec4 fragColor;
        void main() {
            if (uLit == 1) {
                vec3 n = normalize(vNormal);
                float diff = abs(dot(n, normalize(uLightDir)));
                float shade = 0.42 + 0.58 * diff;
                fragColor = vec4(vColor.rgb * shade, vColor.a);
            } else {
                fragColor = vColor;
            }
        }
    )";

    shader_ = std::make_unique<QOpenGLShaderProgram>();
    shader_->addShaderFromSourceCode(QOpenGLShader::Vertex, isES ? vsES : vsCore);
    shader_->addShaderFromSourceCode(QOpenGLShader::Fragment, isES ? fsES : fsCore);
    shader_->link();

    mvpLoc_ = shader_->uniformLocation("uMVP");
    litLoc_ = shader_->uniformLocation("uLit");
    lightDirLoc_ = shader_->uniformLocation("uLightDir");
    pointSizeLoc_ = shader_->uniformLocation("uPointSize");

    auto setupVAO = [this](QOpenGLVertexArrayObject& vao, QOpenGLBuffer& vbo) {
        vao.create();
        vao.bind();
        vbo.create();
        vbo.bind();
        vbo.setUsagePattern(QOpenGLBuffer::DynamicDraw);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(0));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(3 * sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(6 * sizeof(float)));
        vao.release();
        vbo.release();
    };

    setupVAO(vaoLines_, vboLines_);
    setupVAO(vaoTris_, vboTris_);
    setupVAO(vaoPoints_, vboPoints_);

    if (!isES) {
        glEnable(GL_PROGRAM_POINT_SIZE);
    }

    glReady_ = true;
    if (sceneDirty_) {
        uploadBuffer(vboLines_, lineVerts_);
        uploadBuffer(vboTris_, triVerts_);
        uploadBuffer(vboPoints_, pointVerts_);
        sceneDirty_ = false;
    }
}

void Viewport3D::uploadBuffer(QOpenGLBuffer& vbo, const std::vector<Vertex>& verts) {
    vbo.bind();
    if (verts.empty()) {
        vbo.allocate(nullptr, 0);
    } else {
        vbo.allocate(verts.data(), static_cast<int>(verts.size() * sizeof(Vertex)));
    }
    vbo.release();
}

void Viewport3D::resizeGL(int, int) {
    update();
}

void Viewport3D::paintGL() {
    if (sceneDirty_ && glReady_) {
        uploadBuffer(vboLines_, lineVerts_);
        uploadBuffer(vboTris_, triVerts_);
        uploadBuffer(vboPoints_, pointVerts_);
        sceneDirty_ = false;
    }

    // Classic V8i crisp off-white modeling canvas
    glClearColor(0.955f, 0.968f, 0.985f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if (shader_ && shader_->isLinked()) {
        const QMatrix4x4 mvp = projMatrix() * viewMatrix();
        shader_->bind();
        shader_->setUniformValue(mvpLoc_, mvp);
        shader_->setUniformValue(lightDirLoc_, QVector3D(0.55f, 0.85f, 0.45f));
        shader_->setUniformValue(pointSizeLoc_, 6.0f);

        // Opaque + translucent triangles
        if (!triVerts_.empty()) {
            shader_->setUniformValue(litLoc_, 1);
            vaoTris_.bind();
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(triVerts_.size()));
            vaoTris_.release();
        }

        // Lines
        if (!lineVerts_.empty()) {
            shader_->setUniformValue(litLoc_, 0);
            vaoLines_.bind();
            glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts_.size()));
            vaoLines_.release();
        }

        // Nodes
        if (!pointVerts_.empty()) {
            shader_->setUniformValue(litLoc_, 0);
            shader_->setUniformValue(pointSizeLoc_, 6.5f);
            vaoPoints_.bind();
            glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(pointVerts_.size()));
            vaoPoints_.release();
        }
        shader_->release();
    }

    // Crisp 2D painter overlay (labels, axis triad, status HUD)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    drawOverlay(p);
    p.end();
}

void Viewport3D::drawOverlay(QPainter& p) {
    if (!model_) return;
    const QMatrix4x4 mvp = projMatrix() * viewMatrix();

    QFont labelFont("Sans", 8);
    p.setFont(labelFont);

    if (opts_.showNodeLabels) {
        p.setPen(QColor(22, 42, 84));
        for (const auto& n : model_->nodes) {
            bool ok = false;
            const QPointF pt = projectPoint({static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)}, mvp, ok);
            if (!ok) continue;
            if (selectedNodes_.count(n.id) > 0) {
                p.setPen(QColor(200, 20, 20));
                p.drawText(pt + QPointF(5, -5), QString::number(n.id));
                p.setPen(QColor(22, 42, 84));
            } else {
                p.drawText(pt + QPointF(5, -5), QString::number(n.id));
            }
        }
    }

    if (opts_.showBeamLabels || opts_.showPropertyLabels) {
        for (const auto& b : model_->beams) {
            const Node* ni = model_->findNode(b.nodeI);
            const Node* nj = model_->findNode(b.nodeJ);
            if (!ni || !nj) continue;
            const QVector3D mid(
                static_cast<float>(0.5 * (ni->x + nj->x)),
                static_cast<float>(0.5 * (ni->y + nj->y)),
                static_cast<float>(0.5 * (ni->z + nj->z)));
            bool ok = false;
            const QPointF pt = projectPoint(mid, mvp, ok);
            if (!ok) continue;
            QString txt;
            if (opts_.showBeamLabels) txt += QString::number(b.id);
            if (opts_.showPropertyLabels) {
                if (!txt.isEmpty()) txt += " ";
                txt += QString("R%1").arg(b.propertyId);
            }
            if (selectedBeams_.count(b.id) > 0) p.setPen(QColor(210, 24, 24));
            else if (opts_.showPropertyLabels && !opts_.showBeamLabels) p.setPen(QColor(18, 52, 168));
            else p.setPen(QColor(135, 32, 32));
            p.drawText(pt + QPointF(3, -3), txt);
        }
    }

    // Rubber-band box selection marquee
    if (boxSelecting_) {
        const QRect nr = selectionRect_.normalized();
        p.setPen(QPen(QColor(34, 98, 200), 1.3, Qt::DashLine));
        p.setBrush(QColor(68, 134, 232, 38));
        p.drawRect(nr);
    }

    // Live dashed line while drawing a beam between 2 joints
    if (toolMode_ == ToolMode::AddBeamCursor && beamDrawStartNode_ >= 0) {
        if (const Node* n = model_->findNode(beamDrawStartNode_)) {
            bool ok = false;
            const QPointF sp = projectPoint({static_cast<float>(n->x), static_cast<float>(n->y), static_cast<float>(n->z)}, mvp, ok);
            if (ok) {
                p.setPen(QPen(QColor(220, 48, 32), 2.0, Qt::DashLine));
                p.drawLine(sp, QPointF(hoverPos_));
            }
        }
    }

    // Cursor placement snap ring in Add Node mode
    if (toolMode_ == ToolMode::AddNodeCursor) {
        QVector3D hit;
        if (rayIntersectPlaneY(hoverPos_, activePlaneY_, hit)) {
            const float sx = std::round(hit.x() * 2.0f) * 0.5f;
            const float sz = std::round(hit.z() * 2.0f) * 0.5f;
            bool ok = false;
            const QPointF sp = projectPoint({sx, activePlaneY_, sz}, mvp, ok);
            if (ok) {
                p.setPen(QPen(QColor(200, 32, 32), 1.8));
                p.setBrush(QColor(255, 80, 60, 80));
                p.drawEllipse(sp, 5, 5);
                p.drawText(sp + QPointF(8, -6), QString("(%1, %2, %3)").arg(sx, 0, 'f', 1).arg(activePlaneY_, 0, 'f', 1).arg(sz, 0, 'f', 1));
            }
        }
    }

    // Active cursor mode banner (top-center)
    if (!cursorBanner_.isEmpty()) {
        QFont bf("Sans", 8, QFont::Bold);
        p.setFont(bf);
        const QRect br = p.fontMetrics().boundingRect(cursorBanner_).adjusted(-10, -4, 10, 4);
        const QRect dst((width() - br.width()) / 2, 10, br.width(), br.height());
        p.setPen(QColor(46, 98, 178));
        p.setBrush(QColor(255, 248, 214, 238));
        p.drawRoundedRect(dst, 3, 3);
        p.setPen(QColor(28, 42, 68));
        p.drawText(dst, Qt::AlignCenter, cursorBanner_);
        p.setFont(labelFont);
    }

    // Bottom-left mini triad matching camera orientation
    const QPointF origin(48, height() - 48);
    const QMatrix4x4 rotOnly = viewMatrix();
    auto drawAxis = [&](const QVector3D& dir, const QColor& col, const QString& lbl) {
        const QVector3D r = rotOnly.mapVector(dir).normalized();
        const QPointF tip = origin + QPointF(r.x() * 30.0f, -r.y() * 30.0f);
        p.setPen(QPen(col, 2.0));
        p.drawLine(origin, tip);
        p.setPen(col);
        p.drawText(tip + QPointF(r.x() * 6.0f - 3.0f, -r.y() * 6.0f + 4.0f), lbl);
    };
    drawAxis({1, 0, 0}, QColor(205, 38, 38), "X");
    drawAxis({0, 1, 0}, QColor(32, 148, 52), "Y");
    drawAxis({0, 0, 1}, QColor(30, 88, 196), "Z");

    // Top-right HUD badge for active load case & peak response
    QString hud;
    if (const LoadCase* lc = model_->findLoadCase(opts_.activeLoadCaseId)) {
        hud = QString("Load Case %1: %2").arg(lc->id).arg(QString::fromStdString(lc->title));
    }
    if (model_->results.valid) {
        auto it = model_->results.caseResults.find(opts_.activeLoadCaseId);
        if (it != model_->results.caseResults.end()) {
            const auto& r = it->second;
            hud += QString("\nMax |Δ| = %1 mm   Max |Mz| = %2 kN·m")
                       .arg(r.maxDisplacement * 1000.0, 0, 'f', 2)
                       .arg(r.maxMomentZ, 0, 'f', 2);
            if (opts_.showDeformed) hud += QString("\nDeformed Scale: %1×").arg(opts_.deformScale, 0, 'f', 1);
            if (opts_.showBMD) hud += "\nOverlay: Bending Moment Mz";
            if (opts_.showSFD) hud += "\nOverlay: Shear Force Fy";
        }
    }
    if (!hud.isEmpty()) {
        QFont hudFont("Sans", 8);
        p.setFont(hudFont);
        const QRect box = p.fontMetrics().boundingRect(QRect(0, 0, 320, 100), Qt::AlignLeft, hud).adjusted(-8, -5, 8, 5);
        const QRect dst(width() - box.width() - 12, 12, box.width(), box.height());
        p.setPen(QColor(165, 178, 196));
        p.setBrush(QColor(255, 255, 255, 215));
        p.drawRoundedRect(dst, 3, 3);
        p.setPen(QColor(28, 42, 64));
        p.drawText(dst.adjusted(8, 5, -8, -5), Qt::AlignLeft | Qt::AlignVCenter, hud);
    }

    // Top-left subtle GL info badge
    p.setFont(QFont("Sans", 7));
    p.setPen(QColor(100, 116, 138));
    const bool isES = QOpenGLContext::currentContext() && QOpenGLContext::currentContext()->isOpenGLES();
    p.drawText(10, 18, isES ? "OpenGL ES 3.0 Viewport" : "OpenGL Viewport (ES 3.0 Shader Path)");
}

QMatrix4x4 Viewport3D::viewMatrix() const {
    const float yaw = yawDeg_ * kDegToRad;
    const float pitch = pitchDeg_ * kDegToRad;
    const float cx = std::cos(pitch) * std::sin(yaw);
    const float cy = std::sin(pitch);
    const float cz = std::cos(pitch) * std::cos(yaw);
    const QVector3D eye = target_ + QVector3D(cx, cy, cz) * distance_;
    QVector3D up(0, 1, 0);
    if (std::abs(pitchDeg_) > 85.0f) {
        up = QVector3D(-std::sin(yaw), 0, -std::cos(yaw));
    }
    QMatrix4x4 v;
    v.lookAt(eye, target_, up);
    return v;
}

QMatrix4x4 Viewport3D::projMatrix() const {
    QMatrix4x4 p;
    const float aspect = static_cast<float>(width()) / std::max(1, height());
    p.perspective(40.0f, aspect, 0.1f, 500.0f);
    return p;
}

QPointF Viewport3D::projectPoint(const QVector3D& pt, const QMatrix4x4& mvp, bool& visible) const {
    const QVector4D clip = mvp * QVector4D(pt, 1.0f);
    if (clip.w() <= 0.001f) {
        visible = false;
        return {};
    }
    const QVector3D ndc(clip.x() / clip.w(), clip.y() / clip.w(), clip.z() / clip.w());
    visible = (ndc.z() >= -1.0f && ndc.z() <= 1.0f);
    return QPointF((ndc.x() * 0.5f + 0.5f) * width(), (1.0f - (ndc.y() * 0.5f + 0.5f)) * height());
}

void Viewport3D::setViewPreset(ViewPreset preset) {
    switch (preset) {
    case ViewPreset::Isometric: yawDeg_ = 38.0f;  pitchDeg_ = 24.0f;  break;
    case ViewPreset::Front:     yawDeg_ = 0.0f;   pitchDeg_ = 0.0f;   break;
    case ViewPreset::Back:      yawDeg_ = 180.0f; pitchDeg_ = 0.0f;   break;
    case ViewPreset::Left:      yawDeg_ = -90.0f; pitchDeg_ = 0.0f;   break;
    case ViewPreset::Right:     yawDeg_ = 90.0f;  pitchDeg_ = 0.0f;   break;
    case ViewPreset::Top:       yawDeg_ = 0.0f;   pitchDeg_ = 89.0f;  break;
    case ViewPreset::Bottom:    yawDeg_ = 0.0f;   pitchDeg_ = -89.0f; break;
    }
    update();
}

void Viewport3D::zoomFit() {
    if (!model_) return;
    Vec3 mn, mx;
    model_->computeBoundingBox(mn, mx);
    const Vec3 mid = (mn + mx) * 0.5;
    const Vec3 sz = mx - mn;
    target_ = toQ(mid);
    const float diag = static_cast<float>(std::max({sz.norm(), 4.0}));
    distance_ = diag * 1.48f;
    update();
}

void Viewport3D::setToolMode(ToolMode mode) {
    toolMode_ = mode;
    beamDrawStartNode_ = -1;
    hoveredNodeId_ = -1;
    hoveredBeamId_ = -1;
    boxSelecting_ = false;
    switch (mode) {
    case ToolMode::GeometryCursor:
        setCursor(Qt::ArrowCursor);
        cursorBanner_.clear();
        break;
    case ToolMode::NodesCursor:
        setCursor(Qt::CrossCursor);
        cursorBanner_ = "Nodes Cursor — Click/Drag to select joints  |  Right-drag Orbit";
        break;
    case ToolMode::BeamsCursor:
        setCursor(Qt::ArrowCursor);
        cursorBanner_ = "Beams Cursor — Click/Drag to select members  |  Right-drag Orbit";
        break;
    case ToolMode::AddNodeCursor:
        setCursor(Qt::CrossCursor);
        cursorBanner_ = "Add Joint Cursor — Click grid to place joint (Esc to exit)";
        break;
    case ToolMode::AddBeamCursor:
        setCursor(Qt::CrossCursor);
        cursorBanner_ = "Add Beam Cursor — Click Node A, then Node B (Esc to exit)";
        break;
    case ToolMode::AssignNodeCursor:
        setCursor(Qt::PointingHandCursor);
        break;
    case ToolMode::AssignBeamCursor:
        setCursor(Qt::PointingHandCursor);
        break;
    case ToolMode::Orbit:
        setCursor(Qt::OpenHandCursor);
        cursorBanner_ = "Orbit Cursor — Left-drag to rotate  |  Middle-drag Pan";
        break;
    }
    rebuildScene();
}

void Viewport3D::setSelectedNode(int nodeId) {
    selectedNodes_.clear();
    selectedBeams_.clear();
    if (nodeId >= 0) selectedNodes_.insert(nodeId);
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::setSelectedBeam(int beamId) {
    selectedNodes_.clear();
    selectedBeams_.clear();
    if (beamId >= 0) selectedBeams_.insert(beamId);
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::selectAllNodes() {
    if (!model_) return;
    selectedNodes_.clear();
    for (const auto& n : model_->nodes) selectedNodes_.insert(n.id);
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::selectAllBeams() {
    if (!model_) return;
    selectedBeams_.clear();
    for (const auto& b : model_->beams) selectedBeams_.insert(b.id);
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::clearSelection() {
    selectedNodes_.clear();
    selectedBeams_.clear();
    beamDrawStartNode_ = -1;
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::selectBeamsParallelTo(char axis) {
    if (!model_) return;
    selectedBeams_.clear();
    for (const auto& b : model_->beams) {
        const Node* ni = model_->findNode(b.nodeI);
        const Node* nj = model_->findNode(b.nodeJ);
        if (!ni || !nj) continue;
        const Vec3 d = Vec3{nj->x - ni->x, nj->y - ni->y, nj->z - ni->z}.normalized();
        if (axis == 'X' && std::abs(d.x) > 0.95) selectedBeams_.insert(b.id);
        else if (axis == 'Y' && std::abs(d.y) > 0.95) selectedBeams_.insert(b.id);
        else if (axis == 'Z' && std::abs(d.z) > 0.95) selectedBeams_.insert(b.id);
    }
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::selectNodesByIds(const std::vector<int>& ids) {
    if (!model_) return;
    selectedNodes_.clear();
    for (int id : ids) {
        if (model_->findNode(id)) selectedNodes_.insert(id);
    }
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::selectBeamsByIds(const std::vector<int>& ids) {
    if (!model_) return;
    selectedBeams_.clear();
    for (int id : ids) {
        if (model_->findBeam(id)) selectedBeams_.insert(id);
    }
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::invertSelection() {
    if (!model_) return;
    if (toolMode_ == ToolMode::NodesCursor || (!selectedNodes_.empty() && selectedBeams_.empty())) {
        std::set<int> inv;
        for (const auto& n : model_->nodes) {
            if (!selectedNodes_.count(n.id)) inv.insert(n.id);
        }
        selectedNodes_ = std::move(inv);
    } else {
        std::set<int> inv;
        for (const auto& b : model_->beams) {
            if (!selectedBeams_.count(b.id)) inv.insert(b.id);
        }
        selectedBeams_ = std::move(inv);
    }
    emit selectionChanged();
    rebuildScene();
}

int Viewport3D::pickNodeAt(const QPoint& pos, float radiusPx) const {
    if (!model_) return -1;
    const QMatrix4x4 mvp = projMatrix() * viewMatrix();
    const QPointF p(pos);
    int best = -1;
    float bestDist = radiusPx * radiusPx;
    for (const auto& n : model_->nodes) {
        bool ok = false;
        const QPointF sp = projectPoint({static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)}, mvp, ok);
        if (!ok) continue;
        const QPointF d = p - sp;
        const float d2 = static_cast<float>(d.x() * d.x() + d.y() * d.y());
        if (d2 < bestDist) {
            bestDist = d2;
            best = n.id;
        }
    }
    return best;
}

int Viewport3D::pickBeamAt(const QPoint& pos, float radiusPx) const {
    if (!model_) return -1;
    const QMatrix4x4 mvp = projMatrix() * viewMatrix();
    const QPointF p(pos);
    int best = -1;
    float bestDist = radiusPx * radiusPx;
    for (const auto& b : model_->beams) {
        const Node* ni = model_->findNode(b.nodeI);
        const Node* nj = model_->findNode(b.nodeJ);
        if (!ni || !nj) continue;
        bool okA = false, okB = false;
        const QPointF sa = projectPoint({static_cast<float>(ni->x), static_cast<float>(ni->y), static_cast<float>(ni->z)}, mvp, okA);
        const QPointF sb = projectPoint({static_cast<float>(nj->x), static_cast<float>(nj->y), static_cast<float>(nj->z)}, mvp, okB);
        if (!okA && !okB) continue;
        const float d2 = pointToSegmentDistSq(p, sa, sb);
        if (d2 < bestDist) {
            bestDist = d2;
            best = b.id;
        }
    }
    return best;
}

bool Viewport3D::rayIntersectPlaneY(const QPoint& pos, float planeY, QVector3D& outHit) const {
    const QMatrix4x4 inv = (projMatrix() * viewMatrix()).inverted();
    const float ndcX = (2.0f * pos.x()) / std::max(1, width()) - 1.0f;
    const float ndcY = 1.0f - (2.0f * pos.y()) / std::max(1, height());
    const QVector4D pNear = inv * QVector4D(ndcX, ndcY, -1.0f, 1.0f);
    const QVector4D pFar  = inv * QVector4D(ndcX, ndcY,  1.0f, 1.0f);
    const QVector3D a = pNear.toVector3DAffine();
    const QVector3D b = pFar.toVector3DAffine();
    const QVector3D dir = b - a;
    if (std::abs(dir.y()) < 1e-6f) return false;
    const float t = (planeY - a.y()) / dir.y();
    if (t < 0.0f) return false;
    outHit = a + dir * t;
    return true;
}

void Viewport3D::pickAt(const QPoint& pos, bool additive) {
    if (!model_) return;

    if (toolMode_ == ToolMode::AssignNodeCursor) {
        const int nid = pickNodeAt(pos);
        if (nid >= 0) emit assignNodeClicked(nid);
        return;
    }
    if (toolMode_ == ToolMode::AssignBeamCursor) {
        const int bid = pickBeamAt(pos);
        if (bid >= 0) emit assignBeamClicked(bid);
        return;
    }
    if (toolMode_ == ToolMode::AddNodeCursor) {
        QVector3D hit;
        if (rayIntersectPlaneY(pos, activePlaneY_, hit)) {
            const double sx = std::round(hit.x() * 2.0) * 0.5;
            const double sz = std::round(hit.z() * 2.0) * 0.5;
            emit nodePlaced(sx, activePlaneY_, sz);
        }
        return;
    }
    if (toolMode_ == ToolMode::AddBeamCursor) {
        const int nid = pickNodeAt(pos, 16.0f);
        if (nid < 0) return;
        if (beamDrawStartNode_ < 0) {
            beamDrawStartNode_ = nid;
            rebuildScene();
        } else if (nid != beamDrawStartNode_) {
            const int nA = beamDrawStartNode_;
            beamDrawStartNode_ = nid; // chain ready or Esc to stop
            emit beamDrawn(nA, nid);
            rebuildScene();
        }
        return;
    }

    const bool canNode = (toolMode_ == ToolMode::GeometryCursor || toolMode_ == ToolMode::NodesCursor || toolMode_ == ToolMode::Orbit);
    const bool canBeam = (toolMode_ == ToolMode::GeometryCursor || toolMode_ == ToolMode::BeamsCursor || toolMode_ == ToolMode::Orbit);

    int nid = canNode ? pickNodeAt(pos) : -1;
    if (nid >= 0) {
        if (additive) {
            if (selectedNodes_.count(nid)) selectedNodes_.erase(nid);
            else selectedNodes_.insert(nid);
        } else {
            selectedNodes_.clear();
            selectedBeams_.clear();
            selectedNodes_.insert(nid);
        }
        emit nodeSelected(nid);
        emit selectionChanged();
        rebuildScene();
        return;
    }

    int bid = canBeam ? pickBeamAt(pos) : -1;
    if (bid >= 0) {
        if (additive) {
            if (selectedBeams_.count(bid)) selectedBeams_.erase(bid);
            else selectedBeams_.insert(bid);
        } else {
            selectedNodes_.clear();
            selectedBeams_.clear();
            selectedBeams_.insert(bid);
        }
        emit beamSelected(bid);
        emit selectionChanged();
        rebuildScene();
        return;
    }

    if (!additive) {
        clearSelection();
    }
}

void Viewport3D::boxSelect(const QRect& rect, bool additive) {
    if (!model_) return;
    const QRect nr = rect.normalized();
    const QMatrix4x4 mvp = projMatrix() * viewMatrix();

    if (!additive) {
        selectedNodes_.clear();
        selectedBeams_.clear();
    }
    const bool wantNodes = (toolMode_ == ToolMode::GeometryCursor || toolMode_ == ToolMode::NodesCursor);
    const bool wantBeams = (toolMode_ == ToolMode::GeometryCursor || toolMode_ == ToolMode::BeamsCursor);

    if (wantNodes) {
        for (const auto& n : model_->nodes) {
            bool ok = false;
            const QPointF sp = projectPoint({static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)}, mvp, ok);
            if (ok && nr.contains(sp.toPoint())) selectedNodes_.insert(n.id);
        }
    }
    if (wantBeams) {
        for (const auto& b : model_->beams) {
            const Node* ni = model_->findNode(b.nodeI);
            const Node* nj = model_->findNode(b.nodeJ);
            if (!ni || !nj) continue;
            bool okA = false, okB = false;
            const QPointF sa = projectPoint({static_cast<float>(ni->x), static_cast<float>(ni->y), static_cast<float>(ni->z)}, mvp, okA);
            const QPointF sb = projectPoint({static_cast<float>(nj->x), static_cast<float>(nj->y), static_cast<float>(nj->z)}, mvp, okB);
            if (okA && okB && (nr.contains(sa.toPoint()) && nr.contains(sb.toPoint()))) {
                selectedBeams_.insert(b.id);
            }
        }
    }
    emit selectionChanged();
    rebuildScene();
}

void Viewport3D::mousePressEvent(QMouseEvent* event) {
    lastPos_ = event->pos();
    pressPos_ = event->pos();
    pressButton_ = event->button();
    panning_ = false;
    orbiting_ = false;
    boxSelecting_ = false;
    dragging_ = true;

    if (event->button() == Qt::MiddleButton ||
        (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier)) ||
        (event->button() == Qt::RightButton && (event->modifiers() & Qt::ShiftModifier))) {
        panning_ = true;
    } else if (event->button() == Qt::RightButton) {
        orbiting_ = true;
    } else if (event->button() == Qt::LeftButton) {
        if (toolMode_ == ToolMode::Orbit) {
            orbiting_ = true;
            setCursor(Qt::ClosedHandCursor);
        } else if (toolMode_ == ToolMode::GeometryCursor ||
                   toolMode_ == ToolMode::NodesCursor ||
                   toolMode_ == ToolMode::BeamsCursor) {
            selectionRect_ = QRect(pressPos_, pressPos_);
        }
    }
}

void Viewport3D::mouseMoveEvent(QMouseEvent* event) {
    hoverPos_ = event->pos();

    if (!dragging_) {
        // Live hover highlight for Assign/Add/Nodes/Beams cursors
        int newHN = -1, newHB = -1;
        if (toolMode_ == ToolMode::AssignNodeCursor || toolMode_ == ToolMode::AddBeamCursor || toolMode_ == ToolMode::NodesCursor) {
            newHN = pickNodeAt(hoverPos_);
        } else if (toolMode_ == ToolMode::AssignBeamCursor || toolMode_ == ToolMode::BeamsCursor) {
            newHB = pickBeamAt(hoverPos_);
        }
        if (newHN != hoveredNodeId_ || newHB != hoveredBeamId_) {
            hoveredNodeId_ = newHN;
            hoveredBeamId_ = newHB;
            rebuildScene();
        } else if (toolMode_ == ToolMode::AddBeamCursor || toolMode_ == ToolMode::AddNodeCursor) {
            update();
        }
        return;
    }

    const QPoint delta = event->pos() - lastPos_;
    lastPos_ = event->pos();

    if (panning_) {
        const QMatrix4x4 v = viewMatrix();
        const QVector3D right(v(0, 0), v(0, 1), v(0, 2));
        const QVector3D up(v(1, 0), v(1, 1), v(1, 2));
        const float scale = distance_ * 0.0014f;
        target_ -= right * (delta.x() * scale);
        target_ += up * (delta.y() * scale);
        update();
    } else if (orbiting_) {
        yawDeg_ -= delta.x() * 0.45f;
        pitchDeg_ = std::clamp(pitchDeg_ + delta.y() * 0.45f, -89.0f, 89.0f);
        update();
    } else if (pressButton_ == Qt::LeftButton &&
               (toolMode_ == ToolMode::GeometryCursor ||
                toolMode_ == ToolMode::NodesCursor ||
                toolMode_ == ToolMode::BeamsCursor)) {
        if ((event->pos() - pressPos_).manhattanLength() > 5) {
            boxSelecting_ = true;
            selectionRect_ = QRect(pressPos_, event->pos());
            update();
        }
    }
}

void Viewport3D::mouseReleaseEvent(QMouseEvent* event) {
    const QPoint moved = event->pos() - pressPos_;
    const bool wasClick = (moved.manhattanLength() < 5);
    const bool additive = (event->modifiers() & Qt::ControlModifier) != 0;

    if (toolMode_ == ToolMode::Orbit && event->button() == Qt::LeftButton) {
        setCursor(Qt::OpenHandCursor);
    }

    if (boxSelecting_) {
        boxSelect(selectionRect_, additive);
        boxSelecting_ = false;
    } else if (wasClick && event->button() == Qt::LeftButton) {
        pickAt(event->pos(), additive);
    } else if (wasClick && event->button() == Qt::RightButton) {
        emit contextMenuRequested(event->globalPosition().toPoint());
    }

    dragging_ = false;
    panning_ = false;
    orbiting_ = false;
    pressButton_ = Qt::NoButton;
    update();
}

void Viewport3D::wheelEvent(QWheelEvent* event) {
    const float delta = event->angleDelta().y() / 120.0f;
    distance_ *= std::pow(0.88f, delta);
    distance_ = std::clamp(distance_, 1.0f, 250.0f);
    update();
}

// ---------------------------------------------------------------------------
// Geometry helpers
// ---------------------------------------------------------------------------
void Viewport3D::addLine(std::vector<Vertex>& out, const QVector3D& a, const QVector3D& b, const QVector4D& col) {
    out.push_back({a.x(), a.y(), a.z(), 0, 1, 0, col.x(), col.y(), col.z(), col.w()});
    out.push_back({b.x(), b.y(), b.z(), 0, 1, 0, col.x(), col.y(), col.z(), col.w()});
}

void Viewport3D::addTri(std::vector<Vertex>& out, const QVector3D& a, const QVector3D& b, const QVector3D& c,
                        const QVector3D& n, const QVector4D& col) {
    out.push_back({a.x(), a.y(), a.z(), n.x(), n.y(), n.z(), col.x(), col.y(), col.z(), col.w()});
    out.push_back({b.x(), b.y(), b.z(), n.x(), n.y(), n.z(), col.x(), col.y(), col.z(), col.w()});
    out.push_back({c.x(), c.y(), c.z(), n.x(), n.y(), n.z(), col.x(), col.y(), col.z(), col.w()});
}

void Viewport3D::addQuad(std::vector<Vertex>& out, const QVector3D& a, const QVector3D& b,
                         const QVector3D& c, const QVector3D& d, const QVector4D& col) {
    const QVector3D n = QVector3D::crossProduct(b - a, c - a).normalized();
    addTri(out, a, b, c, n, col);
    addTri(out, a, c, d, n, col);
}

void Viewport3D::addBox(std::vector<Vertex>& out, const QVector3D& center, const QVector3D& hx,
                        const QVector3D& hy, const QVector3D& hz, const QVector4D& col) {
    const QVector3D p000 = center - hx - hy - hz;
    const QVector3D p100 = center + hx - hy - hz;
    const QVector3D p110 = center + hx + hy - hz;
    const QVector3D p010 = center - hx + hy - hz;
    const QVector3D p001 = center - hx - hy + hz;
    const QVector3D p101 = center + hx - hy + hz;
    const QVector3D p111 = center + hx + hy + hz;
    const QVector3D p011 = center - hx + hy + hz;

    addQuad(out, p001, p101, p111, p011, col);
    addQuad(out, p100, p000, p010, p110, col);
    addQuad(out, p011, p111, p110, p010, col);
    addQuad(out, p000, p100, p101, p001, col);
    addQuad(out, p101, p100, p110, p111, col);
    addQuad(out, p000, p001, p011, p010, col);
}

void Viewport3D::addPrismMember(std::vector<Vertex>& out, const Vec3& pi, const Vec3& pj,
                                const Vec3& ex, const Vec3& ey, const Vec3& ez,
                                double yd, double zd, const QVector4D& col) {
    (void)ex;
    const QVector3D mid = toQ((pi + pj) * 0.5);
    const QVector3D hx = toQ((pj - pi) * 0.5);
    const QVector3D hy = toQ(ey * (0.5 * std::max(yd, 0.08)));
    const QVector3D hz = toQ(ez * (0.5 * std::max(zd, 0.08)));
    addBox(out, mid, hx, hy, hz, col);
}

void Viewport3D::addPyramid(std::vector<Vertex>& out, const QVector3D& apex, double halfBase, double height,
                            const QVector4D& col) {
    const float b = static_cast<float>(halfBase);
    const float h = static_cast<float>(height);
    const QVector3D p0 = apex + QVector3D(-b, -h, -b);
    const QVector3D p1 = apex + QVector3D(b, -h, -b);
    const QVector3D p2 = apex + QVector3D(b, -h, b);
    const QVector3D p3 = apex + QVector3D(-b, -h, b);
    auto tri = [&](const QVector3D& a, const QVector3D& bb, const QVector3D& c) {
        addTri(out, a, bb, c, QVector3D::crossProduct(bb - a, c - a).normalized(), col);
    };
    tri(apex, p0, p1);
    tri(apex, p1, p2);
    tri(apex, p2, p3);
    tri(apex, p3, p0);
    addQuad(out, p0, p3, p2, p1, col);
}

void Viewport3D::addArrow(std::vector<Vertex>& lines, std::vector<Vertex>& tris,
                          const QVector3D& tip, const QVector3D& dirFromTip, double length, const QVector4D& col) {
    const float L = static_cast<float>(length);
    const QVector3D d = dirFromTip.normalized();
    const QVector3D tail = tip + d * L;
    addLine(lines, tip, tail, col);

    QVector3D ref = (std::abs(d.y()) > 0.9f) ? QVector3D(1, 0, 0) : QVector3D(0, 1, 0);
    const QVector3D u = QVector3D::crossProduct(d, ref).normalized();
    const QVector3D v = QVector3D::crossProduct(d, u).normalized();
    const float h = L * 0.28f;
    const float r = L * 0.11f;
    const QVector3D base = tip + d * h;
    const QVector3D p0 = base + u * r;
    const QVector3D p1 = base + v * r;
    const QVector3D p2 = base - u * r;
    const QVector3D p3 = base - v * r;
    auto tri = [&](const QVector3D& a, const QVector3D& b, const QVector3D& c) {
        addTri(tris, a, b, c, QVector3D::crossProduct(b - a, c - a).normalized(), col);
    };
    tri(tip, p0, p1);
    tri(tip, p1, p2);
    tri(tip, p2, p3);
    tri(tip, p3, p0);
}

QVector4D Viewport3D::unityColor(double u) const {
    if (u < 0.5) return {0.14f, 0.58f, 0.28f, 1.0f};       // Safe green
    if (u < 0.85) return {0.20f, 0.45f, 0.82f, 1.0f};      // Moderate blue
    if (u <= 1.0) return {0.90f, 0.62f, 0.12f, 1.0f};      // Near limit amber
    return {0.86f, 0.16f, 0.16f, 1.0f};                    // Overstressed red
}

} // namespace stud
