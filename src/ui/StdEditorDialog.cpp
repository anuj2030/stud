#include "ui/StdEditorDialog.hpp"

#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBlock>
#include <QVBoxLayout>

namespace stud {

class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(StdCodeEditor* editor) : QWidget(editor), editor_(editor) {}
    QSize sizeHint() const override { return QSize(editor_->lineNumberAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent* event) override { editor_->lineNumberAreaPaintEvent(event); }

private:
    StdCodeEditor* editor_;
};

StdHighlighter::StdHighlighter(QTextDocument* parent) : QSyntaxHighlighter(parent) {
    QTextCharFormat kwFmt;
    kwFmt.setForeground(QColor(18, 66, 152));
    kwFmt.setFontWeight(QFont::Bold);

    const QStringList keywords = {
        "STUD", "SPACE", "PLANE", "START", "END", "JOB", "INFORMATION", "ENGINEER",
        "DATE", "NAME", "CLIENT", "INPUT", "WIDTH", "UNIT", "METER", "KN", "MM",
        "JOINT", "COORDINATES", "MEMBER", "INCIDENCES", "DEFINE", "MATERIAL",
        "ISOTROPIC", "POISSON", "DENSITY", "ALPHA", "PROPERTY", "PRIS", "PRISMATIC",
        "YD", "ZD", "AX", "IX", "IY", "IZ", "CONSTANTS", "MEMB", "SUPPORTS",
        "FIXED", "PINNED", "ROLLER", "BUT", "ALL", "TO", "BY", "PERFORM", "ANALYSIS",
        "PRINT", "FINISH", "SELFWEIGHT", "UNI", "UNIFORM", "LOAD", "LOADTYPE", "TITLE",
        "COMB", "FX", "FY", "FZ", "MX", "MY", "MZ", "GX", "GY", "GZ"
    };
    for (const auto& kw : keywords) {
        rules_.push_back({QRegularExpression("\\b" + kw + "\\b", QRegularExpression::CaseInsensitiveOption), kwFmt});
    }

    QTextCharFormat numFmt;
    numFmt.setForeground(QColor(156, 72, 16));
    rules_.push_back({QRegularExpression("[-+]?\\b\\d+(?:\\.\\d+)?(?:[eE][-+]?\\d+)?\\b"), numFmt});

    QTextCharFormat commentFmt;
    commentFmt.setForeground(QColor(46, 126, 56));
    commentFmt.setFontItalic(true);
    rules_.push_back({QRegularExpression("\\*.*$"), commentFmt});
}

void StdHighlighter::highlightBlock(const QString& text) {
    for (const auto& r : rules_) {
        auto it = r.pattern.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(), r.format);
        }
    }
}

StdCodeEditor::StdCodeEditor(QWidget* parent) : QPlainTextEdit(parent) {
    lineNumberArea_ = new LineNumberArea(this);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(10);
    setFont(mono);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    new StdHighlighter(document());

    connect(this, &QPlainTextEdit::blockCountChanged, this, &StdCodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &StdCodeEditor::updateLineNumberArea);
    updateLineNumberAreaWidth(0);
}

int StdCodeEditor::lineNumberAreaWidth() const {
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) { max /= 10; ++digits; }
    return 10 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * qMax(3, digits);
}

void StdCodeEditor::updateLineNumberAreaWidth(int) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void StdCodeEditor::updateLineNumberArea(const QRect& rect, int dy) {
    if (dy) lineNumberArea_->scroll(0, dy);
    else lineNumberArea_->update(0, rect.y(), lineNumberArea_->width(), rect.height());
    if (rect.contains(viewport()->rect())) updateLineNumberAreaWidth(0);
}

void StdCodeEditor::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    lineNumberArea_->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void StdCodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event) {
    QPainter p(lineNumberArea_);
    p.fillRect(event->rect(), QColor(232, 236, 244));
    p.setPen(QColor(180, 190, 206));
    p.drawLine(event->rect().right(), event->rect().top(), event->rect().right(), event->rect().bottom());

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            p.setPen(QColor(92, 108, 132));
            p.drawText(0, top, lineNumberArea_->width() - 6, fontMetrics().height(),
                       Qt::AlignRight, QString::number(blockNumber + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

StdEditorDialog::StdEditorDialog(const QString& stdText, QWidget* parent) : QDialog(parent) {
    setWindowTitle("STUD.V8i Command File Editor (.STD)");
    resize(780, 560);

    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel(
        "Edit the native STUD.Pro command syntax directly. Click <b>Save & Sync</b> to parse changes into the 3D model.");
    hint->setStyleSheet("color: #2b3c58; padding: 2px;");
    layout->addWidget(hint);

    editor_ = new StdCodeEditor(this);
    editor_->setPlainText(stdText);
    layout->addWidget(editor_, 1);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* applyBtn = new QPushButton("Save && Sync to Model", this);
    applyBtn->setDefault(true);
    auto* closeBtn = new QPushButton("Close", this);
    btnRow->addWidget(applyBtn);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    connect(applyBtn, &QPushButton::clicked, this, [this]() {
        emit applyRequested(editor_->toPlainText());
    });
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
}

QString StdEditorDialog::text() const {
    return editor_->toPlainText();
}

} // namespace stud
