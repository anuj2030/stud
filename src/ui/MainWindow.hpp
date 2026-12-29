#pragma once

#include "core/FoundationDesigner.hpp"
#include "core/StructuralModel.hpp"

#include <QMainWindow>
#include <QMap>
#include <vector>

class QAction;
class QButtonGroup;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QStackedWidget;
class QTableWidget;

namespace stud {

enum class ToolMode;
class Viewport3D;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

private:
    enum class AppMode { Modeling, Postprocessing };

    enum PageId {
        PageJob = 0,
        PageNodes,
        PageBeams,
        PageProperty,
        PageSupport,
        PageMaterial,
        PageLoads,
        PageAnalysis,
        // Postprocessing
        PageDisplacements,
        PageReactions,
        PageBeamForces,
        PageUnityCheck,
        PageFoundation
    };

    void setupMenus();
    void setupToolbars();
    void setupCentralLayout();
    void setupPageRail(QWidget* rail);
    void setupDataArea(QWidget* container);
    void setupOutputDock();

    void setMode(AppMode mode);
    void switchToPage(PageId page);
    void refreshAllTables();
    void refreshLoadCaseCombo();
    void refreshNodeTable();
    void refreshBeamTable();
    void refreshPropertyTable();
    void refreshSupportTable();
    void refreshMaterialTable();
    void refreshLoadTable();
    void refreshDisplacementTable();
    void refreshReactionTable();
    void refreshBeamForcesTable();
    void refreshUnityTable();
    void refreshFoundationTable();
    void runFoundationDesign(bool logOutput = true);
    void updateStatusBar();
    void appendLog(const QString& text);

    // Actions
    void actionNew();
    void actionOpenStd();
    void actionSaveStd();
    void actionOpenStdEditor();
    void actionRunAnalysis();
    void actionAddNode();
    void actionAddBeam();
    void actionAddProperty();
    void actionAddSupport();
    void actionAddLoad();
    void actionScaleFactors();
    void actionUndo();
    void actionRedo();
    void pushUndoSnapshot();
    void clearUndoHistory();
    void updateUndoActions();
    void actionDeleteSelected();
    void actionSelectByList();
    void showViewportContextMenu(const QPoint& globalPos);
    void enterAssignBeamProperty(int propId);
    void enterAssignNodeSupport(const Support& sup);
    void enterAssignBeamUDL(int loadCaseId, double w, MemberLoadDir dir);
    void setCursorTool(ToolMode mode, const QString& banner = {});
    void assignPropertyToBeams(int propId, const std::vector<int>& beamIds);
    void assignSupportToNodes(const Support& sup, const std::vector<int>& nodeIds);

    enum class AssignKind { None, Property, Support, MemberUDL };
    AssignKind pendingAssign_ = AssignKind::None;
    int pendingPropId_ = 1;
    Support pendingSupport_;
    int pendingLoadCaseId_ = 1;
    double pendingUDL_ = -10.0;
    MemberLoadDir pendingUDLDir_ = MemberLoadDir::GY;

    StructuralModel model_;
    QString currentFilePath_;
    AppMode mode_ = AppMode::Modeling;
    PageId currentPage_ = PageNodes;
    bool updatingTables_ = false;

    Viewport3D* viewport_ = nullptr;
    QComboBox* loadCaseCombo_ = nullptr;
    QStackedWidget* dataStack_ = nullptr;
    QPlainTextEdit* outputConsole_ = nullptr;
    QLabel* statusLeft_ = nullptr;
    QLabel* statusRight_ = nullptr;

    QButtonGroup* pageBtnGroup_ = nullptr;
    QMap<int, QPushButton*> pageButtons_;
    QWidget* modelingRailBox_ = nullptr;
    QWidget* postRailBox_ = nullptr;

    // Toolbar actions needing toggle sync
    QAction* actSolid_ = nullptr;
    QAction* actUndo_ = nullptr;
    QAction* actRedo_ = nullptr;
    QAction* actDeformed_ = nullptr;
    QAction* actBMD_ = nullptr;
    QAction* actSFD_ = nullptr;
    QAction* actUnity_ = nullptr;
    QAction* actFootings_ = nullptr;
    QAction* actNodeLbl_ = nullptr;
    QAction* actBeamLbl_ = nullptr;
    QAction* actPropLbl_ = nullptr;
    QAction* actLoads_ = nullptr;
    QAction* actSupports_ = nullptr;

    // Cursor toolbar actions (kept synced with Select menu / Esc)
    QAction* actCurGeom_ = nullptr;
    QAction* actCurNodes_ = nullptr;
    QAction* actCurBeams_ = nullptr;
    QAction* actCurOrbit_ = nullptr;
    QAction* actCurAddNode_ = nullptr;
    QAction* actCurAddBeam_ = nullptr;

    // Classic V8i Assignment Method controls (Property & Support)
    QRadioButton* propAssignSel_ = nullptr;
    QRadioButton* propAssignCursor_ = nullptr;
    QRadioButton* propAssignView_ = nullptr;
    QComboBox* supTypeCombo_ = nullptr;
    QRadioButton* supAssignSel_ = nullptr;
    QRadioButton* supAssignCursor_ = nullptr;
    QDoubleSpinBox* loadUdlSpin_ = nullptr;
    QComboBox* loadDirCombo_ = nullptr;

    // Data Area widgets
    QTableWidget* jobTable_ = nullptr;
    QTableWidget* nodesTable_ = nullptr;
    QTableWidget* beamsTable_ = nullptr;
    QTableWidget* propsTable_ = nullptr;
    QTableWidget* supportsTable_ = nullptr;
    QTableWidget* materialsTable_ = nullptr;
    QTableWidget* loadsTable_ = nullptr;
    QPlainTextEdit* analysisInfo_ = nullptr;
    QTableWidget* dispTable_ = nullptr;
    QTableWidget* reactTable_ = nullptr;
    QTableWidget* beamForcesTable_ = nullptr;
    QTableWidget* unityTable_ = nullptr;

    // Foundation design page widgets & state
    FoundationDesignParams fdnParams_;
    FoundationDesignSummary fdnSummary_;
    QComboBox* fdnCodeCombo_ = nullptr;
    QDoubleSpinBox* fdnSbcSpin_ = nullptr;
    QDoubleSpinBox* fdnFckSpin_ = nullptr;
    QDoubleSpinBox* fdnFySpin_ = nullptr;
    QDoubleSpinBox* fdnDfSpin_ = nullptr;
    QDoubleSpinBox* fdnMinDSpin_ = nullptr;
    QDoubleSpinBox* fdnBarSpin_ = nullptr;
    QDoubleSpinBox* fdnLfSpin_ = nullptr;
    QTableWidget* fdnTable_ = nullptr;
    QLabel* fdnSummaryLbl_ = nullptr;

    std::vector<StructuralModel> undoStack_;
    std::vector<StructuralModel> redoStack_;
    static constexpr size_t kMaxUndoSteps = 50;
};

} // namespace stud
