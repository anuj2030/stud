#pragma once

#include <QDialog>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSyntaxHighlighter>

namespace stud {

class StdHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit StdHighlighter(QTextDocument* parent = nullptr);

protected:
    void highlightBlock(const QString& text) override;

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    QVector<Rule> rules_;
};

class StdCodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit StdCodeEditor(QWidget* parent = nullptr);
    void lineNumberAreaPaintEvent(QPaintEvent* event);
    int lineNumberAreaWidth() const;

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect& rect, int dy);

private:
    QWidget* lineNumberArea_ = nullptr;
};

class StdEditorDialog : public QDialog {
    Q_OBJECT
public:
    explicit StdEditorDialog(const QString& stdText, QWidget* parent = nullptr);
    QString text() const;

signals:
    void applyRequested(const QString& stdText);

private:
    StdCodeEditor* editor_ = nullptr;
};

} // namespace stud
