#include "ui/MainWindow.hpp"

#include "core/Solver.hpp"
#include "core/StdParser.hpp"
#include "gl/Viewport3D.hpp"
#include "ui/Icons.hpp"
#include "ui/ModelDialogs.hpp"
#include "ui/StdEditorDialog.hpp"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QSplitter>

#include <algorithm>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTableWidget>
#include <QTextStream>
#include <QToolBar>
#include <QVBoxLayout>

namespace stud {

namespace {
QTableWidget* makeSpreadsheet(const QStringList& headers, QWidget* parent) {
    auto* t = new QTableWidget(0, headers.size(), parent);
    t->setHorizontalHeaderLabels(headers);
    t->setAlternatingRowColors(true);
    t->verticalHeader()->setDefaultSectionSize(21);
    t->verticalHeader()->setVisible(false);
    t->horizontalHeader()->setStretchLastSection(true);
    t->horizontalHeader()->setDefaultSectionSize(76);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    return t;
}

QTableWidgetItem* numItem(double v, int prec = 3, bool editable = false) {
    auto* it = new QTableWidgetItem(QString::number(v, 'f', prec));
    it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (!editable) it->setFlags(it->flags() & ~Qt::ItemIsEditable);
    return it;
}

QTableWidgetItem* intItem(int v, bool editable = false) {
    auto* it = new QTableWidgetItem(QString::number(v));
    it->setTextAlignment(Qt::AlignCenter);
    if (!editable) it->setFlags(it->flags() & ~Qt::ItemIsEditable);
    return it;
}

QTableWidgetItem* txtItem(const QString& s, bool editable = false) {
    auto* it = new QTableWidgetItem(s);
    if (!editable) it->setFlags(it->flags() & ~Qt::ItemIsEditable);
    return it;
}
} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("STUD.Pro V8i Open (SS5 Clone) — C++20 / Qt 6 / OpenGL ES 3.0");
    resize(1380, 860);

    model_.loadDefaultPortalFrame();

    setupMenus();
    setupToolbars();
    setupCentralLayout();
    setupOutputDock();

    statusLeft_ = new QLabel(this);
    statusRight_ = new QLabel(this);
    statusBar()->addWidget(statusLeft_, 1);
    statusBar()->addPermanentWidget(statusRight_);

    viewport_->setModel(&model_);
    refreshLoadCaseCombo();
    refreshAllTables();
    switchToPage(PageNodes);

    appendLog(QString("Loaded default model: %1 (%2 joints, %3 members)")
                  .arg(QString::fromStdString(model_.job.jobName))
                  .arg(model_.nodes.size())
                  .arg(model_.beams.size()));
    appendLog(QString("Active Solver Backend: %1").arg(QString::fromStdString(StructuralSolver::activeBackendName())));
    appendLog("Ready. Left-click/drag to select, Right-drag to orbit, Middle-drag to pan. Press F5 to analyze.");
    updateStatusBar();

    auto* delSc = new QShortcut(QKeySequence(Qt::Key_Delete), this);
    connect(delSc, &QShortcut::activated, this, &MainWindow::actionDeleteSelected);
    auto* escSc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escSc, &QShortcut::activated, this, [this]() {
        pendingAssign_ = AssignKind::None;
        setCursorTool(ToolMode::GeometryCursor);
        appendLog("Returned to Geometry Cursor.");
    });
}

void MainWindow::setupMenus() {
    auto* mFile = menuBar()->addMenu("&File");
    mFile->addAction(icons::makeIcon("new"), "&New Default Frame", QKeySequence::New, this, &MainWindow::actionNew);
    mFile->addAction(icons::makeIcon("open"), "&Open .STD File...", QKeySequence::Open, this, &MainWindow::actionOpenStd);
    mFile->addAction(icons::makeIcon("save"), "&Save .STD File...", QKeySequence::Save, this, &MainWindow::actionSaveStd);
    mFile->addSeparator();
    mFile->addAction(icons::makeIcon("std"), "&Edit Input Command File (.STD)...", QKeySequence("Ctrl+E"), this, &MainWindow::actionOpenStdEditor);
    mFile->addSeparator();
    mFile->addAction("E&xit", QKeySequence::Quit, this, &QWidget::close);

    auto* mEdit = menuBar()->addMenu("&Edit");
    actUndo_ = mEdit->addAction(icons::makeIcon("undo"), "&Undo", QKeySequence::Undo, this, &MainWindow::actionUndo);
    actRedo_ = mEdit->addAction(icons::makeIcon("redo"), "&Redo", QKeySequence::Redo, this, &MainWindow::actionRedo);
    actUndo_->setEnabled(false);
    actRedo_->setEnabled(false);
    mEdit->addSeparator();
    mEdit->addAction(icons::makeIcon("trash"), "&Delete Selected", QKeySequence::Delete, this, &MainWindow::actionDeleteSelected);

    auto* mView = menuBar()->addMenu("&View");
    mView->addAction(icons::makeIcon("iso"), "Isometric View", this, [this]() { viewport_->setViewPreset(ViewPreset::Isometric); });
    mView->addAction(icons::makeIcon("front"), "Front View (+Z)", this, [this]() { viewport_->setViewPreset(ViewPreset::Front); });
    mView->addAction("Back View (-Z)", this, [this]() { viewport_->setViewPreset(ViewPreset::Back); });
    mView->addAction(icons::makeIcon("side"), "Right View (+X)", this, [this]() { viewport_->setViewPreset(ViewPreset::Right); });
    mView->addAction("Left View (-X)", this, [this]() { viewport_->setViewPreset(ViewPreset::Left); });
    mView->addAction(icons::makeIcon("top"), "Top Plan (+Y)", this, [this]() { viewport_->setViewPreset(ViewPreset::Top); });
    mView->addSeparator();
    mView->addAction(icons::makeIcon("fit"), "Zoom Fit", QKeySequence("Ctrl+F"), this, [this]() { viewport_->zoomFit(); });
    mView->addAction("Scale Factors...", this, &MainWindow::actionScaleFactors);

    auto* mSelect = menuBar()->addMenu("&Select");
    mSelect->addAction(icons::makeIcon("node"), "Nodes Cursor", this, [this]() { setCursorTool(ToolMode::NodesCursor); });
    mSelect->addAction(icons::makeIcon("beam"), "Beams Cursor", this, [this]() { setCursorTool(ToolMode::BeamsCursor); });
    mSelect->addAction(icons::makeIcon("geom"), "Geometry Cursor", this, [this]() { setCursorTool(ToolMode::GeometryCursor); });
    mSelect->addAction(icons::makeIcon("orbit"), "Orbit Cursor", this, [this]() { setCursorTool(ToolMode::Orbit); });
    mSelect->addSeparator();
    auto* mPar = mSelect->addMenu("Beams Parallel To");
    mPar->addAction("X", this, [this]() { viewport_->selectBeamsParallelTo('X'); });
    mPar->addAction("Y", this, [this]() { viewport_->selectBeamsParallelTo('Y'); });
    mPar->addAction("Z", this, [this]() { viewport_->selectBeamsParallelTo('Z'); });
    auto* mAll = mSelect->addMenu("By All");
    mAll->addAction("Nodes", this, [this]() { viewport_->selectAllNodes(); });
    mAll->addAction("Beams", this, [this]() { viewport_->selectAllBeams(); });
    mSelect->addAction("By List...", this, &MainWindow::actionSelectByList);
    mSelect->addSeparator();
    mSelect->addAction("Invert Selection", this, [this]() { viewport_->invertSelection(); });
    mSelect->addAction("Clear Selection", this, [this]() { viewport_->clearSelection(); });

    auto* mGeom = menuBar()->addMenu("&Geometry");
    mGeom->addAction(icons::makeIcon("node"), "Add Joint (Click Grid)", this, [this]() { setCursorTool(ToolMode::AddNodeCursor); });
    mGeom->addAction(icons::makeIcon("beam"), "Add Member (Click 2 Joints)", this, [this]() { setCursorTool(ToolMode::AddBeamCursor); });
    mGeom->addSeparator();
    mGeom->addAction(icons::makeIcon("trash"), "Delete Selected (Del)", this, &MainWindow::actionDeleteSelected);

    auto* mCmd = menuBar()->addMenu("&Commands");
    mCmd->addAction("Member Property...", this, &MainWindow::actionAddProperty);
    mCmd->addAction(icons::makeIcon("support"), "Supports...", this, &MainWindow::actionAddSupport);
    mCmd->addAction(icons::makeIcon("loads"), "Loading...", this, &MainWindow::actionAddLoad);

    auto* mAnalyze = menuBar()->addMenu("&Analyze");
    mAnalyze->addAction(icons::makeIcon("run"), "&Run Analysis", QKeySequence("F5"), this, &MainWindow::actionRunAnalysis);

    auto* mMode = menuBar()->addMenu("&Mode");
    mMode->addAction("Modeling", this, [this]() { setMode(AppMode::Modeling); });
    mMode->addAction("Postprocessing", this, [this]() { setMode(AppMode::Postprocessing); });

    auto* mHelp = menuBar()->addMenu("&Help");
    mHelp->addAction("&About STUD.V8i Open", this, [this]() {
        QMessageBox::about(
            this,
            "About STUD.V8i Open",
            "<h3>STUD.Pro V8i SS5 Clone</h3>"
            "<p><b>Stack:</b> C++20 • Qt 6 Widgets • QOpenGLWidget (OpenGL ES 3.0) • Wayland native</p>"
            "<p><b>Solver Backend:</b> " + QString::fromStdString(StructuralSolver::activeBackendName()) + "</p>"
            "<p><b>Controls:</b> Left/Right-drag Orbit • Middle/Shift-drag Pan • Wheel Zoom • Click Node/Beam to Pick</p>");
    });
}

