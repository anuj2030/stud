#pragma once

#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>

namespace stud::icons {

inline QIcon makeIcon(const char* kind) {
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor navy(32, 66, 118);
    const QColor blue(46, 112, 194);
    const QColor red(196, 48, 42);
    const QColor green(34, 138, 66);
    const QColor amber(214, 146, 20);
    const QColor gray(96, 108, 124);

    const QString k = QString::fromLatin1(kind);
    if (k == "new") {
        p.setPen(QPen(gray, 1.5));
        p.setBrush(Qt::white);
        p.drawRect(5, 3, 14, 18);
        p.setPen(QPen(blue, 1.5));
        p.drawLine(8, 8, 16, 8);
        p.drawLine(8, 12, 16, 12);
    } else if (k == "open") {
        p.setPen(QPen(QColor(156, 118, 28), 1.4));
        p.setBrush(QColor(246, 212, 108));
        p.drawPolygon(QPolygonF{{3, 8}, {9, 8}, {11, 10}, {21, 10}, {21, 19}, {3, 19}});
    } else if (k == "save") {
        p.setPen(QPen(navy, 1.4));
        p.setBrush(blue);
        p.drawRect(4, 3, 16, 18);
        p.setBrush(Qt::white);
        p.drawRect(7, 4, 10, 6);
        p.drawRect(7, 13, 10, 7);
    } else if (k == "std") {
        p.setPen(QPen(navy, 1.4));
        p.setBrush(QColor(248, 250, 255));
        p.drawRect(3, 3, 18, 18);
        p.setPen(QPen(blue, 1.5));
        p.drawLine(6, 7, 18, 7);
        p.setPen(QPen(green, 1.5));
        p.drawLine(6, 11, 15, 11);
        p.setPen(QPen(red, 1.5));
        p.drawLine(6, 15, 17, 15);
    } else if (k == "run") {
        p.setPen(QPen(green.darker(120), 1.4));
        p.setBrush(green);
        p.drawPolygon(QPolygonF{{6, 4}, {20, 12}, {6, 20}});
    } else if (k == "iso") {
        p.setPen(QPen(navy, 1.5));
        p.drawPolygon(QPolygonF{{12, 3}, {20, 8}, {20, 16}, {12, 21}, {4, 16}, {4, 8}});
        p.drawLine(12, 3, 12, 12);
        p.drawLine(4, 8, 12, 12);
        p.drawLine(20, 8, 12, 12);
        p.drawLine(12, 12, 12, 21);
    } else if (k == "front") {
        p.setPen(QPen(navy, 1.6));
        p.setBrush(QColor(196, 218, 246));
        p.drawRect(5, 5, 14, 14);
        p.setPen(red);
        p.drawText(QRect(5, 5, 14, 14), Qt::AlignCenter, "Z");
    } else if (k == "side") {
        p.setPen(QPen(navy, 1.6));
        p.setBrush(QColor(196, 232, 208));
        p.drawRect(5, 5, 14, 14);
        p.setPen(green.darker(120));
        p.drawText(QRect(5, 5, 14, 14), Qt::AlignCenter, "X");
    } else if (k == "top") {
        p.setPen(QPen(navy, 1.6));
        p.setBrush(QColor(246, 224, 188));
        p.drawRect(5, 5, 14, 14);
        p.setPen(amber.darker(130));
        p.drawText(QRect(5, 5, 14, 14), Qt::AlignCenter, "Y");
    } else if (k == "fit") {
        p.setPen(QPen(navy, 1.7));
        p.drawLine(4, 8, 4, 4); p.drawLine(4, 4, 8, 4);
        p.drawLine(20, 8, 20, 4); p.drawLine(20, 4, 16, 4);
        p.drawLine(4, 16, 4, 20); p.drawLine(4, 20, 8, 20);
        p.drawLine(20, 16, 20, 20); p.drawLine(20, 20, 16, 20);
        p.setBrush(blue);
        p.drawRect(9, 9, 6, 6);
    } else if (k == "solid") {
        p.setPen(QPen(navy, 1.2));
        p.setBrush(QColor(106, 152, 204));
        p.drawPolygon(QPolygonF{{4, 9}, {12, 5}, {20, 9}, {12, 13}});
        p.setBrush(QColor(72, 114, 166));
        p.drawPolygon(QPolygonF{{4, 9}, {12, 13}, {12, 20}, {4, 16}});
        p.setBrush(QColor(142, 180, 224));
        p.drawPolygon(QPolygonF{{12, 13}, {20, 9}, {20, 16}, {12, 20}});
    } else if (k == "deform") {
        p.setPen(QPen(gray, 1.3, Qt::DashLine));
        p.drawLine(4, 18, 4, 6);
        p.drawLine(20, 18, 20, 6);
        p.drawLine(4, 6, 20, 6);
        p.setPen(QPen(blue, 2.0));
        p.drawLine(4, 18, 7, 6);
        p.drawLine(20, 18, 22, 6);
        p.drawLine(7, 6, 22, 6);
    } else if (k == "bmd") {
        p.setPen(QPen(gray, 1.4));
        p.drawLine(3, 10, 21, 10);
        p.setPen(QPen(red, 1.6));
        p.setBrush(QColor(220, 72, 60, 110));
        p.drawPolygon(QPolygonF{{3, 10}, {3, 6}, {12, 18}, {21, 6}, {21, 10}});
    } else if (k == "sfd") {
        p.setPen(QPen(gray, 1.4));
        p.drawLine(3, 12, 21, 12);
        p.setPen(QPen(green, 1.6));
        p.setBrush(QColor(40, 152, 82, 110));
        p.drawPolygon(QPolygonF{{3, 12}, {3, 5}, {12, 12}, {21, 19}, {21, 12}});
    } else if (k == "unity") {
        p.setPen(Qt::NoPen);
        p.setBrush(green); p.drawRect(3, 5, 6, 14);
        p.setBrush(amber); p.drawRect(9, 5, 6, 14);
        p.setBrush(red);   p.drawRect(15, 5, 6, 14);
        p.setPen(QPen(navy, 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(3, 5, 18, 14);
    } else if (k == "loads") {
        p.setPen(QPen(green, 2.0));
        p.drawLine(7, 4, 7, 17);
        p.drawLine(12, 4, 12, 17);
        p.drawLine(17, 4, 17, 17);
        p.drawLine(7, 4, 17, 4);
        p.setPen(QPen(navy, 2.0));
        p.drawLine(3, 19, 21, 19);
    } else if (k == "support") {
        p.setPen(QPen(navy, 1.5));
        p.setBrush(QColor(110, 134, 168));
        p.drawPolygon(QPolygonF{{12, 5}, {5, 17}, {19, 17}});
        p.drawLine(3, 19, 21, 19);
    } else if (k == "footing") {
        p.setPen(QPen(navy, 1.3));
        p.setBrush(QColor(156, 166, 178));
        p.drawRect(10, 4, 4, 9);
        p.setBrush(QColor(186, 194, 204));
        p.drawRect(3, 13, 18, 6);
        p.setPen(QPen(red, 1.4));
        p.drawLine(5, 17, 19, 17);
    } else if (k == "cursor") {
        p.setPen(QPen(navy, 1.3));
        p.setBrush(Qt::white);
        p.drawPolygon(QPolygonF{{6, 4}, {6, 18}, {10, 14}, {14, 20}, {16, 19}, {12, 13}, {18, 13}});
    } else if (k == "node") {
        p.setPen(QPen(navy, 1.4));
        p.setBrush(red);
        p.drawEllipse(8, 8, 8, 8);
    } else if (k == "beam") {
        p.setPen(QPen(blue, 3.0));
        p.drawLine(4, 18, 20, 6);
        p.setPen(QPen(navy, 1.0));
        p.setBrush(Qt::black);
        p.drawEllipse(3, 16, 4, 4);
        p.drawEllipse(17, 4, 4, 4);
    } else if (k == "labels") {
        p.setPen(navy);
        QFont f("Sans", 9, QFont::Bold);
        p.setFont(f);
        p.drawText(QRect(2, 2, 20, 20), Qt::AlignCenter, "12");
    } else if (k == "ref") {
        p.setPen(blue);
        QFont f("Sans", 8, QFont::Bold);
        p.setFont(f);
        p.drawText(QRect(1, 2, 22, 20), Qt::AlignCenter, "R1");
    } else if (k == "geom") {
        p.setPen(QPen(navy, 1.3));
        p.setBrush(Qt::white);
        p.drawPolygon(QPolygonF{{4, 3}, {4, 15}, {7, 12}, {10, 17}, {12, 16}, {9, 11}, {13, 11}});
        p.setPen(QPen(blue, 2.0));
        p.drawLine(14, 19, 21, 7);
        p.setBrush(red);
        p.drawEllipse(12, 17, 4, 4);
    } else if (k == "orbit") {
        p.setPen(QPen(navy, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(4, 7, 16, 10);
        p.setPen(QPen(blue, 1.5));
        p.drawArc(7, 3, 10, 18, 0, 180 * 16);
        p.setBrush(red);
        p.drawEllipse(10, 10, 4, 4);
    } else if (k == "trash") {
        p.setPen(QPen(red.darker(120), 1.4));
        p.setBrush(QColor(246, 200, 200));
        p.drawRect(6, 7, 12, 13);
        p.drawLine(4, 6, 20, 6);
        p.drawRect(9, 3, 6, 3);
        p.drawLine(10, 10, 10, 17);
        p.drawLine(14, 10, 14, 17);
    } else if (k == "assign") {
        p.setPen(QPen(green.darker(120), 1.5));
        p.setBrush(QColor(186, 236, 196));
        p.drawPolygon(QPolygonF{{5, 4}, {5, 19}, {10, 15}, {14, 21}, {16, 19}, {12, 13}, {18, 13}});
    } else if (k == "undo") {
        p.setPen(QPen(blue, 2.2));
        p.setBrush(Qt::NoBrush);
        p.drawArc(6, 7, 14, 12, 0, 160 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(blue);
        p.drawPolygon(QPolygonF{{3, 12}, {10, 7}, {10, 16}});
    } else if (k == "redo") {
        p.setPen(QPen(blue, 2.2));
        p.setBrush(Qt::NoBrush);
        p.drawArc(4, 7, 14, 12, 20 * 16, 160 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(blue);
        p.drawPolygon(QPolygonF{{21, 12}, {14, 7}, {14, 16}});
    }

    p.end();
    return QIcon(pm);
}

} // namespace stud::icons
