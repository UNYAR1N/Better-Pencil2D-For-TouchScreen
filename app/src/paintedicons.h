#ifndef PAINTEDICONS_H
#define PAINTEDICONS_H

#include <QIcon>
#include <QColor>

/** Small vector icons drawn with QPainter, so the UI never depends on emoji or special font glyphs. */
namespace PaintedIcons
{
    enum Glyph {
        Plus, VectorLayer, Folder, Duplicate, Lock, Trash,
        Eye, EyeOff, ChevronRight, ChevronDown, Lasso, Polygon, LassoFill, LassoErase,
        AlphaLock, Clip, MergeDown, ArrowUp, ArrowDown, Select, BrushShape
    };

    QPixmap pixmap(Glyph glyph, const QColor& color, int size);
    QIcon icon(Glyph glyph, const QColor& color, int size = 24);
}

#endif