void MainWindow::setupToolbars() {
    auto* tbStd = addToolBar("Standard");
    tbStd->setIconSize(QSize(20, 20));
    tbStd->addAction(icons::makeIcon("new"), "New", this, &MainWindow::actionNew);
    tbStd->addAction(icons::makeIcon("open"), "Open .STD", this, &MainWindow::actionOpenStd);
    tbStd->addAction(icons::makeIcon("save"), "Save .STD", this, &MainWindow::actionSaveStd);
    tbStd->addSeparator();
    tbStd->addAction(actUndo_);
    tbStd->addAction(actRedo_);
    tbStd->addSeparator();
    tbStd->addAction(icons::makeIcon("std"), "Command File (.STD)", this, &MainWindow::actionOpenStdEditor);
    tbStd->addAction(icons::makeIcon("run"), "Run Analysis (F5)", this, &MainWindow::actionRunAnalysis);
    tbStd->addSeparator();
    tbStd->addWidget(new QLabel("  Load Case: ", this));
    loadCaseCombo_ = new QComboBox(this);
    loadCaseCombo_->setMinimumWidth(190);
    connect(loadCaseCombo_, &QComboBox::currentIndexChanged, this, [this]() {
        if (!loadCaseCombo_ || loadCaseCombo_->currentIndex() < 0) return;
        viewport_->options().activeLoadCaseId = loadCaseCombo_->currentData().toInt();
        viewport_->rebuildScene();
        if (mode_ == AppMode::Postprocessing) {
            if (!fdnSummary_.footings.empty() || currentPage_ == PageFoundation) {
                runFoundationDesign(false);
            }
            refreshAllTables();
        }
    });
    tbStd->addWidget(loadCaseCombo_);

    // View Toolbar (classic V8i row of view cube & result overlays)
    auto* tbView = addToolBar("View");
    tbView->setIconSize(QSize(20, 20));
    tbView->addAction(icons::makeIcon("iso"), "Isometric", this, [this]() { viewport_->setViewPreset(ViewPreset::Isometric); });
    tbView->addAction(icons::makeIcon("front"), "Front (+Z)", this, [this]() { viewport_->setViewPreset(ViewPreset::Front); });
    tbView->addAction(icons::makeIcon("side"), "Right (+X)", this, [this]() { viewport_->setViewPreset(ViewPreset::Right); });
    tbView->addAction(icons::makeIcon("top"), "Top (+Y)", this, [this]() { viewport_->setViewPreset(ViewPreset::Top); });
    tbView->addAction(icons::makeIcon("fit"), "Zoom Fit", this, [this]() { viewport_->zoomFit(); });
    tbView->addSeparator();

    actSolid_ = tbView->addAction(icons::makeIcon("solid"), "3D Rendered Sections");
    actSolid_->setCheckable(true); actSolid_->setChecked(true);
    connect(actSolid_, &QAction::toggled, this, [this](bool on) { viewport_->options().extruded3D = on; viewport_->rebuildScene(); });

    actNodeLbl_ = tbView->addAction(icons::makeIcon("labels"), "Joint Numbers");
    actNodeLbl_->setCheckable(true); actNodeLbl_->setChecked(true);
    connect(actNodeLbl_, &QAction::toggled, this, [this](bool on) { viewport_->options().showNodeLabels = on; viewport_->update(); });

    actBeamLbl_ = tbView->addAction(icons::makeIcon("beam"), "Member Numbers");
    actBeamLbl_->setCheckable(true); actBeamLbl_->setChecked(false);
    connect(actBeamLbl_, &QAction::toggled, this, [this](bool on) { viewport_->options().showBeamLabels = on; viewport_->update(); });

    actPropLbl_ = tbView->addAction(icons::makeIcon("ref"), "Property Ref Labels (R1, R2...)");
    actPropLbl_->setCheckable(true); actPropLbl_->setChecked(true);
    connect(actPropLbl_, &QAction::toggled, this, [this](bool on) { viewport_->options().showPropertyLabels = on; viewport_->update(); });

    actSupports_ = tbView->addAction(icons::makeIcon("support"), "Toggle Supports");
    actSupports_->setCheckable(true); actSupports_->setChecked(true);
    connect(actSupports_, &QAction::toggled, this, [this](bool on) { viewport_->options().showSupports = on; viewport_->rebuildScene(); });

    actLoads_ = tbView->addAction(icons::makeIcon("loads"), "Toggle Loads");
    actLoads_->setCheckable(true); actLoads_->setChecked(true);
    connect(actLoads_, &QAction::toggled, this, [this](bool on) { viewport_->options().showLoads = on; viewport_->rebuildScene(); });

    tbView->addSeparator();
    actDeformed_ = tbView->addAction(icons::makeIcon("deform"), "Deflection");
    actDeformed_->setCheckable(true);
    connect(actDeformed_, &QAction::toggled, this, [this](bool on) { viewport_->options().showDeformed = on; viewport_->rebuildScene(); });

    actBMD_ = tbView->addAction(icons::makeIcon("bmd"), "Bending Moment (Mz)");
    actBMD_->setCheckable(true);
    connect(actBMD_, &QAction::toggled, this, [this](bool on) { viewport_->options().showBMD = on; viewport_->rebuildScene(); });

    actSFD_ = tbView->addAction(icons::makeIcon("sfd"), "Shear Force (Fy)");
    actSFD_->setCheckable(true);
    connect(actSFD_, &QAction::toggled, this, [this](bool on) { viewport_->options().showSFD = on; viewport_->rebuildScene(); });

    actUnity_ = tbView->addAction(icons::makeIcon("unity"), "Unity Check Colors");
    actUnity_->setCheckable(true);
    connect(actUnity_, &QAction::toggled, this, [this](bool on) { viewport_->options().showUnityColors = on; viewport_->rebuildScene(); });

    actFootings_ = tbView->addAction(icons::makeIcon("footing"), "3D Isolated Footings");
    actFootings_->setCheckable(true);
    connect(actFootings_, &QAction::toggled, this, [this](bool on) {
        viewport_->options().showFootings = on;
        if (on && model_.results.valid && fdnSummary_.footings.empty()) {
            runFoundationDesign(true);
        }
        viewport_->rebuildScene();
    });

    // Left Cursor Toolbar (classic V8i mouse cursors)
    auto* tbCursor = new QToolBar("Cursor", this);
    tbCursor->setIconSize(QSize(20, 20));
    addToolBar(Qt::LeftToolBarArea, tbCursor);
    auto* cGroup = new QActionGroup(this);
    auto makeCursorAct = [&](const char* icon, const QString& tip, ToolMode m, bool checked = false) -> QAction* {
        QAction* a = tbCursor->addAction(icons::makeIcon(icon), tip);
        a->setCheckable(true);
        a->setChecked(checked);
        cGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, m]() {
            pendingAssign_ = AssignKind::None;
            setCursorTool(m);
        });
        return a;
    };
    actCurGeom_    = makeCursorAct("geom",  "Geometry Cursor (Nodes & Beams — drag box to select)", ToolMode::GeometryCursor, true);
    actCurNodes_   = makeCursorAct("node",  "Nodes Cursor (select joints only)", ToolMode::NodesCursor);
    actCurBeams_   = makeCursorAct("beam",  "Beams Cursor (select members only)", ToolMode::BeamsCursor);
    actCurOrbit_   = makeCursorAct("orbit", "Orbit Cursor (left-drag rotates camera)", ToolMode::Orbit);
    tbCursor->addSeparator();
    actCurAddNode_ = makeCursorAct("node",  "Add Joint Cursor (click grid to place joint)", ToolMode::AddNodeCursor);
    actCurAddBeam_ = makeCursorAct("beam",  "Add Beam Cursor (click Node A then Node B)", ToolMode::AddBeamCursor);
    tbCursor->addAction(icons::makeIcon("trash"), "Delete Selected (Del)", this, &MainWindow::actionDeleteSelected);
    tbCursor->addSeparator();
    tbCursor->addAction(icons::makeIcon("support"), "Assign Support", this, &MainWindow::actionAddSupport);
    tbCursor->addAction(icons::makeIcon("loads"), "Add Load", this, &MainWindow::actionAddLoad);
}

