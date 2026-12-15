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
#include "selecttool.h"
#include <QSettings>
#include "pointerevent.h"
#include "vectorimage.h"
#include "editor.h"
#include "viewmanager.h"
#include "layervector.h"
#include "scribblearea.h"
#include "layermanager.h"
#include "toolmanager.h"
#include "selectionmanager.h"
#include "undoredomanager.h"
#include "layerbitmap.h"
#include "bitmapimage.h"
#include "colormanager.h"

SelectTool::SelectTool(QObject* parent) : TransformTool(parent)
{
}

void SelectTool::loadSettings()
{
    QSettings pencilSettings(PENCIL2D, PENCIL2D);

    QHash<int, PropertyInfo> info;

    mPropertyUsed[TransformToolProperties::SHOWSELECTIONINFO_ENABLED] = { Layer::BITMAP, Layer::VECTOR };

    info[TransformToolProperties::SHOWSELECTIONINFO_ENABLED] = false;
    toolProperties().insertProperties(info);
    toolProperties().loadFrom(typeName(), pencilSettings);
    mShape = static_cast<Shape>(qBound(0, pencilSettings.value("SelectToolShape", 0).toInt(), 3));
    mBrushWidth = qBound(2, pencilSettings.value("LassoBrushWidth", 40).toInt(), 400);

    if (toolProperties().requireMigration(pencilSettings, ToolProperties::VERSION_1)) {
        toolProperties().setBaseValue(TransformToolProperties::SHOWSELECTIONINFO_ENABLED, pencilSettings.value("ShowSelectionInfo", false).toBool());
    }
}

QCursor SelectTool::cursor()
{
    // Don't update cursor while we're moving the selection
    if (mScribbleArea->isPointerInUse()) { return QCursor(mCursorPixmap); }

    MoveMode mode = mEditor->select()->getMoveMode();

    mCursorPixmap.fill(QColor(255, 255, 255, 0));
    QPainter cursorPainter(&mCursorPixmap);
    cursorPainter.setRenderHint(QPainter::Antialiasing);

    switch(mode)
    {
    case MoveMode::TOPLEFT:
    case MoveMode::BOTTOMRIGHT:
    {
        cursorPainter.drawPixmap(QPoint(6,6),QPixmap("://icons/general/cursor-diagonal-left.svg"));
        break;
    }
    case MoveMode::TOPRIGHT:
    case MoveMode::BOTTOMLEFT:
    {
        cursorPainter.drawPixmap(QPoint(6,6),QPixmap("://icons/general/cursor-diagonal-right.svg"));
        break;
    }
    case MoveMode::MIDDLE:
    {
        cursorPainter.drawPixmap(QPoint(6,6),QPixmap("://icons/general/cursor-move.svg"));
        break;
    }
    case MoveMode::NONE:
        cursorPainter.drawPixmap(QPoint(3,3), QPixmap(":icons/general/cross.png"));
        break;
    default:
        Q_UNREACHABLE();
        break;
    }
    return QCursor(mCursorPixmap);
}

void SelectTool::beginSelection(Layer* currentLayer, const QPointF& pos)
{
    auto selectMan = mEditor->select();

    if (selectMan->somethingSelected() && mMoveMode != MoveMode::NONE) // there is something selected
    {
        if (currentLayer->type() == Layer::VECTOR)
        {
            VectorImage* vectorImage = static_cast<LayerVector*>(currentLayer)->getLastVectorImageAtFrame(mEditor->currentFrame());
            if (vectorImage != nullptr) {
                vectorImage->deselectAll();
            }
        }
        mSelectionRect = mEditor->select()->mapToSelection(mEditor->select()->mySelectionRect()).boundingRect();
    }
    else
    {
        selectMan->setSelection(QRectF(pos.x(), pos.y(), 0, 0), mEditor->layers()->currentLayer()->type() == Layer::BITMAP);
        mAnchorOriginPoint = pos;
    }

    mScribbleArea->updateFrame();
}

