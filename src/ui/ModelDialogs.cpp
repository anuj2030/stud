#include "ui/ModelDialogs.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>

namespace stud {

AddPropertyDialog::AddPropertyDialog(int nextId, QWidget* parent)
    : QDialog(parent), nextId_(nextId) {
    setWindowTitle("Define Section Property");
    auto* lay = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    shapeCombo_ = new QComboBox(this);
    shapeCombo_->addItems({"Rectangular (Concrete)", "Circular", "I-Section (Steel)"});
    nameEdit_ = new QLineEdit("RECT 0.40x0.30", this);

    ydSpin_ = new QDoubleSpinBox(this);
    ydSpin_->setRange(0.02, 5.0); ydSpin_->setDecimals(4); ydSpin_->setValue(0.40); ydSpin_->setSuffix(" m");
    zdSpin_ = new QDoubleSpinBox(this);
    zdSpin_->setRange(0.02, 5.0); zdSpin_->setDecimals(4); zdSpin_->setValue(0.30); zdSpin_->setSuffix(" m");
    tfSpin_ = new QDoubleSpinBox(this);
    tfSpin_->setRange(0.002, 0.5); tfSpin_->setDecimals(4); tfSpin_->setValue(0.015); tfSpin_->setSuffix(" m");
    twSpin_ = new QDoubleSpinBox(this);
    twSpin_->setRange(0.002, 0.5); twSpin_->setDecimals(4); twSpin_->setValue(0.010); twSpin_->setSuffix(" m");

    form->addRow("Profile Shape:", shapeCombo_);
    form->addRow("Name:", nameEdit_);
    form->addRow("Depth (YD) / Dia:", ydSpin_);
    form->addRow("Width (ZD) / Bf:", zdSpin_);
    form->addRow("Flange thk (tf):", tfSpin_);
    form->addRow("Web thk (tw):", twSpin_);
    lay->addLayout(form);

    auto updateEnabled = [this]() {
        const int idx = shapeCombo_->currentIndex();
        zdSpin_->setEnabled(idx != 1);
        tfSpin_->setEnabled(idx == 2);
        twSpin_->setEnabled(idx == 2);
    };
    connect(shapeCombo_, &QComboBox::currentIndexChanged, this, updateEnabled);
    updateEnabled();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(buttons);
}

SectionProperty AddPropertyDialog::property() const {
    const std::string nm = nameEdit_->text().trimmed().toStdString();
    const int idx = shapeCombo_->currentIndex();
    if (idx == 0) return SectionProperty::makeRectangular(nextId_, ydSpin_->value(), zdSpin_->value(), nm);
    if (idx == 1) return SectionProperty::makeCircular(nextId_, ydSpin_->value(), nm);
    return SectionProperty::makeISection(nextId_, ydSpin_->value(), zdSpin_->value(), tfSpin_->value(), twSpin_->value(), nm);
}

AddSupportDialog::AddSupportDialog(const StructuralModel& model, QWidget* parent) : QDialog(parent) {
    setWindowTitle("Assign Support Specification");
    auto* lay = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    nodeSpin_ = new QSpinBox(this);
    nodeSpin_->setRange(1, std::max(1, model.nextNodeId() + 100));
    nodeSpin_->setValue(model.nodes.empty() ? 1 : model.nodes.front().id);

    typeCombo_ = new QComboBox(this);
    typeCombo_->addItems({"Fixed", "Pinned", "Roller Y", "Fixed But (Custom)"});

    form->addRow("Joint ID:", nodeSpin_);
    form->addRow("Support Type:", typeCombo_);
    lay->addLayout(form);

    auto* box = new QGroupBox("Restrained DOFs", this);
    auto* row = new QHBoxLayout(box);
    const char* labels[6] = {"FX", "FY", "FZ", "MX", "MY", "MZ"};
    for (int d = 0; d < 6; ++d) {
        dofChecks_[d] = new QCheckBox(labels[d], box);
        dofChecks_[d]->setChecked(true);
        row->addWidget(dofChecks_[d]);
    }
    lay->addWidget(box);

    auto syncType = [this]() {
        const int idx = typeCombo_->currentIndex();
        if (idx == 0) for (auto* c : dofChecks_) c->setChecked(true);
        else if (idx == 1) {
            for (int d = 0; d < 6; ++d) dofChecks_[d]->setChecked(d < 3);
        } else if (idx == 2) {
            for (int d = 0; d < 6; ++d) dofChecks_[d]->setChecked(d == 1);
        }
        const bool custom = (idx == 3);
        for (auto* c : dofChecks_) c->setEnabled(custom);
    };
    connect(typeCombo_, &QComboBox::currentIndexChanged, this, syncType);
    syncType();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(buttons);
}

Support AddSupportDialog::support() const {
    Support s;
    s.nodeId = nodeSpin_->value();
    const int idx = typeCombo_->currentIndex();
    s.type = static_cast<SupportType>(idx);
    for (int d = 0; d < 6; ++d) s.fixed[d] = dofChecks_[d]->isChecked();
    return s;
}

AddLoadDialog::AddLoadDialog(const StructuralModel& model, int activeCaseId, QWidget* parent) : QDialog(parent) {
    setWindowTitle("Add Load Item");
    auto* lay = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    caseCombo_ = new QComboBox(this);
    int selectIdx = 0;
    for (const auto& lc : model.loadCases) {
        if (lc.isCombination) continue;
        if (lc.id == activeCaseId) selectIdx = caseCombo_->count();
        caseCombo_->addItem(QString("LC %1: %2").arg(lc.id).arg(QString::fromStdString(lc.title)), lc.id);
    }
    if (caseCombo_->count() > 0) caseCombo_->setCurrentIndex(selectIdx);

    kindCombo_ = new QComboBox(this);
    kindCombo_->addItems({"Member Uniform Load (UNI)", "Nodal Force Load"});

    targetIdSpin_ = new QSpinBox(this);
    targetIdSpin_->setRange(1, 99999);
    targetIdSpin_->setValue(model.beams.empty() ? 1 : model.beams.front().id);

    dirCombo_ = new QComboBox(this);
    dirCombo_->addItems({"GY", "GX", "GZ", "Y", "X", "Z"});

    valSpin_ = new QDoubleSpinBox(this);
    valSpin_->setRange(-10000.0, 10000.0);
    valSpin_->setDecimals(2);
    valSpin_->setValue(-10.0);
    valSpin_->setSuffix(" kN/m");

    fxSpin_ = new QDoubleSpinBox(this); fxSpin_->setRange(-10000, 10000); fxSpin_->setSuffix(" kN");
    fySpin_ = new QDoubleSpinBox(this); fySpin_->setRange(-10000, 10000); fySpin_->setSuffix(" kN"); fySpin_->setValue(-25.0);
    fzSpin_ = new QDoubleSpinBox(this); fzSpin_->setRange(-10000, 10000); fzSpin_->setSuffix(" kN");

    form->addRow("Load Case:", caseCombo_);
    form->addRow("Load Type:", kindCombo_);
    form->addRow("Beam / Joint ID:", targetIdSpin_);
    form->addRow("Direction (UDL):", dirCombo_);
    form->addRow("UDL Intensity:", valSpin_);
    form->addRow("FX (Nodal):", fxSpin_);
    form->addRow("FY (Nodal):", fySpin_);
    form->addRow("FZ (Nodal):", fzSpin_);
    lay->addLayout(form);

    auto syncKind = [this]() {
        const bool nodal = (kindCombo_->currentIndex() == 1);
        dirCombo_->setEnabled(!nodal);
        valSpin_->setEnabled(!nodal);
        fxSpin_->setEnabled(nodal);
        fySpin_->setEnabled(nodal);
        fzSpin_->setEnabled(nodal);
    };
    connect(kindCombo_, &QComboBox::currentIndexChanged, this, syncKind);
    syncKind();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(buttons);
}

int AddLoadDialog::loadCaseId() const {
    return caseCombo_->currentData().toInt();
}

bool AddLoadDialog::isNodal() const {
    return kindCombo_->currentIndex() == 1;
}

NodalLoad AddLoadDialog::nodalLoad() const {
    return NodalLoad{targetIdSpin_->value(), fxSpin_->value(), fySpin_->value(), fzSpin_->value(), 0, 0, 0};
}

MemberUDL AddLoadDialog::memberUDL() const {
    return MemberUDL{targetIdSpin_->value(), valSpin_->value(), stringToMemberLoadDir(dirCombo_->currentText().toStdString())};
}

ScaleFactorsDialog::ScaleFactorsDialog(double deformScale, double diagramScale, QWidget* parent) : QDialog(parent) {
    setWindowTitle("Diagram & Displacement Scales");
    auto* lay = new QVBoxLayout(this);
    auto* form = new QFormLayout();
    deformSpin_ = new QDoubleSpinBox(this);
    deformSpin_->setRange(0.1, 50.0); deformSpin_->setSingleStep(0.2); deformSpin_->setValue(deformScale);
    diagSpin_ = new QDoubleSpinBox(this);
    diagSpin_->setRange(0.1, 50.0); diagSpin_->setSingleStep(0.2); diagSpin_->setValue(diagramScale);
    form->addRow("Deformed Shape Scale:", deformSpin_);
    form->addRow("BMD / SFD Scale:", diagSpin_);
    lay->addLayout(form);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(buttons);
}

double ScaleFactorsDialog::deformScale() const { return deformSpin_->value(); }
double ScaleFactorsDialog::diagramScale() const { return diagSpin_->value(); }

} // namespace stud