void MainWindow::setupCentralLayout() {
    auto* splitter = new QSplitter(Qt::Horizontal, this);

    // 1. Left Page Control Rail
    auto* rail = new QWidget(splitter);
    rail->setObjectName("pageRail");
    rail->setMinimumWidth(148);
    rail->setMaximumWidth(178);
    setupPageRail(rail);

    // 2. Center 3D OpenGL Viewport
    viewport_ = new Viewport3D(splitter);
    connect(viewport_, &Viewport3D::nodeSelected, this, [this](int nid) {
        statusRight_->setText(QString("Selected Joint: %1").arg(nid));
        if (currentPage_ == PageNodes) {
            for (int r = 0; r < nodesTable_->rowCount(); ++r) {
                if (nodesTable_->item(r, 0)->text().toInt() == nid) {
                    nodesTable_->selectRow(r);
                    nodesTable_->scrollToItem(nodesTable_->item(r, 0));
                    break;
                }
            }
        }
    });
    connect(viewport_, &Viewport3D::beamSelected, this, [this](int bid) {
        statusRight_->setText(QString("Selected Member: %1").arg(bid));
        if (currentPage_ == PageBeams) {
            for (int r = 0; r < beamsTable_->rowCount(); ++r) {
                if (beamsTable_->item(r, 0)->text().toInt() == bid) {
                    beamsTable_->selectRow(r);
                    beamsTable_->scrollToItem(beamsTable_->item(r, 0));
                    break;
                }
            }
        }
    });

    connect(viewport_, &Viewport3D::selectionChanged, this, [this]() {
        const auto& sn = viewport_->selectedNodes();
        const auto& sb = viewport_->selectedBeams();
        if (sn.empty() && sb.empty()) {
            statusRight_->setText("Selected: none");
        } else {
            statusRight_->setText(QString("Selected: %1 joint(s), %2 member(s)").arg(sn.size()).arg(sb.size()));
        }
    });
    connect(viewport_, &Viewport3D::assignBeamClicked, this, [this](int bid) {
        if (pendingAssign_ == AssignKind::Property) {
            assignPropertyToBeams(pendingPropId_, {bid});
        } else if (pendingAssign_ == AssignKind::MemberUDL) {
            if (LoadCase* lc = model_.findLoadCase(pendingLoadCaseId_)) {
                pushUndoSnapshot();
                lc->memberLoads.push_back({bid, pendingUDL_, pendingUDLDir_});
                model_.results.valid = false;
                refreshLoadTable();
                viewport_->rebuildScene();
                appendLog(QString("Assigned UDL %1 %2 kN/m to Member %3 (LC %4).")
                              .arg(QString::fromStdString(memberLoadDirToString(pendingUDLDir_)))
                              .arg(pendingUDL_, 0, 'f', 1).arg(bid).arg(lc->id));
            }
        }
    });
    connect(viewport_, &Viewport3D::assignNodeClicked, this, [this](int nid) {
        if (pendingAssign_ == AssignKind::Support) {
            Support s = pendingSupport_;
            s.nodeId = nid;
            assignSupportToNodes(s, {nid});
        }
    });
    connect(viewport_, &Viewport3D::beamDrawn, this, [this](int nI, int nJ) {
        pushUndoSnapshot();
        const int id = model_.nextBeamId();
        const int propId = model_.properties.empty() ? 1 : model_.properties.front().id;
        const std::string mat = model_.materials.empty() ? "CONCRETE" : model_.materials.front().name;
        model_.beams.push_back({id, nI, nJ, propId, mat, 0.0});
        model_.results.valid = false;
        refreshAllTables();
        viewport_->rebuildScene();
        appendLog(QString("Drew Member %1 (%2 → %3).").arg(id).arg(nI).arg(nJ));
    });
    connect(viewport_, &Viewport3D::nodePlaced, this, [this](double x, double y, double z) {
        pushUndoSnapshot();
        const int id = model_.nextNodeId();
        model_.nodes.push_back({id, x, y, z});
        model_.results.valid = false;
        refreshAllTables();
        viewport_->rebuildScene();
        appendLog(QString("Placed Joint %1 at (%2, %3, %4).").arg(id).arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2));
    });
    connect(viewport_, &Viewport3D::contextMenuRequested, this, &MainWindow::showViewportContextMenu);

    // 3. Right Data Area (Spreadsheet Tables)
    auto* dataArea = new QWidget(splitter);
    dataArea->setMinimumWidth(330);
    setupDataArea(dataArea);

    splitter->addWidget(rail);
    splitter->addWidget(viewport_);
    splitter->addWidget(dataArea);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 5);
    splitter->setStretchFactor(2, 2);
    splitter->setSizes({156, 780, 400});

    setCentralWidget(splitter);
}

void MainWindow::setupPageRail(QWidget* rail) {
    auto* lay = new QVBoxLayout(rail);
    lay->setContentsMargins(4, 6, 4, 6);
    lay->setSpacing(4);

    auto* modeRow = new QHBoxLayout();
    auto* btnMod = new QPushButton("Modeling", rail);
    auto* btnPost = new QPushButton("Post", rail);
    btnMod->setCheckable(true); btnMod->setChecked(true);
    btnPost->setCheckable(true);
    auto* modeGrp = new QButtonGroup(rail);
    modeGrp->addButton(btnMod);
    modeGrp->addButton(btnPost);
    connect(btnMod, &QPushButton::clicked, this, [this]() { setMode(AppMode::Modeling); });
    connect(btnPost, &QPushButton::clicked, this, [this]() { setMode(AppMode::Postprocessing); });
    modeRow->addWidget(btnMod);
    modeRow->addWidget(btnPost);
    lay->addLayout(modeRow);

    pageBtnGroup_ = new QButtonGroup(rail);
    pageBtnGroup_->setExclusive(true);

    auto addHeader = [&](QWidget* parent, const QString& text) {
        auto* b = new QPushButton(text, parent);
        b->setProperty("class", "pageMainBtn");
        b->setEnabled(false);
        return b;
    };
    auto addSub = [&](QWidget* parent, const QString& text, PageId pid) {
        auto* b = new QPushButton(text, parent);
        b->setProperty("class", "pageSubBtn");
        b->setCheckable(true);
        pageBtnGroup_->addButton(b, pid);
        pageButtons_[pid] = b;
        connect(b, &QPushButton::clicked, this, [this, pid]() { switchToPage(pid); });
        return b;
    };

    // Modeling Pages
    modelingRailBox_ = new QWidget(rail);
    auto* mLay = new QVBoxLayout(modelingRailBox_);
    mLay->setContentsMargins(0, 4, 0, 0);
    mLay->setSpacing(2);
    mLay->addWidget(addHeader(modelingRailBox_, "Setup"));
    mLay->addWidget(addSub(modelingRailBox_, "Job Info", PageJob));
    mLay->addWidget(addHeader(modelingRailBox_, "Geometry"));
    mLay->addWidget(addSub(modelingRailBox_, "Nodes", PageNodes));
    mLay->addWidget(addSub(modelingRailBox_, "Beams", PageBeams));
    mLay->addWidget(addHeader(modelingRailBox_, "General"));
    mLay->addWidget(addSub(modelingRailBox_, "Property", PageProperty));
    mLay->addWidget(addSub(modelingRailBox_, "Support", PageSupport));
    mLay->addWidget(addSub(modelingRailBox_, "Material", PageMaterial));
    mLay->addWidget(addSub(modelingRailBox_, "Load & Definition", PageLoads));
    mLay->addWidget(addHeader(modelingRailBox_, "Analysis/Print"));
    mLay->addWidget(addSub(modelingRailBox_, "Analysis Commands", PageAnalysis));
    mLay->addStretch();
    lay->addWidget(modelingRailBox_);

    // Postprocessing Pages
    postRailBox_ = new QWidget(rail);
    auto* pLay = new QVBoxLayout(postRailBox_);
    pLay->setContentsMargins(0, 4, 0, 0);
    pLay->setSpacing(2);
    pLay->addWidget(addHeader(postRailBox_, "Node"));
    pLay->addWidget(addSub(postRailBox_, "Displacement", PageDisplacements));
    pLay->addWidget(addSub(postRailBox_, "Reactions", PageReactions));
    pLay->addWidget(addHeader(postRailBox_, "Beam"));
    pLay->addWidget(addSub(postRailBox_, "Forces", PageBeamForces));
    pLay->addWidget(addSub(postRailBox_, "Unity Check", PageUnityCheck));
    pLay->addWidget(addHeader(postRailBox_, "Foundation"));
    pLay->addWidget(addSub(postRailBox_, "Isolated Footings", PageFoundation));
    pLay->addStretch();
    postRailBox_->hide();
    lay->addWidget(postRailBox_);

    lay->addStretch();

    auto* stdBtn = new QPushButton("Command File (.STD)", rail);
    stdBtn->setIcon(icons::makeIcon("std"));
    connect(stdBtn, &QPushButton::clicked, this, &MainWindow::actionOpenStdEditor);
    lay->addWidget(stdBtn);
}