void SelectTool::pointerPressEvent(PointerEvent* event)
{
    Layer* currentLayer = mEditor->layers()->currentLayer();
    if (currentLayer == nullptr) return;
    if (!currentLayer->isPaintable()) { return; }
    if (event->button() != Qt::LeftButton) { return; }
    auto selectMan = mEditor->select();

    // polygon selection in progress: every click adds a corner
    if (mPolygonOpen && lassoApplies(currentLayer))
    {
        const QPointF p = lassoPoint(event->canvasPos());
        const qreal closeDistance = 10.0 / qMax<qreal>(0.01, mEditor->view()->scaling());
        if (mLassoPoints.size() >= 3 && QLineF(p, mLassoPoints.first()).length() < closeDistance)
        {
            finishLasso();
        }
        else
        {
            mLassoPoints.append(p);
            mPolygonCursor = p;
            showLassoPath(lassoResult(mLassoPoints));
        }
        mScribbleArea->updateFrame();
        return;
    }

    mUndoStateId = mEditor->undoRedo()->createState(UndoRedoRecordType::KEYFRAME_MODIFY);

    mPressPoint = event->canvasPos();

    if (currentLayer->type() == Layer::BITMAP) {
        mPressPoint = mPressPoint.toPoint();
    }

    selectMan->setMoveModeForAnchorInRange(mPressPoint);
    mMoveMode = selectMan->getMoveMode();
    mStartMoveMode = mMoveMode;

    // start a new lasso unless the person grabs the handles / inside of the current selection
    const bool modifierLasso = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier); // add / subtract always draws
    if (lassoApplies(currentLayer) && (mAction != Action::Select || modifierLasso || !(selectMan->somethingSelected() && mMoveMode != MoveMode::NONE)))
    {
        startLasso(mPressPoint, event->modifiers());
        mScribbleArea->updateFrame();
        return;
    }

    beginSelection(currentLayer, mPressPoint);
}

void SelectTool::pointerMoveEvent(PointerEvent* event)
{
    Layer* currentLayer = mEditor->layers()->currentLayer();
    if (currentLayer == nullptr) { return; }
    if (!currentLayer->isPaintable()) { return; }
    auto selectMan = mEditor->select();

    if (mLassoDragging)
    {
        const QPointF p = lassoPoint(event->canvasPos());
        if (mLassoPoints.isEmpty() || QLineF(mLassoPoints.last(), p).length() >= 1.0)
        {
            mLassoPoints.append(p);
            if (mLassoPoints.size() >= minLassoPoints()) { showLassoPath(lassoResult(mLassoPoints)); }
        }
        mScribbleArea->updateFrame();
        return;
    }
    if (mPolygonOpen)
    {
        mPolygonCursor = lassoPoint(event->canvasPos());
        QPolygonF preview = mLassoPoints;
        preview.append(mPolygonCursor);
        if (preview.size() >= 3) { showLassoPath(lassoResult(preview)); }
        mScribbleArea->updateFrame();
        return;
    }

    QPointF canvasPos = event->canvasPos();

    if (currentLayer->type() == Layer::BITMAP) {
        canvasPos = canvasPos.toPoint();
    }

    selectMan->setMoveModeForAnchorInRange(canvasPos);
    mMoveMode = selectMan->getMoveMode();
    mScribbleArea->updateToolCursor();

    if (mScribbleArea->isPointerInUse())
    {
        controlOffsetOrigin(canvasPos, mAnchorOriginPoint, currentLayer->type());

        if (currentLayer->type() == Layer::VECTOR)
        {
            VectorImage* vectorImage = static_cast<LayerVector*>(currentLayer)->getLastVectorImageAtFrame(mEditor->currentFrame());
            if (vectorImage != nullptr) {
                vectorImage->select(selectMan->mapToSelection(QPolygonF(selectMan->mySelectionRect())).boundingRect());
            }
        }
    }

    mScribbleArea->updateFrame();
}

void SelectTool::pointerReleaseEvent(PointerEvent* event)
{
    Layer* currentLayer = mEditor->layers()->currentLayer();
    if (currentLayer == nullptr) return;
    if (event->button() != Qt::LeftButton) return;

    QPointF canvasPos = event->canvasPos();
    if (currentLayer->type() == Layer::BITMAP) {
        canvasPos = canvasPos.toPoint();
    }

    // free hand lasso: close the shape
    if (mLassoDragging)
    {
        finishLasso();
        return;
    }
    // polygon: the shape stays open until it is closed, the press already added the corner
    if (mPolygonOpen)
    {
        mScribbleArea->updateFrame();
        return;
    }
    // if there's a small very small distance between current and last point
    // discard the selection...
    // TODO: improve by adding a timer to check if the user is deliberately selecting
    if (QLineF(mAnchorOriginPoint, canvasPos).length() < 1.0)
    {
        mEditor->deselectAll();
    }
    else if (maybeDeselect(canvasPos))
    {
        mEditor->deselectAll();
    }
    else
    {
        mSelectionRect = mEditor->select()->mapToSelection(mEditor->select()->mySelectionRect()).boundingRect();
        keepSelection(currentLayer);
    }

    mEditor->undoRedo()->record(mUndoStateId, typeName());

    mStartMoveMode = MoveMode::NONE;
    mMoveMode = MoveMode::NONE;

    mScribbleArea->updateToolCursor();
    mScribbleArea->updateFrame();
}

