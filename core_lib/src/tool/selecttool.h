/*

Pencil2D - Traditional Animation Software
Copyright (C) 2005-2007 Patrick Corrieri & Pascal Naidon
Copyright (C) 2012-2020 Matthew Chiawen Chang

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; version 2 of the License.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

*/

#ifndef SELECTTOOL_H
#define SELECTTOOL_H

#include "transformtool.h"
#include "movemode.h"
#include "undoredomanager.h"

#include "layer.h"

#include <QRectF>
#include <QPolygonF>
#include <QPainterPath>

class Layer;
class SelectionManager;

class SelectTool : public TransformTool
{
    Q_OBJECT

public:
    explicit SelectTool(QObject* parent = nullptr);

    ToolType type() const override { return SELECT; }

    void loadSettings() override;
    QCursor cursor() override;

    /** How a new selection is drawn: a rectangle, a free hand lasso or a polygon made of clicks. */
    enum class Shape { Rectangle = 0, Lasso = 1, Polygon = 2, Brush = 3 };
    Shape shape() const { return mShape; }

    /** Brush lasso: the painted stroke (this wide, in canvas pixels) becomes the area. */
    int brushWidth() const { return mBrushWidth; }
    void setBrushWidth(int width);
    void setShape(Shape shape);

    /** What a finished lasso does: keep it as a selection, or paint / erase its area right away. */
    enum class Action { Select = 0, Fill = 1, Erase = 2 };
    Action action() const { return mAction; }
    void setAction(Action action);

    void clearToolData() override;

signals:
    void shapeChanged(int shape);

private:
    void pointerDoubleClickEvent(PointerEvent*) override;

    // lasso / free selection
    enum class LassoOp { Replace, Add, Subtract };
    bool lassoApplies(Layer* layer) const;
    void startLasso(const QPointF& pos, Qt::KeyboardModifiers modifiers);
    QPainterPath committedSelectionPath();
    QPainterPath lassoResult(const QPolygonF& points) const;
    void showLassoPath(const QPainterPath& path);
    void finishLasso();
    void cancelLasso();
    QPointF lassoPoint(const QPointF& canvasPos) const;

    Action mAction = Action::Select;
    void applyLassoPaint(const QPainterPath& region);
    QPainterPath regionOf(const QPolygonF& points) const;
    static QPainterPath smoothClosed(const QPolygonF& points);
    static QPainterPath smoothOpen(const QPolygonF& points);
    int minLassoPoints() const { return mShape == Shape::Brush ? 1 : 3; }
    int mBrushWidth = 40;
    Shape mShape = Shape::Rectangle;
    LassoOp mLassoOp = LassoOp::Replace;
    QPainterPath mLassoBase;          // what was selected before this lasso (for add / subtract)
    QPolygonF mLassoPoints;
    bool mLassoDragging = false;      // free hand lasso: mouse is down
    bool mPolygonOpen = false;        // polygon: clicking points
    QPointF mPolygonCursor;

    void pointerPressEvent(PointerEvent*) override;
    void pointerReleaseEvent(PointerEvent*) override;
    void pointerMoveEvent(PointerEvent*) override;

    bool keyPressEvent(QKeyEvent* event) override;

    void manageSelectionOrigin(QPointF currentPoint, QPointF originPoint, Layer::LAYER_TYPE layerType);
    void controlOffsetOrigin(QPointF currentPoint, QPointF anchorPoint, Layer::LAYER_TYPE layerType);

    void beginSelection(Layer* currentLayer, const QPointF& pos);
    void keepSelection(Layer* currentLayer);

    QPointF offsetFromPressPos(const QPointF& pos);

    inline bool isSelectionPointValid(const QPointF& pos) { return mAnchorOriginPoint != pos; }
    bool maybeDeselect(const QPointF& pos);

    // Store selection origin, so we can calculate
    // the selection rectangle in mousePressEvent.
    QPointF mAnchorOriginPoint;
    QPointF mPressPoint;
    MoveMode mMoveMode;
    MoveMode mStartMoveMode = MoveMode::NONE;
    QRectF mSelectionRect;

    QPixmap mCursorPixmap = QPixmap(24, 24);

    SAVESTATE_ID mUndoStateId = 0;
};

#endif