void MainWindow::setupDataArea(QWidget* container) {
    auto* lay = new QVBoxLayout(container);
    lay->setContentsMargins(2, 2, 2, 2);
    lay->setSpacing(3);

    auto* hdr = new QLabel("<b>Data Area</b>", container);
    hdr->setStyleSheet("background:#d8dfeb; border:1px solid #aeb8c9; padding:3px 6px; color:#1f2f48;");
    lay->addWidget(hdr);

    dataStack_ = new QStackedWidget(container);
    lay->addWidget(dataStack_, 1);

    // 0: Job Info
    jobTable_ = makeSpreadsheet({"Parameter", "Value"}, dataStack_);
    dataStack_->addWidget(jobTable_);

    // 1: Nodes (editable X/Y/Z)
    auto* nodesPage = new QWidget(dataStack_);
    auto* nLay = new QVBoxLayout(nodesPage);
    nLay->setContentsMargins(0, 0, 0, 0);
    nodesTable_ = makeSpreadsheet({"Node", "X (m)", "Y (m)", "Z (m)"}, nodesPage);
    nLay->addWidget(nodesTable_, 1);
    auto* addNodeBtn = new QPushButton("+ Add Joint", nodesPage);
    connect(addNodeBtn, &QPushButton::clicked, this, &MainWindow::actionAddNode);
    nLay->addWidget(addNodeBtn);
    connect(nodesTable_, &QTableWidget::cellChanged, this, [this](int r, int c) {
        if (updatingTables_ || c < 1) return;
        const int id = nodesTable_->item(r, 0)->text().toInt();
        if (Node* n = model_.findNode(id)) {
            bool ok = false;
            const double val = nodesTable_->item(r, c)->text().toDouble(&ok);
            if (!ok) return;
            pushUndoSnapshot();
            if (c == 1) n->x = val;
            else if (c == 2) n->y = val;
            else if (c == 3) n->z = val;
            model_.results.valid = false;
            viewport_->rebuildScene();
        }
    });
    connect(nodesTable_, &QTableWidget::itemSelectionChanged, this, [this]() {
        if (updatingTables_) return;
        const auto row = nodesTable_->currentRow();
        if (row >= 0 && nodesTable_->item(row, 0)) {
            viewport_->setSelectedNode(nodesTable_->item(row, 0)->text().toInt());
        }
    });
    dataStack_->addWidget(nodesPage);

    // 2: Beams
    auto* beamsPage = new QWidget(dataStack_);
    auto* bLay = new QVBoxLayout(beamsPage);
    bLay->setContentsMargins(0, 0, 0, 0);
    beamsTable_ = makeSpreadsheet({"Beam", "Node A", "Node B", "Prop", "Mat", "L (m)"}, beamsPage);
    bLay->addWidget(beamsTable_, 1);
    auto* addBeamBtn = new QPushButton("+ Add Member", beamsPage);
    connect(addBeamBtn, &QPushButton::clicked, this, &MainWindow::actionAddBeam);
    bLay->addWidget(addBeamBtn);
    connect(beamsTable_, &QTableWidget::itemSelectionChanged, this, [this]() {
        if (updatingTables_) return;
        const auto row = beamsTable_->currentRow();
        if (row >= 0 && beamsTable_->item(row, 0)) {
            viewport_->setSelectedBeam(beamsTable_->item(row, 0)->text().toInt());
        }
    });
    dataStack_->addWidget(beamsPage);

    // 3: Properties (with classic V8i Assignment Method box!)
    auto* propsPage = new QWidget(dataStack_);
    auto* pLay = new QVBoxLayout(propsPage);
    pLay->setContentsMargins(0, 0, 0, 0);
    pLay->setSpacing(4);
    propsTable_ = makeSpreadsheet({"Ref", "Section Name", "Ax (m²)", "Iz (m⁴)", "Iy (m⁴)"}, propsPage);
    pLay->addWidget(propsTable_, 1);

    auto* pAssignBox = new QGroupBox("Assignment Method", propsPage);
    auto* paLay = new QVBoxLayout(pAssignBox);
    paLay->setContentsMargins(6, 4, 6, 4);
    paLay->setSpacing(2);
    propAssignSel_    = new QRadioButton("Assign To Selected Beams", pAssignBox);
    propAssignCursor_ = new QRadioButton("Use Cursor To Assign", pAssignBox);
    propAssignView_   = new QRadioButton("Assign To View", pAssignBox);
    propAssignCursor_->setChecked(true);
    paLay->addWidget(propAssignSel_);
    paLay->addWidget(propAssignCursor_);
    paLay->addWidget(propAssignView_);
    pLay->addWidget(pAssignBox);

    auto* pBtnRow = new QHBoxLayout();
    auto* addPropBtn = new QPushButton("+ Define...", propsPage);
    auto* assignPropBtn = new QPushButton("Assign", propsPage);
    assignPropBtn->setIcon(icons::makeIcon("assign"));
    connect(addPropBtn, &QPushButton::clicked, this, &MainWindow::actionAddProperty);
    connect(assignPropBtn, &QPushButton::clicked, this, [this]() {
        const int row = propsTable_->currentRow();
        if (row < 0 || !propsTable_->item(row, 0)) {
            QMessageBox::information(this, "Assign Property", "Select a section row (R1, R2, ...) first.");
            return;
        }
        const int propId = propsTable_->item(row, 0)->text().toInt();
        if (propAssignCursor_->isChecked()) {
            enterAssignBeamProperty(propId);
        } else if (propAssignView_->isChecked()) {
            std::vector<int> allIds;
            for (const auto& b : model_.beams) allIds.push_back(b.id);
            assignPropertyToBeams(propId, allIds);
        } else {
            const auto& sb = viewport_->selectedBeams();
            if (sb.empty()) {
                QMessageBox::information(this, "Assign Property", "Select one or more beams in the 3D view first.");
                return;
            }
            assignPropertyToBeams(propId, std::vector<int>(sb.begin(), sb.end()));
        }
    });
    pBtnRow->addWidget(addPropBtn);
    pBtnRow->addWidget(assignPropBtn);
    pLay->addLayout(pBtnRow);
    dataStack_->addWidget(propsPage);

    // 4: Supports (with classic V8i Assignment Method box!)
    auto* supPage = new QWidget(dataStack_);
    auto* sLay = new QVBoxLayout(supPage);
    sLay->setContentsMargins(0, 0, 0, 0);
    sLay->setSpacing(4);
    supportsTable_ = makeSpreadsheet({"Node", "Type", "FX", "FY", "FZ", "MX", "MY", "MZ"}, supPage);
    sLay->addWidget(supportsTable_, 1);

    auto* sAssignBox = new QGroupBox("Quick Assign Support", supPage);
    auto* saLay = new QVBoxLayout(sAssignBox);
    saLay->setContentsMargins(6, 4, 6, 4);
    saLay->setSpacing(2);
    supTypeCombo_ = new QComboBox(sAssignBox);
    supTypeCombo_->addItems({"FIXED", "PINNED", "ROLLER Y"});
    supAssignSel_    = new QRadioButton("Assign To Selected Nodes", sAssignBox);
    supAssignCursor_ = new QRadioButton("Use Cursor To Assign", sAssignBox);
    supAssignCursor_->setChecked(true);
    saLay->addWidget(supTypeCombo_);
    saLay->addWidget(supAssignSel_);
    saLay->addWidget(supAssignCursor_);
    sLay->addWidget(sAssignBox);

    auto* sBtnRow = new QHBoxLayout();
    auto* addSupBtn = new QPushButton("+ Dialog...", supPage);
    auto* assignSupBtn = new QPushButton("Assign", supPage);
    assignSupBtn->setIcon(icons::makeIcon("assign"));
    connect(addSupBtn, &QPushButton::clicked, this, &MainWindow::actionAddSupport);
    connect(assignSupBtn, &QPushButton::clicked, this, [this]() {
        const int idx = supTypeCombo_->currentIndex();
        Support sup = (idx == 0) ? Support::makeFixed(0)
                    : (idx == 1) ? Support::makePinned(0)
                                 : Support::makeRollerY(0);
        if (supAssignCursor_->isChecked()) {
            enterAssignNodeSupport(sup);
        } else {
            const auto& sn = viewport_->selectedNodes();
            if (sn.empty()) {
                QMessageBox::information(this, "Assign Support", "Select one or more joints in the 3D view first.");
                return;
            }
            assignSupportToNodes(sup, std::vector<int>(sn.begin(), sn.end()));
        }
    });
    sBtnRow->addWidget(addSupBtn);
    sBtnRow->addWidget(assignSupBtn);
    sLay->addLayout(sBtnRow);
    dataStack_->addWidget(supPage);

    // 5: Materials
    materialsTable_ = makeSpreadsheet({"Material", "E (kN/m²)", "Poisson", "Density (kN/m³)"}, dataStack_);
    dataStack_->addWidget(materialsTable_);

    // 6: Loads (with cursor-to-assign UDL!)
    auto* loadPage = new QWidget(dataStack_);
    auto* lLay = new QVBoxLayout(loadPage);
    lLay->setContentsMargins(0, 0, 0, 0);
    lLay->setSpacing(4);
    loadsTable_ = makeSpreadsheet({"Case", "Kind", "Target", "Detail"}, loadPage);
    lLay->addWidget(loadsTable_, 1);

    auto* lAssignBox = new QGroupBox("Quick Assign Member UDL (Active Load Case)", loadPage);
    auto* laLay = new QHBoxLayout(lAssignBox);
    laLay->setContentsMargins(6, 4, 6, 4);
    loadDirCombo_ = new QComboBox(lAssignBox);
    loadDirCombo_->addItems({"GY", "GX", "GZ", "Y", "X", "Z"});
    loadUdlSpin_ = new QDoubleSpinBox(lAssignBox);
    loadUdlSpin_->setRange(-5000.0, 5000.0);
    loadUdlSpin_->setValue(-12.0);
    loadUdlSpin_->setSuffix(" kN/m");
    laLay->addWidget(loadDirCombo_);
    laLay->addWidget(loadUdlSpin_, 1);
    lLay->addWidget(lAssignBox);

    auto* lBtnRow = new QHBoxLayout();
    auto* addLoadBtn = new QPushButton("+ Add Load Item...", loadPage);
    auto* cursorLoadBtn = new QPushButton("Use Cursor To Assign", loadPage);
    cursorLoadBtn->setIcon(icons::makeIcon("assign"));
    connect(addLoadBtn, &QPushButton::clicked, this, &MainWindow::actionAddLoad);
    connect(cursorLoadBtn, &QPushButton::clicked, this, [this]() {
        const int lcId = viewport_->options().activeLoadCaseId;
        const LoadCase* lc = model_.findLoadCase(lcId);
        if (!lc || lc->isCombination) {
            QMessageBox::information(this, "Assign Load", "Select a primary (non-combination) Load Case in the top toolbar first.");
            return;
        }
        enterAssignBeamUDL(lcId, loadUdlSpin_->value(), stringToMemberLoadDir(loadDirCombo_->currentText().toStdString()));
    });
    lBtnRow->addWidget(addLoadBtn);
    lBtnRow->addWidget(cursorLoadBtn);
    lLay->addLayout(lBtnRow);
    dataStack_->addWidget(loadPage);

    // 7: Analysis
    auto* anPage = new QWidget(dataStack_);
    auto* aLay = new QVBoxLayout(anPage);
    aLay->setContentsMargins(0, 0, 0, 0);
    analysisInfo_ = new QPlainTextEdit(anPage);
    analysisInfo_->setPlainText(
        "Active Solver Backend:\n  " + QString::fromStdString(StructuralSolver::activeBackendName()) +
        "\n\nAnalysis Command:\n  " + QString::fromStdString(model_.analysisCommand) +
        "\n\nClick 'Run Analysis (F5)' to assemble the global 3D frame stiffness matrix, "
        "factorize once across all primary load cases, compute combinations, and verify static equilibrium.");
    analysisInfo_->setReadOnly(true);
    aLay->addWidget(analysisInfo_, 1);
    auto* runBtn = new QPushButton("Run Analysis (F5)", anPage);
    runBtn->setIcon(icons::makeIcon("run"));
    connect(runBtn, &QPushButton::clicked, this, &MainWindow::actionRunAnalysis);
    aLay->addWidget(runBtn);
    dataStack_->addWidget(anPage);

    // Postprocessing tables (8..11)
    dispTable_ = makeSpreadsheet({"Node", "X (mm)", "Y (mm)", "Z (mm)", "Rx (mrad)", "Ry (mrad)", "Rz (mrad)"}, dataStack_);
    dataStack_->addWidget(dispTable_);

    reactTable_ = makeSpreadsheet({"Node", "FX (kN)", "FY (kN)", "FZ (kN)", "MX (kNm)", "MY (kNm)", "MZ (kNm)"}, dataStack_);
    dataStack_->addWidget(reactTable_);

    beamForcesTable_ = makeSpreadsheet({"Beam", "Node", "FX (kN)", "FY (kN)", "FZ (kN)", "MX (kNm)", "MY (kNm)", "MZ (kNm)"}, dataStack_);
    dataStack_->addWidget(beamForcesTable_);

    unityTable_ = makeSpreadsheet({"Beam", "Section", "Max |N| (kN)", "Max |Mz| (kNm)", "Ratio", "Status"}, dataStack_);
    dataStack_->addWidget(unityTable_);

    // 12: Foundation (Isolated Footing Design)
    auto* fdnPage = new QWidget(dataStack_);
    auto* fLay = new QVBoxLayout(fdnPage);
    fLay->setContentsMargins(0, 0, 0, 0);
    fLay->setSpacing(4);

    auto* pBox = new QGroupBox("Isolated Footing Design Parameters", fdnPage);
    auto* grid = new QGridLayout(pBox);
    grid->setContentsMargins(6, 6, 6, 6);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(3);

    fdnCodeCombo_ = new QComboBox(pBox);
    fdnCodeCombo_->addItems({"IS 456:2000", "ACI 318-19"});

    auto makeSpin = [&](double lo, double hi, double val, double step, int dec, const QString& suf) {
        auto* s = new QDoubleSpinBox(pBox);
        s->setRange(lo, hi); s->setSingleStep(step); s->setDecimals(dec);
        s->setValue(val); s->setSuffix(suf);
        return s;
    };
    fdnSbcSpin_  = makeSpin(20, 2000, fdnParams_.sbcKpa, 10, 0, " kPa");
    fdnFckSpin_  = makeSpin(15, 80, fdnParams_.fckMpa, 5, 0, " MPa");
    fdnFySpin_   = makeSpin(250, 600, fdnParams_.fyMpa, 10, 0, " MPa");
    fdnDfSpin_   = makeSpin(0.5, 5.0, fdnParams_.foundingDepthM, 0.1, 2, " m");
    fdnMinDSpin_ = makeSpin(0.25, 1.5, fdnParams_.minDepthM, 0.05, 2, " m");
    fdnBarSpin_  = makeSpin(8, 32, fdnParams_.barDiaMm, 2, 0, " mm");
    fdnLfSpin_   = makeSpin(1.0, 2.0, fdnParams_.loadFactor, 0.1, 2, "x");

    grid->addWidget(new QLabel("Code:", pBox), 0, 0);        grid->addWidget(fdnCodeCombo_, 0, 1);
    grid->addWidget(new QLabel("SBC:", pBox), 0, 2);         grid->addWidget(fdnSbcSpin_, 0, 3);
    grid->addWidget(new QLabel("fck/f'c:", pBox), 1, 0);     grid->addWidget(fdnFckSpin_, 1, 1);
    grid->addWidget(new QLabel("fy:", pBox), 1, 2);          grid->addWidget(fdnFySpin_, 1, 3);
    grid->addWidget(new QLabel("Depth Df:", pBox), 2, 0);    grid->addWidget(fdnDfSpin_, 2, 1);
    grid->addWidget(new QLabel("Min D:", pBox), 2, 2);       grid->addWidget(fdnMinDSpin_, 2, 3);
    grid->addWidget(new QLabel("Bar Ø:", pBox), 3, 0);       grid->addWidget(fdnBarSpin_, 3, 1);
    grid->addWidget(new QLabel("Load Fac:", pBox), 3, 2);    grid->addWidget(fdnLfSpin_, 3, 3);
    fLay->addWidget(pBox);

    auto* fdnBtn = new QPushButton("Design Isolated Footings", fdnPage);
    fdnBtn->setIcon(icons::makeIcon("footing"));
    connect(fdnBtn, &QPushButton::clicked, this, [this]() {
        runFoundationDesign(true);
        if (actFootings_) actFootings_->setChecked(true);
    });
    fLay->addWidget(fdnBtn);

    fdnTable_ = makeSpreadsheet(
        {"Node", "L×B×D (m)", "P (kN)", "qMax (kPa)", "1-Way", "Punch", "Rebar X", "Rebar Z", "Vol (m³)", "Status"},
        fdnPage);
    fdnTable_->horizontalHeader()->setDefaultSectionSize(68);
    connect(fdnTable_, &QTableWidget::itemSelectionChanged, this, [this]() {
        const int row = fdnTable_->currentRow();
        if (row >= 0 && fdnTable_->item(row, 0)) {
            viewport_->setSelectedNode(fdnTable_->item(row, 0)->text().toInt());
        }
    });
    fLay->addWidget(fdnTable_, 1);

    fdnSummaryLbl_ = new QLabel("Click 'Design Isolated Footings' to size column bases from solved reactions.", fdnPage);
    fdnSummaryLbl_->setStyleSheet("color:#1f3454; font-weight:600; padding:2px 4px;");
    fLay->addWidget(fdnSummaryLbl_);

    dataStack_->addWidget(fdnPage);
}