bool SelectTool::maybeDeselect(const QPointF& pos)
{
    return ((!isSelectionPointValid(pos) && mEditor->select()->getMoveMode() == MoveMode::NONE)
            || !mEditor->select()->mySelectionRect().isValid());
}

/**
 * @brief SelectTool::keepSelection
 * Keep selection rect and normalize if invalid
 */
void SelectTool::keepSelection(Layer* currentLayer)
{
    if (currentLayer->type() == Layer::VECTOR)
    {
        VectorImage* vectorImage = static_cast<LayerVector*>(currentLayer)->getLastVectorImageAtFrame(mEditor->currentFrame());
        if (vectorImage == nullptr) { return; }
        auto selectMan = mEditor->select();
        selectMan->setSelection(vectorImage->getSelectionRect(), false);
    }
}

void SelectTool::controlOffsetOrigin(QPointF currentPoint, QPointF anchorPoint, Layer::LAYER_TYPE layerType)
{
    if (mStartMoveMode != MoveMode::NONE) {
        QRectF newSelection = mSelectionRect;

        QPointF offset = offsetFromPressPos(currentPoint);
        if (mStartMoveMode == MoveMode::TOPLEFT) {
            newSelection.adjust(offset.x(), offset.y(), 0, 0);
        } else if (mStartMoveMode == MoveMode::TOPRIGHT) {
            newSelection.adjust(0, offset.y(), offset.x(), 0);
        } else if (mStartMoveMode == MoveMode::BOTTOMRIGHT) {
            newSelection.adjust(0, 0, offset.x(), offset.y());
        } else if (mStartMoveMode == MoveMode::BOTTOMLEFT) {
            newSelection.adjust(offset.x(), 0, 0, offset.y());
        } else {
            newSelection.translate(offset.x(), offset.y());
        }

        newSelection = newSelection.normalized();
        if (newSelection.isValid()) {
            mEditor->select()->setSelection(newSelection, layerType == Layer::BITMAP);
        }
    } else {
        manageSelectionOrigin(currentPoint, anchorPoint, layerType);
    }
}

/**
 * @brief SelectTool::manageSelectionOrigin
 * switches anchor point when crossing threshold
 */
void SelectTool::manageSelectionOrigin(QPointF currentPoint, QPointF originPoint, Layer::LAYER_TYPE layerType)
{
    qreal mouseX = currentPoint.x();
    qreal mouseY = currentPoint.y();

    QRectF selectRect = mSelectionRect;

    if (mouseX <= originPoint.x())
    {
        selectRect.setLeft(mouseX);
        selectRect.setRight(originPoint.x());
    }
    else
    {
        selectRect.setLeft(originPoint.x());
        selectRect.setRight(mouseX);
    }

    if (mouseY <= originPoint.y())
    {
        selectRect.setTop(mouseY);
        selectRect.setBottom(originPoint.y());
    }
    else
    {
        selectRect.setTop(originPoint.y());
        selectRect.setBottom(mouseY);
    }

    if (selectRect.width() <= 0) {
        selectRect.setWidth(1);
    }
    if (selectRect.height() <= 0) {
        selectRect.setHeight(1);
    }
    editor()->select()->setSelection(selectRect, layerType == Layer::BITMAP);
}

bool SelectTool::keyPressEvent(QKeyEvent* event)
{
    switch (event->key())
    {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (mPolygonOpen && mLassoPoints.size() >= 3) { finishLasso(); mScribbleArea->updateFrame(); return true; }
        break;
    case Qt::Key_Escape:
        if (mPolygonOpen || mLassoDragging) { cancelLasso(); mScribbleArea->updateFrame(); return true; }
        break;
    case Qt::Key_Alt:
        if (mEditor->tools()->setTemporaryTool(MOVE, {}, Qt::AltModifier))
        {
            return true;
        }
        break;
    default:
        break;
    }

    // Follow the generic behavior anyway
    return TransformTool::keyPressEvent(event);
}

QPointF SelectTool::offsetFromPressPos(const QPointF& pos)
{
    return pos - mPressPoint;
}

// ---------------------------------------------------------------------------
// Lasso / free selection

void SelectTool::setShape(Shape shape)
{
    if (mShape == shape) { return; }
    cancelLasso();
    mShape = shape;
    QSettings pencilSettings(PENCIL2D, PENCIL2D);
    pencilSettings.setValue("SelectToolShape", static_cast<int>(shape));
    emit shapeChanged(static_cast<int>(shape));
}

