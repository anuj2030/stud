#pragma once

#include "core/FoundationDesigner.hpp"
#include "core/StructuralModel.hpp"

#include <QMatrix4x4>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPoint>
#include <QVector3D>

#include <memory>
#include <set>
#include <vector>

namespace stud {

enum class ViewPreset {
    Isometric,
    Front,
    Back,
    Left,
    Right,
    Top,
    Bottom
};

enum class ToolMode {
    GeometryCursor,
    NodesCursor,
    BeamsCursor,
    AddNodeCursor,
    AddBeamCursor,
    AssignNodeCursor,
    AssignBeamCursor,
    Orbit
};

struct DisplayOptions {
    bool showGrid = true;
    bool showAxes = true;
    bool showNodeLabels = true;
    bool showBeamLabels = false;
    bool showPropertyLabels = true;
    bool showSupports = true;
    bool showLoads = true;
    bool extruded3D = true;
    bool showDeformed = false;
    bool showBMD = false;
    bool showSFD = false;
    bool showUnityColors = false;
    bool showFootings = false;
    double deformScale = 1.0;  // multiplier on auto-scale
    double diagramScale = 1.0; // multiplier on auto-scale
    int activeLoadCaseId = 1;
};

class Viewport3D : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT
public:
    explicit Viewport3D(QWidget* parent = nullptr);
    ~Viewport3D() override;

    void setModel(StructuralModel* model);
    void setFootings(const std::vector<FootingResult>& footings);
    void rebuildScene();

    DisplayOptions& options() { return opts_; }
    const DisplayOptions& options() const { return opts_; }
    ToolMode toolMode() const { return toolMode_; }
    void setToolMode(ToolMode mode);
    void setCursorBanner(const QString& text) { cursorBanner_ = text; update(); }
    void setViewPreset(ViewPreset preset);
    void zoomFit();

    int selectedNodeId() const { return selectedNodes_.empty() ? -1 : *selectedNodes_.begin(); }
    int selectedBeamId() const { return selectedBeams_.empty() ? -1 : *selectedBeams_.begin(); }
    const std::set<int>& selectedNodes() const { return selectedNodes_; }
    const std::set<int>& selectedBeams() const { return selectedBeams_; }
    void setSelectedNode(int nodeId);
    void setSelectedBeam(int beamId);
    void selectAllNodes();
    void selectAllBeams();
    void clearSelection();
    void selectBeamsParallelTo(char axis);
    void selectNodesByIds(const std::vector<int>& ids);
    void selectBeamsByIds(const std::vector<int>& ids);
    void invertSelection();

signals:
    void nodeSelected(int nodeId);
    void beamSelected(int beamId);
    void selectionChanged();
    void assignNodeClicked(int nodeId);
    void assignBeamClicked(int beamId);
    void beamDrawn(int nodeI, int nodeJ);
    void nodePlaced(double x, double y, double z);
    void contextMenuRequested(const QPoint& globalPos);
    void cursorWorldChanged(double x, double y, double z);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    struct Vertex {
        float px, py, pz;
        float nx, ny, nz;
        float r, g, b, a;
    };

    void uploadBuffer(QOpenGLBuffer& vbo, const std::vector<Vertex>& verts);
    void addLine(std::vector<Vertex>& out, const QVector3D& a, const QVector3D& b, const QVector4D& col);
    void addTri(std::vector<Vertex>& out, const QVector3D& a, const QVector3D& b, const QVector3D& c,
                const QVector3D& n, const QVector4D& col);
    void addQuad(std::vector<Vertex>& out, const QVector3D& a, const QVector3D& b,
                 const QVector3D& c, const QVector3D& d, const QVector4D& col);
    void addBox(std::vector<Vertex>& out, const QVector3D& center, const QVector3D& hx,
                const QVector3D& hy, const QVector3D& hz, const QVector4D& col);
    void addPrismMember(std::vector<Vertex>& out, const Vec3& pi, const Vec3& pj,
                        const Vec3& ex, const Vec3& ey, const Vec3& ez,
                        double yd, double zd, const QVector4D& col);
    void addPyramid(std::vector<Vertex>& out, const QVector3D& apex, double halfBase, double height,
                    const QVector4D& col);
    void addArrow(std::vector<Vertex>& lines, std::vector<Vertex>& tris,
                  const QVector3D& tip, const QVector3D& dirFromTip, double length, const QVector4D& col);

    QMatrix4x4 viewMatrix() const;
    QMatrix4x4 projMatrix() const;
    QPointF projectPoint(const QVector3D& p, const QMatrix4x4& mvp, bool& visible) const;
    void pickAt(const QPoint& pos, bool additive);
    int pickNodeAt(const QPoint& pos, float radiusPx = 14.0f) const;
    int pickBeamAt(const QPoint& pos, float radiusPx = 10.0f) const;
    void boxSelect(const QRect& rect, bool additive);
    bool rayIntersectPlaneY(const QPoint& pos, float planeY, QVector3D& outHit) const;
    void drawOverlay(QPainter& p);
    QVector4D unityColor(double u) const;

    StructuralModel* model_ = nullptr;
    std::vector<FootingResult> footings_;
    DisplayOptions opts_;
    ToolMode toolMode_ = ToolMode::GeometryCursor;
    QString cursorBanner_;

    std::set<int> selectedNodes_;
    std::set<int> selectedBeams_;

    // Interactive cursor state
    int hoveredNodeId_ = -1;
    int hoveredBeamId_ = -1;
    int beamDrawStartNode_ = -1;
    QPoint hoverPos_;
    bool boxSelecting_ = false;
    QRect selectionRect_;
    float activePlaneY_ = 0.0f;

    // Camera orbit parameters (Y-up right-handed)
    QVector3D target_{6.0f, 3.0f, 2.5f};
    float distance_ = 20.0f;
    float yawDeg_ = 38.0f;
    float pitchDeg_ = 24.0f;
    QPoint lastPos_;
    QPoint pressPos_;
    Qt::MouseButton pressButton_ = Qt::NoButton;
    bool dragging_ = false;
    bool panning_ = false;
    bool orbiting_ = false;

    // OpenGL resources
    std::unique_ptr<QOpenGLShaderProgram> shader_;
    QOpenGLVertexArrayObject vaoLines_;
    QOpenGLBuffer vboLines_{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject vaoTris_;
    QOpenGLBuffer vboTris_{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject vaoPoints_;
    QOpenGLBuffer vboPoints_{QOpenGLBuffer::VertexBuffer};

    std::vector<Vertex> lineVerts_;
    std::vector<Vertex> triVerts_;
    std::vector<Vertex> pointVerts_;
    bool glReady_ = false;
    bool sceneDirty_ = true;
    int mvpLoc_ = -1;
    int litLoc_ = -1;
    int lightDirLoc_ = -1;
    int pointSizeLoc_ = -1;
};

} // namespace stud
