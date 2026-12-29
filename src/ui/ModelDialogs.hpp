#pragma once

#include "core/StructuralModel.hpp"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QSpinBox;

namespace stud {

class AddPropertyDialog : public QDialog {
    Q_OBJECT
public:
    explicit AddPropertyDialog(int nextId, QWidget* parent = nullptr);
    SectionProperty property() const;

private:
    int nextId_;
    QComboBox* shapeCombo_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QDoubleSpinBox* ydSpin_ = nullptr;
    QDoubleSpinBox* zdSpin_ = nullptr;
    QDoubleSpinBox* tfSpin_ = nullptr;
    QDoubleSpinBox* twSpin_ = nullptr;
};

class AddSupportDialog : public QDialog {
    Q_OBJECT
public:
    explicit AddSupportDialog(const StructuralModel& model, QWidget* parent = nullptr);
    Support support() const;

private:
    QSpinBox* nodeSpin_ = nullptr;
    QComboBox* typeCombo_ = nullptr;
    QCheckBox* dofChecks_[6]{};
};

class AddLoadDialog : public QDialog {
    Q_OBJECT
public:
    explicit AddLoadDialog(const StructuralModel& model, int activeCaseId, QWidget* parent = nullptr);
    int loadCaseId() const;
    bool isNodal() const;
    NodalLoad nodalLoad() const;
    MemberUDL memberUDL() const;

private:
    QComboBox* caseCombo_ = nullptr;
    QComboBox* kindCombo_ = nullptr;
    QSpinBox* targetIdSpin_ = nullptr;
    QComboBox* dirCombo_ = nullptr;
    QDoubleSpinBox* valSpin_ = nullptr;
    QDoubleSpinBox* fxSpin_ = nullptr;
    QDoubleSpinBox* fySpin_ = nullptr;
    QDoubleSpinBox* fzSpin_ = nullptr;
};

class ScaleFactorsDialog : public QDialog {
    Q_OBJECT
public:
    ScaleFactorsDialog(double deformScale, double diagramScale, QWidget* parent = nullptr);
    double deformScale() const;
    double diagramScale() const;

private:
    QDoubleSpinBox* deformSpin_ = nullptr;
    QDoubleSpinBox* diagSpin_ = nullptr;
};

} // namespace stud
