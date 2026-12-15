#include "paintedicons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace PaintedIcons
{

QPixmap pixmap(Glyph g, const QColor& color, int size)
{
    const qreal dpr = 2.0;
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);          // design grid: 24 x 24
    QPen pen(color, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (g)
    {
    case Plus:
        p.drawLine(QPointF(12, 5), QPointF(12, 19));
        p.drawLine(QPointF(5, 12), QPointF(19, 12));
        break;

    case VectorLayer: {
        QPainterPath c;
        c.moveTo(4, 18);
        c.cubicTo(8, 2, 16, 22, 20, 6);
        p.drawPath(c);
        p.setBrush(color);
        p.drawRect(QRectF(2.5, 16.5, 3, 3));
        p.drawRect(QRectF(18.5, 4.5, 3, 3));
        break;
    }
    case Folder: {
        QPainterPath f;
        f.moveTo(3, 7);
        f.lineTo(9, 7);
        f.lineTo(11, 9);
        f.lineTo(21, 9);
        f.lineTo(21, 19);
        f.lineTo(3, 19);
        f.closeSubpath();
        p.drawPath(f);
        break;
    }
    case Duplicate:
        p.drawRoundedRect(QRectF(8, 8, 12, 12), 2, 2);
        p.drawRoundedRect(QRectF(4, 4, 12, 12), 2, 2);
        break;

    case Lock: {
        p.drawRoundedRect(QRectF(5, 11, 14, 10), 2, 2);
        QPainterPath s;
        s.moveTo(8, 11);
        s.lineTo(8, 8);
        s.arcTo(QRectF(8, 3, 8, 10), 180, -180);
        s.lineTo(16, 11);
        p.drawPath(s);
        break;
    }
    case AlphaLock:
        p.drawRect(QRectF(4, 4, 16, 16));
        p.drawLine(QPointF(4, 12), QPointF(20, 12));
        p.drawLine(QPointF(12, 4), QPointF(12, 20));
        break;
    case Clip: {
        p.drawRect(QRectF(4, 13, 16, 7));
        QPainterPath a;
        a.moveTo(8, 4); a.lineTo(8, 9); a.lineTo(15, 9);
        p.drawPath(a);
        p.drawLine(QPointF(13, 7), QPointF(15, 9));
        p.drawLine(QPointF(13, 11), QPointF(15, 9));
        break;
    }
    case MergeDown:
        p.drawRect(QRectF(4, 3, 16, 6));
        p.drawRect(QRectF(4, 15, 16, 6));
        p.drawLine(QPointF(12, 10), QPointF(12, 14));
        p.drawLine(QPointF(9, 12), QPointF(12, 14));
        p.drawLine(QPointF(15, 12), QPointF(12, 14));
        break;
    case ArrowUp:
        p.drawLine(QPointF(12, 20), QPointF(12, 5));
        p.drawLine(QPointF(6, 11), QPointF(12, 5));
        p.drawLine(QPointF(18, 11), QPointF(12, 5));
        break;
    case ArrowDown:
        p.drawLine(QPointF(12, 4), QPointF(12, 19));
        p.drawLine(QPointF(6, 13), QPointF(12, 19));
        p.drawLine(QPointF(18, 13), QPointF(12, 19));
        break;
    case Select: {
        QPen dp = p.pen();
        dp.setStyle(Qt::DashLine);
        p.setPen(dp);
        p.drawRect(QRectF(4, 5, 16, 14));
        break;
    }
    case Trash:
        p.drawLine(QPointF(4, 7), QPointF(20, 7));
        p.drawLine(QPointF(9, 7), QPointF(9, 4));
        p.drawLine(QPointF(9, 4), QPointF(15, 4));
        p.drawLine(QPointF(15, 4), QPointF(15, 7));
        p.drawRect(QRectF(6, 7, 12, 13));
        p.drawLine(QPointF(10, 10), QPointF(10, 17));
        p.drawLine(QPointF(14, 10), QPointF(14, 17));
        break;

    case Eye:
    case EyeOff: {
        QPainterPath e;
        e.moveTo(2, 12);
        e.quadTo(12, 2, 22, 12);
        e.quadTo(12, 22, 2, 12);
        p.drawPath(e);
        p.setBrush(color);
        p.drawEllipse(QPointF(12, 12), 3.2, 3.2);
        if (g == EyeOff) {
            p.setBrush(Qt::NoBrush);
            p.drawLine(QPointF(4, 20), QPointF(20, 4));
        }
        break;
    }
    case ChevronRight: {
        QPolygonF poly; poly << QPointF(9, 5) << QPointF(16, 12) << QPointF(9, 19);
        p.drawPolyline(poly);
        break;
    }
    case ChevronDown: {
        QPolygonF poly; poly << QPointF(5, 9) << QPointF(12, 16) << QPointF(19, 9);
        p.drawPolyline(poly);
        break;
    }
    case Lasso: {
        QPen dash(color, 1.9, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
        dash.setDashPattern({2.2, 2.0});
        p.setPen(dash);
        QPainterPath l;
        l.moveTo(12, 4);
        l.cubicTo(20, 3, 23, 11, 15, 14);
        l.cubicTo(11, 16, 12, 18, 14, 19);
        l.cubicTo(7, 20, 2, 15, 3, 10);
        l.cubicTo(4, 6, 8, 4, 12, 4);
        p.drawPath(l);
        break;
    }
    case LassoFill:
    case LassoErase: {
        QPainterPath l;
        l.moveTo(12, 4);
        l.cubicTo(20, 3, 23, 11, 15, 14);
        l.cubicTo(11, 16, 12, 18, 14, 19);
        l.cubicTo(7, 20, 2, 15, 3, 10);
        l.cubicTo(4, 6, 8, 4, 12, 4);
        if (g == LassoFill)
        {
            QColor fill = color; fill.setAlpha(150);
            p.setBrush(fill);
            p.drawPath(l);
        }
        else
        {
            QPen dash(color, 1.9, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
            dash.setDashPattern({2.2, 2.0});
            p.setPen(dash);
            p.drawPath(l);
            p.setPen(QPen(color, 1.9, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(8, 8), QPointF(16, 15));
            p.drawLine(QPointF(16, 8), QPointF(8, 15));
        }
        break;
    }
    case BrushShape: {
        QPen thick(color, 6.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(thick);
        QPainterPath bp;
        bp.moveTo(5, 17);
        bp.cubicTo(8, 5, 13, 20, 19, 7);
        p.drawPath(bp);
        break;
    }
    case Polygon: {
        QPen dash(color, 1.9, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
        dash.setDashPattern({2.2, 2.0});
        p.setPen(dash);
        QPolygonF poly;
        poly << QPointF(4, 8) << QPointF(13, 3) << QPointF(21, 11) << QPointF(16, 20) << QPointF(6, 18);
        p.drawPolygon(poly);
        break;
    }
    }
    return pm;
}

QIcon icon(Glyph g, const QColor& color, int size)
{
    return QIcon(pixmap(g, color, size));
}

}