void MainWindow::setupOutputDock() {
    auto* dock = new QDockWidget("Output Console", this);
    dock->setAllowedAreas(Qt::BottomDockWidgetArea | Qt::TopDockWidgetArea);
    outputConsole_ = new QPlainTextEdit(dock);
    outputConsole_->setReadOnly(true);
    QFont mono("Monospace", 9);
    mono.setStyleHint(QFont::TypeWriter);
    outputConsole_->setFont(mono);
    outputConsole_->setMaximumBlockCount(1000);
    outputConsole_->setMinimumHeight(110);
    dock->setWidget(outputConsole_);
    addDockWidget(Qt::BottomDockWidgetArea, dock);
}

void MainWindow::setMode(AppMode mode) {
    mode_ = mode;
    if (mode_ == AppMode::Modeling) {
        modelingRailBox_->show();
        postRailBox_->hide();
        switchToPage(PageNodes);
    } else {
        if (!model_.results.valid) {
            QMessageBox::information(this, "Postprocessing", "Run analysis first (F5) to view results.");
            mode_ = AppMode::Modeling;
            return;
        }
        modelingRailBox_->hide();
        postRailBox_->show();
        switchToPage(PageDisplacements);
    }
    updateStatusBar();
}

void MainWindow::switchToPage(PageId page) {
    currentPage_ = page;
    dataStack_->setCurrentIndex(static_cast<int>(page));
    if (auto* btn = pageButtons_.value(page, nullptr)) {
        btn->setChecked(true);
    }
    if (page == PageFoundation && model_.results.valid) {
        if (fdnSummary_.footings.empty() || fdnSummary_.loadCaseId != viewport_->options().activeLoadCaseId) {
            runFoundationDesign(true);
        }
        if (actFootings_ && !actFootings_->isChecked()) actFootings_->setChecked(true);
    }
    refreshAllTables();
}

void MainWindow::refreshLoadCaseCombo() {
    if (!loadCaseCombo_) return;
    const int prevId = loadCaseCombo_->currentData().toInt();
    loadCaseCombo_->blockSignals(true);
    loadCaseCombo_->clear();
    int idxToSelect = 0;
    for (const auto& lc : model_.loadCases) {
        if (lc.id == prevId) idxToSelect = loadCaseCombo_->count();
        loadCaseCombo_->addItem(QString("LC %1: %2").arg(lc.id).arg(QString::fromStdString(lc.title)), lc.id);
    }
    if (loadCaseCombo_->count() > 0) {
        loadCaseCombo_->setCurrentIndex(idxToSelect);
        viewport_->options().activeLoadCaseId = loadCaseCombo_->currentData().toInt();
    }
    loadCaseCombo_->blockSignals(false);
}

void MainWindow::refreshAllTables() {
    updatingTables_ = true;

    // Job info
    jobTable_->setRowCount(0);
    auto addJobRow = [&](const QString& k, const QString& v) {
        const int r = jobTable_->rowCount();
        jobTable_->insertRow(r);
        jobTable_->setItem(r, 0, txtItem(k));
        jobTable_->setItem(r, 1, txtItem(v));
    };
    addJobRow("Structure Type", QString::fromStdString(model_.job.structureType));
    addJobRow("Job Name", QString::fromStdString(model_.job.jobName));
    addJobRow("Units", QString::fromStdString(model_.job.lengthUnit + " / " + model_.job.forceUnit));
    addJobRow("Date", QString::fromStdString(model_.job.date));
    addJobRow("Joints", QString::number(model_.nodes.size()));
    addJobRow("Members", QString::number(model_.beams.size()));
    addJobRow("Solver Backend", QString::fromStdString(StructuralSolver::activeBackendName()));

    refreshNodeTable();
    refreshBeamTable();
    refreshPropertyTable();
    refreshSupportTable();
    refreshMaterialTable();
    refreshLoadTable();
    refreshDisplacementTable();
    refreshReactionTable();
    refreshBeamForcesTable();
    refreshUnityTable();
    refreshFoundationTable();

    updatingTables_ = false;
    updateStatusBar();
}

void MainWindow::refreshNodeTable() {
    nodesTable_->setRowCount(static_cast<int>(model_.nodes.size()));
    for (int r = 0; r < static_cast<int>(model_.nodes.size()); ++r) {
        const auto& n = model_.nodes[r];
        nodesTable_->setItem(r, 0, intItem(n.id));
        nodesTable_->setItem(r, 1, numItem(n.x, 3, true));
        nodesTable_->setItem(r, 2, numItem(n.y, 3, true));
        nodesTable_->setItem(r, 3, numItem(n.z, 3, true));
    }
}

void MainWindow::refreshBeamTable() {
    beamsTable_->setRowCount(static_cast<int>(model_.beams.size()));
    for (int r = 0; r < static_cast<int>(model_.beams.size()); ++r) {
        const auto& b = model_.beams[r];
        beamsTable_->setItem(r, 0, intItem(b.id));
        beamsTable_->setItem(r, 1, intItem(b.nodeI));
        beamsTable_->setItem(r, 2, intItem(b.nodeJ));
        beamsTable_->setItem(r, 3, intItem(b.propertyId));
        beamsTable_->setItem(r, 4, txtItem(QString::fromStdString(b.materialName)));
        beamsTable_->setItem(r, 5, numItem(model_.beamLength(b), 3));
    }
}

void MainWindow::refreshPropertyTable() {
    propsTable_->setRowCount(static_cast<int>(model_.properties.size()));
    for (int r = 0; r < static_cast<int>(model_.properties.size()); ++r) {
        const auto& p = model_.properties[r];
        propsTable_->setItem(r, 0, intItem(p.id));
        propsTable_->setItem(r, 1, txtItem(QString::fromStdString(p.name)));
        propsTable_->setItem(r, 2, numItem(p.ax, 4));
        propsTable_->setItem(r, 3, txtItem(QString::number(p.iz, 'e', 3)));
        propsTable_->setItem(r, 4, txtItem(QString::number(p.iy, 'e', 3)));
    }
}