void SelectTool::setBrushWidth(int width)
{
    mBrushWidth = qBound(2, width, 400);
    QSettings pencilSettings(PENCIL2D, PENCIL2D);
    pencilSettings.setValue("LassoBrushWidth", mBrushWidth);
}

static QPointF midPoint(const QPointF& a, const QPointF& b) { return (a + b) / 2.0; }

QPainterPath SelectTool::smoothClosed(const QPolygonF& pts)
{
    QPainterPath path;
    const int n = pts.size();
    if (n < 3) { path.addPolygon(pts); path.closeSubpath(); return path; }
    // quadratic curves through the mid points: removes the hand jitter without moving the shape
    path.moveTo(midPoint(pts[n - 1], pts[0]));
    for (int i = 0; i < n; ++i)
    {
        path.quadTo(pts[i], midPoint(pts[i], pts[(i + 1) % n]));
    }
    path.closeSubpath();
    return path;
}

QPainterPath SelectTool::smoothOpen(const QPolygonF& pts)
{
    QPainterPath path;
    const int n = pts.size();
    if (n == 0) { return path; }
    path.moveTo(pts[0]);
    if (n == 1) { path.lineTo(pts[0] + QPointF(0.01, 0)); return path; }
    if (n == 2) { path.lineTo(pts[1]); return path; }
    path.lineTo(midPoint(pts[0], pts[1]));
    for (int i = 1; i < n - 1; ++i) { path.quadTo(pts[i], midPoint(pts[i], pts[i + 1])); }
    path.lineTo(pts[n - 1]);
    return path;
}

QPainterPath SelectTool::regionOf(const QPolygonF& points) const
{
    QPainterPath region;
    region.setFillRule(Qt::WindingFill);
    if (mShape == Shape::Brush)
    {
        QPainterPathStroker stroker;
        stroker.setWidth(mBrushWidth);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        region = stroker.createStroke(smoothOpen(points));
    }
    else if (mShape == Shape::Lasso)
    {
        region = smoothClosed(points);
    }
    else
    {
        region.addPolygon(points);
        region.closeSubpath();
    }
    return region;
}

void SelectTool::setAction(Action action)
{
    if (mAction == action) { return; }
    cancelLasso();
    mAction = action;
    if (action != Action::Select && mShape == Shape::Rectangle)
    {
        setShape(Shape::Lasso);          // painting needs a free shape; this also emits shapeChanged
        return;
    }
    emit shapeChanged(static_cast<int>(mShape));
}

void SelectTool::applyLassoPaint(const QPainterPath& region)
{
    Layer* layer = mEditor->layers()->currentLayer();
    if (layer == nullptr || layer->type() != Layer::BITMAP || !layer->isPaintable()) { return; }
    auto* bitmapLayer = static_cast<LayerBitmap*>(layer);
    const int frame = mEditor->currentFrame();

    if (mAction == Action::Fill) { mScribbleArea->handleDrawingOnEmptyFrame(); }
    BitmapImage* image = bitmapLayer->getLastBitmapImageAtFrame(frame);
    if (image == nullptr) { return; }

    QPainterPath path = region;
    path.setFillRule(Qt::WindingFill);

    const auto saveState = mEditor->undoRedo()->createState(UndoRedoRecordType::KEYFRAME_MODIFY);
    mEditor->backup(mEditor->layers()->currentLayerIndex(), frame, typeName());   // legacy undo system
    if (mAction == Action::Fill)
    {
        image->drawPath(path, QPen(Qt::NoPen), QBrush(mEditor->color()->frontColor()),
                        layer->isAlphaLocked() ? QPainter::CompositionMode_SourceAtop : QPainter::CompositionMode_SourceOver, true);
    }
    else
    {
        image->drawPath(path, QPen(Qt::NoPen), QBrush(Qt::black),
                        QPainter::CompositionMode_Clear, true);
    }
    mEditor->undoRedo()->record(saveState, typeName());
    mEditor->setModified(mEditor->layers()->currentLayerIndex(), frame);
}

void SelectTool::clearToolData()
{
    cancelLasso();
}

bool SelectTool::lassoApplies(Layer* layer) const
{
    // the free shape works on bitmap layers; vector layers keep the rectangle
    return mShape != Shape::Rectangle && layer != nullptr && layer->type() == Layer::BITMAP;
}

