#include "ui/Theme.hpp"

#include <QFont>
#include <QPalette>
#include <QStyleFactory>

namespace stud {

void applyClassicV8iTheme(QApplication& app) {
    app.setStyle(QStyleFactory::create("Fusion"));

    // Classic STUD.Pro V8i SS5 light steel-grey palette
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(236, 238, 242));
    pal.setColor(QPalette::WindowText, QColor(26, 30, 38));
    pal.setColor(QPalette::Base, QColor(255, 255, 255));
    pal.setColor(QPalette::AlternateBase, QColor(244, 247, 251));
    pal.setColor(QPalette::ToolTipBase, QColor(255, 255, 224));
    pal.setColor(QPalette::ToolTipText, QColor(20, 20, 20));
    pal.setColor(QPalette::Text, QColor(24, 28, 36));
    pal.setColor(QPalette::Button, QColor(229, 233, 240));
    pal.setColor(QPalette::ButtonText, QColor(24, 28, 36));
    pal.setColor(QPalette::BrightText, Qt::red);
    pal.setColor(QPalette::Link, QColor(20, 82, 168));
    pal.setColor(QPalette::Highlight, QColor(49, 106, 197));
    pal.setColor(QPalette::HighlightedText, Qt::white);
    app.setPalette(pal);

    app.setStyleSheet(R"(
        QMainWindow {
            background-color: #eceef2;
        }
        QMenuBar {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f5f7fa, stop:1 #e2e6ee);
            border-bottom: 1px solid #b8c0ce;
            padding: 1px 2px;
        }
        QMenuBar::item:selected {
            background-color: #c8d8f0;
            border: 1px solid #6b90c8;
            border-radius: 2px;
        }
        QToolBar {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f2f4f8, stop:1 #dde2eb);
            border: 1px solid #b9c1cf;
            spacing: 2px;
            padding: 2px;
        }
        QToolButton {
            border: 1px solid transparent;
            border-radius: 2px;
            padding: 3px;
            background: transparent;
        }
        QToolButton:hover {
            background-color: #d6e4f7;
            border: 1px solid #7aa0d6;
        }
        QToolButton:checked, QToolButton:pressed {
            background-color: #b7d0f2;
            border: 1px solid #3c6fb5;
        }
        QWidget#pageRail {
            background-color: #dde2ec;
            border-right: 1px solid #aeb8c9;
        }
        QPushButton.pageMainBtn {
            text-align: left;
            padding: 5px 8px;
            font-weight: 600;
            color: #1f2d42;
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #eef2f8, stop:1 #d3dae8);
            border: 1px solid #a9b4c6;
            border-radius: 2px;
        }
        QPushButton.pageMainBtn:hover {
            background: #cfe0f5;
            border-color: #6b90c8;
        }
        QPushButton.pageMainBtn:checked {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #4c82c4, stop:1 #2f5e9e);
            color: white;
            border-color: #244a7d;
        }
        QPushButton.pageSubBtn {
            text-align: left;
            padding: 4px 8px 4px 18px;
            font-size: 9pt;
            color: #243044;
            background: #f3f5f9;
            border: 1px solid #c3cad6;
            border-radius: 1px;
        }
        QPushButton.pageSubBtn:hover {
            background: #dce8f9;
        }
        QPushButton.pageSubBtn:checked {
            background: #b9d2f4;
            border-color: #4678b8;
            font-weight: 600;
            color: #102a4e;
        }
        QTableWidget {
            gridline-color: #c8cfd9;
            background: #ffffff;
            alternate-background-color: #f4f7fb;
            selection-background-color: #316ac5;
            selection-color: white;
            font-size: 8.5pt;
            border: 1px solid #aeb8c9;
        }
        QHeaderView::section {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f0f3f8, stop:1 #d8dfeb);
            color: #1e2838;
            border: 1px solid #b8c2d2;
            padding: 3px 5px;
            font-weight: 600;
            font-size: 8.5pt;
        }
        QDockWidget::title {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #e3e8f2, stop:1 #ccd4e4);
            padding: 3px 6px;
            border: 1px solid #aab4c6;
            font-weight: 600;
            color: #1e2c42;
        }
        QStatusBar {
            background-color: #e4e8f0;
            border-top: 1px solid #b5bfce;
            font-size: 8.5pt;
        }
        QGroupBox {
            border: 1px solid #b5bfce;
            border-radius: 2px;
            margin-top: 8px;
            padding-top: 6px;
            font-weight: 600;
            color: #213450;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 8px;
            padding: 0 4px;
        }
        QSplitter::handle {
            background-color: #c7ceda;
        }
        QSplitter::handle:hover {
            background-color: #8aa8d6;
        }
    )");
}

} // namespace stud