void MainWindow::refreshSupportTable() {
    supportsTable_->setRowCount(static_cast<int>(model_.supports.size()));
    for (int r = 0; r < static_cast<int>(model_.supports.size()); ++r) {
        const auto& s = model_.supports[r];
        supportsTable_->setItem(r, 0, intItem(s.nodeId));
        supportsTable_->setItem(r, 1, txtItem(QString::fromStdString(s.typeLabel())));
        for (int d = 0; d < 6; ++d) {
            supportsTable_->setItem(r, 2 + d, txtItem(s.fixed[d] ? "Fixed" : "Free"));
        }
    }
}

void MainWindow::refreshMaterialTable() {
    materialsTable_->setRowCount(static_cast<int>(model_.materials.size()));
    for (int r = 0; r < static_cast<int>(model_.materials.size()); ++r) {
        const auto& m = model_.materials[r];
        materialsTable_->setItem(r, 0, txtItem(QString::fromStdString(m.name)));
        materialsTable_->setItem(r, 1, txtItem(QString::number(m.E, 'e', 3)));
        materialsTable_->setItem(r, 2, numItem(m.poisson, 3));
        materialsTable_->setItem(r, 3, numItem(m.density, 2));
    }
}

void MainWindow::refreshLoadTable() {
    loadsTable_->setRowCount(0);
    auto addRow = [&](int cid, const QString& kind, const QString& tgt, const QString& det) {
        const int r = loadsTable_->rowCount();
        loadsTable_->insertRow(r);
        loadsTable_->setItem(r, 0, intItem(cid));
        loadsTable_->setItem(r, 1, txtItem(kind));
        loadsTable_->setItem(r, 2, txtItem(tgt));
        loadsTable_->setItem(r, 3, txtItem(det));
    };
    for (const auto& lc : model_.loadCases) {
        if (lc.isCombination) {
            QString d;
            for (const auto& [bid, f] : lc.combFactors) {
                d += QString("%1×LC%2 ").arg(f, 0, 'f', 2).arg(bid);
            }
            addRow(lc.id, "COMB", QString::fromStdString(lc.title), d.trimmed());
            continue;
        }
        if (lc.selfWeight.enabled) {
            addRow(lc.id, "SELFWT", "ALL",
                   QString("%1 %2").arg(QString::fromStdString(memberLoadDirToString(lc.selfWeight.dir)))
                                   .arg(lc.selfWeight.factor, 0, 'f', 2));
        }
        for (const auto& nl : lc.nodalLoads) {
            addRow(lc.id, "JOINT", QString("J%1").arg(nl.nodeId),
                   QString("FX=%1 FY=%2 FZ=%3").arg(nl.fx, 0, 'f', 1).arg(nl.fy, 0, 'f', 1).arg(nl.fz, 0, 'f', 1));
        }
        for (const auto& ml : lc.memberLoads) {
            addRow(lc.id, "UNI", QString("B%1").arg(ml.beamId),
                   QString("%1 %2 kN/m").arg(QString::fromStdString(memberLoadDirToString(ml.dir)))
                                       .arg(ml.w, 0, 'f', 2));
        }
    }
}

void MainWindow::refreshDisplacementTable() {
    dispTable_->setRowCount(0);
    if (!model_.results.valid) return;
    auto it = model_.results.caseResults.find(viewport_->options().activeLoadCaseId);
    if (it == model_.results.caseResults.end()) return;
    const auto& lcr = it->second;
    dispTable_->setRowCount(static_cast<int>(lcr.displacements.size()));
    int r = 0;
    for (const auto& [nid, u] : lcr.displacements) {
        dispTable_->setItem(r, 0, intItem(nid));
        dispTable_->setItem(r, 1, numItem(u[0] * 1000.0, 3));
        dispTable_->setItem(r, 2, numItem(u[1] * 1000.0, 3));
        dispTable_->setItem(r, 3, numItem(u[2] * 1000.0, 3));
        dispTable_->setItem(r, 4, numItem(u[3] * 1000.0, 3));
        dispTable_->setItem(r, 5, numItem(u[4] * 1000.0, 3));
        dispTable_->setItem(r, 6, numItem(u[5] * 1000.0, 3));
        ++r;
    }
}

void MainWindow::refreshReactionTable() {
    reactTable_->setRowCount(0);
    if (!model_.results.valid) return;
    auto it = model_.results.caseResults.find(viewport_->options().activeLoadCaseId);
    if (it == model_.results.caseResults.end()) return;
    const auto& lcr = it->second;
    reactTable_->setRowCount(static_cast<int>(lcr.reactions.size()));
    int r = 0;
    for (const auto& [nid, rx] : lcr.reactions) {
        reactTable_->setItem(r, 0, intItem(nid));
        for (int d = 0; d < 6; ++d) reactTable_->setItem(r, 1 + d, numItem(rx[d], 2));
        ++r;
    }
}

void MainWindow::refreshBeamForcesTable() {
    beamForcesTable_->setRowCount(0);
    if (!model_.results.valid) return;
    auto it = model_.results.caseResults.find(viewport_->options().activeLoadCaseId);
    if (it == model_.results.caseResults.end()) return;
    const auto& lcr = it->second;
    beamForcesTable_->setRowCount(static_cast<int>(lcr.beamResults.size() * 2));
    int r = 0;
    for (const auto& [bid, br] : lcr.beamResults) {
        const Beam* b = model_.findBeam(bid);
        const int ni = b ? b->nodeI : 0;
        const int nj = b ? b->nodeJ : 0;
        beamForcesTable_->setItem(r, 0, intItem(bid));
        beamForcesTable_->setItem(r, 1, intItem(ni));
        for (int d = 0; d < 6; ++d) beamForcesTable_->setItem(r, 2 + d, numItem(br.forces.start[d], 2));
        ++r;
        beamForcesTable_->setItem(r, 0, intItem(bid));
        beamForcesTable_->setItem(r, 1, intItem(nj));
        for (int d = 0; d < 6; ++d) beamForcesTable_->setItem(r, 2 + d, numItem(br.forces.end[d], 2));
        ++r;
    }
}

void MainWindow::refreshUnityTable() {
    unityTable_->setRowCount(0);
    if (!model_.results.valid) return;
    auto it = model_.results.caseResults.find(viewport_->options().activeLoadCaseId);
    if (it == model_.results.caseResults.end()) return;
    const auto& lcr = it->second;
    unityTable_->setRowCount(static_cast<int>(lcr.beamResults.size()));
    int r = 0;
    for (const auto& [bid, br] : lcr.beamResults) {
        const Beam* b = model_.findBeam(bid);
        const SectionProperty* prop = b ? model_.findProperty(b->propertyId) : nullptr;
        unityTable_->setItem(r, 0, intItem(bid));
        unityTable_->setItem(r, 1, txtItem(prop ? QString::fromStdString(prop->name) : "-"));
        unityTable_->setItem(r, 2, numItem(br.maxAbsAxial, 2));
        unityTable_->setItem(r, 3, numItem(br.maxAbsMomentZ, 2));
        unityTable_->setItem(r, 4, numItem(br.unityCheck, 3));
        auto* status = txtItem(br.unityCheck <= 1.0 ? "PASS" : "FAIL");
        status->setForeground(br.unityCheck <= 1.0 ? QColor(22, 128, 48) : QColor(196, 24, 24));
        status->setTextAlignment(Qt::AlignCenter);
        unityTable_->setItem(r, 5, status);
        ++r;
    }
}

void MainWindow::runFoundationDesign(bool logOutput) {
    if (!model_.results.valid) {
        QMessageBox::information(this, "Foundation Design", "Run structural analysis first (F5) to get support reactions.");
        return;
    }
    fdnParams_.code = (fdnCodeCombo_->currentIndex() == 0) ? FoundationCode::IS456 : FoundationCode::ACI318;
    fdnParams_.sbcKpa = fdnSbcSpin_->value();
    fdnParams_.fckMpa = fdnFckSpin_->value();
    fdnParams_.fyMpa = fdnFySpin_->value();
    fdnParams_.foundingDepthM = fdnDfSpin_->value();
    fdnParams_.minDepthM = fdnMinDSpin_->value();
    fdnParams_.barDiaMm = fdnBarSpin_->value();
    fdnParams_.loadFactor = fdnLfSpin_->value();

    fdnSummary_ = FoundationDesigner::designAll(model_, viewport_->options().activeLoadCaseId, fdnParams_);
    viewport_->setFootings(fdnSummary_.footings);
    refreshFoundationTable();
    if (logOutput) {
        appendLog(QString::fromStdString(fdnSummary_.log));
    }
}

void MainWindow::refreshFoundationTable() {
    if (!fdnTable_ || !fdnSummaryLbl_) return;
    fdnTable_->setRowCount(static_cast<int>(fdnSummary_.footings.size()));
    for (int r = 0; r < static_cast<int>(fdnSummary_.footings.size()); ++r) {
        const auto& f = fdnSummary_.footings[r];
        fdnTable_->setItem(r, 0, intItem(f.nodeId));
        fdnTable_->setItem(r, 1, txtItem(QString("%1×%2×%3")
                                             .arg(f.lengthX, 0, 'f', 2)
                                             .arg(f.widthZ, 0, 'f', 2)
                                             .arg(f.depth, 0, 'f', 2)));
        fdnTable_->setItem(r, 2, numItem(f.axialP, 1));
        fdnTable_->setItem(r, 3, numItem(f.qMax, 1));
        fdnTable_->setItem(r, 4, numItem(f.oneWayRatio, 2));
        fdnTable_->setItem(r, 5, numItem(f.punchRatio, 2));
        fdnTable_->setItem(r, 6, txtItem(QString::fromStdString(f.rebarX)));
        fdnTable_->setItem(r, 7, txtItem(QString::fromStdString(f.rebarZ)));
        fdnTable_->setItem(r, 8, numItem(f.concreteVol, 2));
        auto* st = txtItem(QString::fromStdString(f.status));
        if (f.status == "PASS") st->setForeground(QColor(22, 128, 48));
        else st->setForeground(QColor(196, 24, 24));
        st->setTextAlignment(Qt::AlignCenter);
        fdnTable_->setItem(r, 9, st);
    }
    if (fdnSummary_.footings.empty()) {
        fdnSummaryLbl_->setText("Click 'Design Isolated Footings' to size column bases from solved reactions.");
    } else {
        fdnSummaryLbl_->setText(
            QString("%1 | LC %2 | %3 PASS, %4 FAIL | Total Concrete: %5 m³")
                .arg(QString::fromStdString(FoundationDesigner::codeName(fdnSummary_.code)))
                .arg(fdnSummary_.loadCaseId)
                .arg(fdnSummary_.passCount)
                .arg(fdnSummary_.failCount)
                .arg(fdnSummary_.totalConcreteVol, 0, 'f', 2));
    }
}