QPointF SelectTool::lassoPoint(const QPointF& canvasPos) const
{
    if (mAction != Action::Select || mShape == Shape::Brush) { return canvasPos; }   // painting keeps sub pixel accuracy
    return canvasPos.toPoint(); // selection: whole pixels
}

QPainterPath SelectTool::committedSelectionPath()
{
    auto selectMan = mEditor->select();
    if (!selectMan->somethingSelected() || selectMan->mySelectionRect().isEmpty()) { return QPainterPath(); }

    QPainterPath path;
    if (selectMan->hasMask()) { path = selectMan->selectionMask(); }
    else { path.addRect(selectMan->mySelectionRect()); }

    const QTransform transform = selectMan->selectionTransform();
    if (!transform.isIdentity())
    {
        // bake a pending move/scale/rotate into the pixels first
        mScribbleArea->applyTransformedSelection();
        path = transform.map(path);
    }
    return path;
}

void SelectTool::startLasso(const QPointF& pos, Qt::KeyboardModifiers modifiers)
{
    if (mAction != Action::Select) { modifiers = Qt::NoModifier; }   // fill / erase always start fresh
    mLassoOp = (modifiers & Qt::ControlModifier) ? LassoOp::Subtract
             : (modifiers & Qt::ShiftModifier)   ? LassoOp::Add
                                                 : LassoOp::Replace;

    const QPainterPath previous = committedSelectionPath();
    mLassoBase = (mLassoOp == LassoOp::Replace) ? QPainterPath() : previous;
    mLassoPoints.clear();
    mLassoPoints.append(pos);

    if (mShape == Shape::Lasso || mShape == Shape::Brush) { mLassoDragging = true; }
    else { mPolygonOpen = true; mPolygonCursor = pos; }

    if (mLassoOp == LassoOp::Replace)
    {
        mEditor->deselectAll();
    }
}

QPainterPath SelectTool::lassoResult(const QPolygonF& points) const
{
    QPainterPath shape = regionOf(points);

    QPainterPath result;
    switch (mLassoOp)
    {
    case LassoOp::Add:      result = mLassoBase.united(shape); break;
    case LassoOp::Subtract: result = mLassoBase.subtracted(shape); break;
    default:                result = shape; break;
    }
    return result.simplified();
}

void SelectTool::showLassoPath(const QPainterPath& path)
{
    auto selectMan = mEditor->select();
    const QRect bounds = path.boundingRect().toAlignedRect();
    if (path.isEmpty() || bounds.width() < 1 || bounds.height() < 1)
    {
        selectMan->resetSelectionProperties();
        return;
    }
    selectMan->setSelection(bounds, true);
    selectMan->setSelectionMask(path);
}

void SelectTool::finishLasso()
{
    const QPolygonF points = mLassoPoints;
    const bool wasOpen = mLassoDragging || mPolygonOpen;
    mLassoDragging = false;
    mPolygonOpen = false;
    mLassoPoints.clear();
    if (!wasOpen) { return; }

    if (mAction != Action::Select)
    {
        mEditor->deselectAll();          // the preview outline goes away, nothing stays selected
        if (points.size() >= minLassoPoints()) { applyLassoPaint(regionOf(points)); }
        mStartMoveMode = MoveMode::NONE;
        mMoveMode = MoveMode::NONE;
        mScribbleArea->updateToolCursor();
        mScribbleArea->updateFrame();
        return;
    }

    if (points.size() < minLassoPoints())
    {
        // just a click: nothing new selected, keep what was there for add / subtract
        if (mLassoOp == LassoOp::Replace) { mEditor->deselectAll(); }
        else { showLassoPath(mLassoBase); }
    }
    else
    {
        showLassoPath(lassoResult(points));
    }

    mEditor->undoRedo()->record(mUndoStateId, typeName());
    mStartMoveMode = MoveMode::NONE;
    mMoveMode = MoveMode::NONE;
    mScribbleArea->updateToolCursor();
    mScribbleArea->updateFrame();
}

void SelectTool::cancelLasso()
{
    if (!mLassoDragging && !mPolygonOpen) { return; }
    mLassoDragging = false;
    mPolygonOpen = false;
    mLassoPoints.clear();
    // go back to what was selected before
    if (mLassoBase.isEmpty()) { mEditor->deselectAll(); }
    else { showLassoPath(mLassoBase); }
}

void SelectTool::pointerDoubleClickEvent(PointerEvent* event)
{
    if (mPolygonOpen && mLassoPoints.size() >= 3)
    {
        finishLasso();
        mScribbleArea->updateFrame();
        return;
    }
    TransformTool::pointerDoubleClickEvent(event);
}