void MainWindow::updateStatusBar() {
    statusLeft_->setText(
        QString("Mode: %1  |  Joints: %2  |  Members: %3  |  Supports: %4  |  Backend: %5  |  %6")
            .arg(mode_ == AppMode::Modeling ? "Modeling" : "Postprocessing")
            .arg(model_.nodes.size())
            .arg(model_.beams.size())
            .arg(model_.supports.size())
            .arg(QString::fromStdString(StructuralSolver::activeBackendName()))
            .arg(model_.results.valid ? "Analysis: UP TO DATE" : "Analysis: NOT RUN"));
}

void MainWindow::appendLog(const QString& text) {
    outputConsole_->appendPlainText(text);
}

void MainWindow::actionNew() {
    model_.loadDefaultPortalFrame();
    clearUndoHistory();
    fdnSummary_ = FoundationDesignSummary{};
    if (actFootings_) actFootings_->setChecked(false);
    currentFilePath_.clear();
    actDeformed_->setChecked(false);
    actBMD_->setChecked(false);
    actSFD_->setChecked(false);
    actUnity_->setChecked(false);
    viewport_->setModel(&model_);
    refreshLoadCaseCombo();
    setMode(AppMode::Modeling);
    appendLog("Reset to default 2-bay 2-story portal space frame.");
}

void MainWindow::actionOpenStd() {
    const QString path = QFileDialog::getOpenFileName(this, "Open STUD Input File", "", "STUD Files (*.std *.STD);;All Files (*)");
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Open Failed", "Could not open file: " + path);
        return;
    }
    const QString content = QString::fromUtf8(f.readAll());
    StructuralModel parsed;
    const auto res = StdParser::parseFromText(content.toStdString(), parsed);
    if (!res.ok) {
        QString msg;
        for (const auto& e : res.errors) msg += QString::fromStdString(e) + "\n";
        QMessageBox::warning(this, "STD Parse Error", msg);
        return;
    }
    model_ = std::move(parsed);
    clearUndoHistory();
    fdnSummary_ = FoundationDesignSummary{};
    if (actFootings_) actFootings_->setChecked(false);
    currentFilePath_ = path;
    viewport_->setModel(&model_);
    refreshLoadCaseCombo();
    setMode(AppMode::Modeling);
    appendLog("Opened " + path);
    for (const auto& w : res.warnings) appendLog("Warning: " + QString::fromStdString(w));
}

void MainWindow::actionSaveStd() {
    QString path = currentFilePath_;
    if (path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, "Save STUD Input File", "model.std", "STUD Files (*.std *.STD);;All Files (*)");
    }
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Save Failed", "Could not write file: " + path);
        return;
    }
    QTextStream out(&f);
    out << QString::fromStdString(StdParser::toStdText(model_));
    currentFilePath_ = path;
    appendLog("Saved " + path);
}

void MainWindow::actionOpenStdEditor() {
    const QString text = QString::fromStdString(StdParser::toStdText(model_));
    StdEditorDialog dlg(text, this);
    connect(&dlg, &StdEditorDialog::applyRequested, this, [this](const QString& newStd) {
        StructuralModel parsed = model_;
        const auto res = StdParser::parseFromText(newStd.toStdString(), parsed);
        if (!res.ok) {
            QString msg;
            for (const auto& e : res.errors) msg += QString::fromStdString(e) + "\n";
            QMessageBox::warning(this, "STD Parse Error", msg);
            return;
        }
        pushUndoSnapshot();
        model_ = std::move(parsed);
        viewport_->setModel(&model_);
        refreshLoadCaseCombo();
        refreshAllTables();
        appendLog("Synced .STD command file changes into 3D model.");
        for (const auto& w : res.warnings) appendLog("Warning: " + QString::fromStdString(w));
    });
    dlg.exec();
}

void MainWindow::actionRunAnalysis() {
    std::string err;
    if (!StructuralSolver::solve(model_, err)) {
        appendLog("ERROR: " + QString::fromStdString(err));
        QMessageBox::critical(this, "Analysis Error", QString::fromStdString(err));
        return;
    }
    appendLog(QString::fromStdString(model_.results.log));
    actDeformed_->setChecked(true);
    fdnSummary_ = FoundationDesignSummary{};
    viewport_->setFootings({});
    setMode(AppMode::Postprocessing);
    viewport_->rebuildScene();
    refreshAllTables();
}

void MainWindow::actionAddNode() {
    pushUndoSnapshot();
    const int id = model_.nextNodeId();
    model_.nodes.push_back({id, 0.0, 0.0, 0.0});
    model_.results.valid = false;
    refreshAllTables();
    viewport_->rebuildScene();
    appendLog(QString("Added Joint %1 at (0, 0, 0). Edit coordinates in Nodes table.").arg(id));
}

void MainWindow::actionAddBeam() {
    if (model_.nodes.size() < 2) return;
    pushUndoSnapshot();
    const int id = model_.nextBeamId();
    const int propId = model_.properties.empty() ? 1 : model_.properties.front().id;
    const std::string mat = model_.materials.empty() ? "CONCRETE" : model_.materials.front().name;
    model_.beams.push_back({id, model_.nodes[0].id, model_.nodes[1].id, propId, mat, 0.0});
    model_.results.valid = false;
    refreshAllTables();
    viewport_->rebuildScene();
    appendLog(QString("Added Member %1 (%2 → %3).").arg(id).arg(model_.nodes[0].id).arg(model_.nodes[1].id));
}

void MainWindow::actionAddProperty() {
    AddPropertyDialog dlg(model_.nextPropertyId(), this);
    if (dlg.exec() == QDialog::Accepted) {
        pushUndoSnapshot();
        const auto p = dlg.property();
        model_.properties.push_back(p);
        refreshAllTables();
        appendLog(QString("Added Section Property %1: %2").arg(p.id).arg(QString::fromStdString(p.name)));
    }
}

void MainWindow::actionAddSupport() {
    AddSupportDialog dlg(model_, this);
    if (dlg.exec() == QDialog::Accepted) {
        pushUndoSnapshot();
        const auto s = dlg.support();
        if (Support* existing = model_.findSupport(s.nodeId)) *existing = s;
        else model_.supports.push_back(s);
        model_.results.valid = false;
        refreshAllTables();
        viewport_->rebuildScene();
        appendLog(QString("Assigned %1 support to Joint %2.").arg(QString::fromStdString(s.typeLabel())).arg(s.nodeId));
    }
}

void MainWindow::actionAddLoad() {
    AddLoadDialog dlg(model_, viewport_->options().activeLoadCaseId, this);
    if (dlg.exec() == QDialog::Accepted) {
        if (LoadCase* lc = model_.findLoadCase(dlg.loadCaseId())) {
            pushUndoSnapshot();
            if (dlg.isNodal()) lc->nodalLoads.push_back(dlg.nodalLoad());
            else lc->memberLoads.push_back(dlg.memberUDL());
            model_.results.valid = false;
            refreshAllTables();
            viewport_->rebuildScene();
            appendLog(QString("Added load item to Load Case %1.").arg(lc->id));
        }
    }
}

void MainWindow::actionScaleFactors() {
    ScaleFactorsDialog dlg(viewport_->options().deformScale, viewport_->options().diagramScale, this);
    if (dlg.exec() == QDialog::Accepted) {
        viewport_->options().deformScale = dlg.deformScale();
        viewport_->options().diagramScale = dlg.diagramScale();
        viewport_->rebuildScene();
    }
}

void MainWindow::setCursorTool(ToolMode mode, const QString& banner) {
    viewport_->setToolMode(mode);
    if (!banner.isEmpty()) viewport_->setCursorBanner(banner);
    if (actCurGeom_)    actCurGeom_->setChecked(mode == ToolMode::GeometryCursor);
    if (actCurNodes_)   actCurNodes_->setChecked(mode == ToolMode::NodesCursor);
    if (actCurBeams_)   actCurBeams_->setChecked(mode == ToolMode::BeamsCursor);
    if (actCurOrbit_)   actCurOrbit_->setChecked(mode == ToolMode::Orbit);
    if (actCurAddNode_) actCurAddNode_->setChecked(mode == ToolMode::AddNodeCursor);
    if (actCurAddBeam_) actCurAddBeam_->setChecked(mode == ToolMode::AddBeamCursor);
}

void MainWindow::enterAssignBeamProperty(int propId) {
    pendingAssign_ = AssignKind::Property;
    pendingPropId_ = propId;
    const SectionProperty* p = model_.findProperty(propId);
    const QString name = p ? QString::fromStdString(p->name) : QString("R%1").arg(propId);
    setCursorTool(ToolMode::AssignBeamCursor,
                  QString("Assign R%1 (%2) — Click members in 3D view (Esc to exit)").arg(propId).arg(name));
}

void MainWindow::enterAssignNodeSupport(const Support& sup) {
    pendingAssign_ = AssignKind::Support;
    pendingSupport_ = sup;
    setCursorTool(ToolMode::AssignNodeCursor,
                  QString("Assign %1 Support — Click joints in 3D view (Esc to exit)").arg(QString::fromStdString(sup.typeLabel())));
}

void MainWindow::enterAssignBeamUDL(int loadCaseId, double w, MemberLoadDir dir) {
    pendingAssign_ = AssignKind::MemberUDL;
    pendingLoadCaseId_ = loadCaseId;
    pendingUDL_ = w;
    pendingUDLDir_ = dir;
    setCursorTool(ToolMode::AssignBeamCursor,
                  QString("Assign UDL %1 %2 kN/m (LC %3) — Click members (Esc to exit)")
                      .arg(QString::fromStdString(memberLoadDirToString(dir)))
                      .arg(w, 0, 'f', 1).arg(loadCaseId));
}

void MainWindow::assignPropertyToBeams(int propId, const std::vector<int>& beamIds) {
    bool anyChange = false;
    for (int bid : beamIds) {
        if (Beam* b = model_.findBeam(bid)) {
            if (b->propertyId != propId) { anyChange = true; break; }
        }
    }
    if (!anyChange) return;
    pushUndoSnapshot();
    int count = 0;
    for (int bid : beamIds) {
        if (Beam* b = model_.findBeam(bid)) {
            b->propertyId = propId;
            ++count;
        }
    }
    if (count > 0) {
        model_.results.valid = false;
        refreshAllTables();
        viewport_->rebuildScene();
        appendLog(QString("Assigned Property R%1 to %2 member(s).").arg(propId).arg(count));
    }
}

void MainWindow::assignSupportToNodes(const Support& sup, const std::vector<int>& nodeIds) {
    if (nodeIds.empty()) return;
    pushUndoSnapshot();
    int count = 0;
    for (int nid : nodeIds) {
        Support s = sup;
        s.nodeId = nid;
        if (Support* existing = model_.findSupport(nid)) *existing = s;
        else model_.supports.push_back(s);
        ++count;
    }
    if (count > 0) {
        model_.results.valid = false;
        refreshAllTables();
        viewport_->rebuildScene();
        appendLog(QString("Assigned %1 support to %2 joint(s).").arg(QString::fromStdString(sup.typeLabel())).arg(count));
    }
}

void MainWindow::pushUndoSnapshot() {
    undoStack_.push_back(model_);
    if (undoStack_.size() > kMaxUndoSteps) {
        undoStack_.erase(undoStack_.begin());
    }
    redoStack_.clear();
    updateUndoActions();
}

void MainWindow::clearUndoHistory() {
    undoStack_.clear();
    redoStack_.clear();
    updateUndoActions();
}

void MainWindow::updateUndoActions() {
    if (actUndo_) actUndo_->setEnabled(!undoStack_.empty());
    if (actRedo_) actRedo_->setEnabled(!redoStack_.empty());
}

void MainWindow::actionUndo() {
    if (undoStack_.empty()) return;
    redoStack_.push_back(model_);
    model_ = std::move(undoStack_.back());
    undoStack_.pop_back();
    fdnSummary_ = FoundationDesignSummary{};
    viewport_->setFootings({});
    viewport_->clearSelection();
    refreshLoadCaseCombo();
    refreshAllTables();
    updateUndoActions();
    appendLog(QString("Undo applied (%1 step(s) left).").arg(undoStack_.size()));
}

void MainWindow::actionRedo() {
    if (redoStack_.empty()) return;
    undoStack_.push_back(model_);
    model_ = std::move(redoStack_.back());
    redoStack_.pop_back();
    fdnSummary_ = FoundationDesignSummary{};
    viewport_->setFootings({});
    viewport_->clearSelection();
    refreshLoadCaseCombo();
    refreshAllTables();
    updateUndoActions();
    appendLog(QString("Redo applied (%1 step(s) left).").arg(redoStack_.size()));
}

void MainWindow::actionDeleteSelected() {
    const auto selBeams = viewport_->selectedBeams();
    const auto selNodes = viewport_->selectedNodes();
    if (selBeams.empty() && selNodes.empty()) return;
    pushUndoSnapshot();

    // Remove selected beams (and any beam connected to a deleted node)
    const size_t beforeB = model_.beams.size();
    model_.beams.erase(
        std::remove_if(model_.beams.begin(), model_.beams.end(), [&](const Beam& b) {
            return selBeams.count(b.id) > 0 || selNodes.count(b.nodeI) > 0 || selNodes.count(b.nodeJ) > 0;
        }),
        model_.beams.end());
    const size_t delB = beforeB - model_.beams.size();

    // Remove member loads referencing deleted beams
    std::set<int> aliveBeams;
    for (const auto& b : model_.beams) aliveBeams.insert(b.id);
    for (auto& lc : model_.loadCases) {
        lc.memberLoads.erase(
            std::remove_if(lc.memberLoads.begin(), lc.memberLoads.end(),
                           [&](const MemberUDL& ml) { return !aliveBeams.count(ml.beamId); }),
            lc.memberLoads.end());
    }

    // Remove selected nodes + their supports/nodal loads
    const size_t beforeN = model_.nodes.size();
    model_.nodes.erase(
        std::remove_if(model_.nodes.begin(), model_.nodes.end(), [&](const Node& n) {
            return selNodes.count(n.id) > 0;
        }),
        model_.nodes.end());
    const size_t delN = beforeN - model_.nodes.size();

    model_.supports.erase(
        std::remove_if(model_.supports.begin(), model_.supports.end(), [&](const Support& s) {
            return selNodes.count(s.nodeId) > 0;
        }),
        model_.supports.end());
    for (auto& lc : model_.loadCases) {
        lc.nodalLoads.erase(
            std::remove_if(lc.nodalLoads.begin(), lc.nodalLoads.end(),
                           [&](const NodalLoad& nl) { return selNodes.count(nl.nodeId) > 0; }),
            lc.nodalLoads.end());
    }

    model_.results.valid = false;
    fdnSummary_ = FoundationDesignSummary{};
    viewport_->setFootings({});
    viewport_->clearSelection();
    refreshAllTables();
    appendLog(QString("Deleted %1 member(s) and %2 joint(s).").arg(delB).arg(delN));
}

void MainWindow::actionSelectByList() {
    bool ok = false;
    const QString text = QInputDialog::getText(
        this, "Select By List",
        "Enter ID list (e.g. 1 TO 6 13 14):",
        QLineEdit::Normal, "", &ok);
    if (!ok || text.trimmed().isEmpty()) return;

    std::vector<int> ids;
    const QStringList toks = text.toUpper().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    for (int i = 0; i < toks.size(); ++i) {
        bool okA = false;
        const int a = toks[i].toInt(&okA);
        if (!okA) continue;
        if (i + 2 < toks.size() && toks[i + 1] == "TO") {
            bool okB = false;
            const int b = toks[i + 2].toInt(&okB);
            if (okB) {
                for (int k = std::min(a, b); k <= std::max(a, b); ++k) ids.push_back(k);
                i += 2;
                continue;
            }
        }
        ids.push_back(a);
    }

    if (viewport_->toolMode() == ToolMode::NodesCursor) viewport_->selectNodesByIds(ids);
    else viewport_->selectBeamsByIds(ids);
}

void MainWindow::showViewportContextMenu(const QPoint& globalPos) {
    QMenu menu(this);
    menu.addAction(icons::makeIcon("geom"),  "Geometry Cursor", this, [this]() { setCursorTool(ToolMode::GeometryCursor); });
    menu.addAction(icons::makeIcon("node"),  "Nodes Cursor",    this, [this]() { setCursorTool(ToolMode::NodesCursor); });
    menu.addAction(icons::makeIcon("beam"),  "Beams Cursor",    this, [this]() { setCursorTool(ToolMode::BeamsCursor); });
    menu.addAction(icons::makeIcon("orbit"), "Orbit Cursor",    this, [this]() { setCursorTool(ToolMode::Orbit); });
    menu.addSeparator();
    auto* mPar = menu.addMenu("Select Beams Parallel To");
    mPar->addAction("X", this, [this]() { viewport_->selectBeamsParallelTo('X'); });
    mPar->addAction("Y", this, [this]() { viewport_->selectBeamsParallelTo('Y'); });
    mPar->addAction("Z", this, [this]() { viewport_->selectBeamsParallelTo('Z'); });
    menu.addAction("Select By List...", this, &MainWindow::actionSelectByList);
    menu.addAction("Clear Selection", this, [this]() { viewport_->clearSelection(); });
    menu.addSeparator();
    menu.addAction(icons::makeIcon("node"), "Add Joint (Click Grid)", this, [this]() { setCursorTool(ToolMode::AddNodeCursor); });
    menu.addAction(icons::makeIcon("beam"), "Add Beam (Click 2 Joints)", this, [this]() { setCursorTool(ToolMode::AddBeamCursor); });
    if (!viewport_->selectedNodes().empty()) {
        menu.addAction(icons::makeIcon("support"), "Assign FIXED Support to Selected", this, [this]() {
            const auto& sn = viewport_->selectedNodes();
            assignSupportToNodes(Support::makeFixed(0), std::vector<int>(sn.begin(), sn.end()));
        });
        menu.addAction(icons::makeIcon("support"), "Assign PINNED Support to Selected", this, [this]() {
            const auto& sn = viewport_->selectedNodes();
            assignSupportToNodes(Support::makePinned(0), std::vector<int>(sn.begin(), sn.end()));
        });
    }
    if (!viewport_->selectedBeams().empty() && !model_.properties.empty()) {
        auto* mProp = menu.addMenu("Assign Property to Selected Beams");
        for (const auto& p : model_.properties) {
            const int pid = p.id;
            mProp->addAction(QString("R%1: %2").arg(pid).arg(QString::fromStdString(p.name)), this, [this, pid]() {
                const auto& sb = viewport_->selectedBeams();
                assignPropertyToBeams(pid, std::vector<int>(sb.begin(), sb.end()));
            });
        }
    }
    if (!viewport_->selectedNodes().empty() || !viewport_->selectedBeams().empty()) {
        menu.addSeparator();
        menu.addAction(icons::makeIcon("trash"), "Delete Selected (Del)", this, &MainWindow::actionDeleteSelected);
    }
    menu.exec(globalPos);
}

} // namespace stud
