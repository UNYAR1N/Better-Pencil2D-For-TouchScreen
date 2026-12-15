#include "layerpanel.h"

#include <QComboBox>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>
#include <QInputDialog>
#include <QApplication>
#include <QTimer>
#include <QMenu>
#include <QMessageBox>
#include <QLineEdit>
#include <QPalette>

#include "paintedicons.h"
#include "editor.h"
#include "scribblearea.h"
#include "layer.h"
#include "layerbitmap.h"
#include "bitmapimage.h"
#include "layermanager.h"
#include "object.h"
#include "layercamera.h"
#include "keyframe.h"

static const int ROW_HEIGHT = 46;          // large enough for fingers
static const int THUMB = 36;

// ---------------------------------------------------------------- list
LayerListWidget::LayerListWidget(QWidget* parent) : QListWidget(parent)
{
    setDragDropMode(QAbstractItemView::InternalMove);
    setDefaultDropAction(Qt::IgnoreAction);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setFrameShape(QFrame::NoFrame);
}

void LayerListWidget::dropEvent(QDropEvent* event)
{
    QListWidgetItem* from = currentItem();
    QModelIndex idx = indexAt(event->pos());
    int to = idx.isValid() ? idx.row() : -1;
    if (from) emit rowDropped(row(from), to);
    event->setDropAction(Qt::IgnoreAction);   // the panel rebuilds itself from the model
    event->accept();
}

// ---------------------------------------------------------------- panel
LayerPanel::LayerPanel(QWidget* parent) : BaseDockWidget(parent)
{
}

static QColor iconColor()
{
    return QApplication::palette().color(QPalette::ButtonText);
}

static QToolButton* flatButton(PaintedIcons::Glyph glyph, const QString& tip, QWidget* parent)
{
    auto* b = new QToolButton(parent);
    b->setIcon(PaintedIcons::icon(glyph, iconColor(), 22));
    b->setIconSize(QSize(22, 22));
    b->setToolTip(tip);
    b->setAutoRaise(true);
    b->setMinimumSize(36, 36);
    return b;
}

void LayerPanel::initUI()
{
    setWindowTitle(tr("Layers"));
    auto* root = new QWidget(this);
    auto* v = new QVBoxLayout(root);
    v->setContentsMargins(6, 6, 6, 6);
    v->setSpacing(6);

    mBlend = new QComboBox(root);
    struct { const char* n; QPainter::CompositionMode m; } modes[] = {
        {"Normal", QPainter::CompositionMode_SourceOver},
        {"Multiply", QPainter::CompositionMode_Multiply},
        {"Screen", QPainter::CompositionMode_Screen},
        {"Overlay", QPainter::CompositionMode_Overlay},
        {"Darken", QPainter::CompositionMode_Darken},
        {"Lighten", QPainter::CompositionMode_Lighten},
        {"Color dodge", QPainter::CompositionMode_ColorDodge},
        {"Color burn", QPainter::CompositionMode_ColorBurn},
        {"Hard light", QPainter::CompositionMode_HardLight},
        {"Soft light", QPainter::CompositionMode_SoftLight},
        {"Difference", QPainter::CompositionMode_Difference},
        {"Exclusion", QPainter::CompositionMode_Exclusion},
        {"Add (plus)", QPainter::CompositionMode_Plus},
    };
    for (auto& m : modes) mBlend->addItem(tr(m.n), static_cast<int>(m.m));
    v->addWidget(mBlend);

    auto* ro = new QHBoxLayout;
    ro->addWidget(new QLabel(tr("Opacity"), root));
    mOpacity = new QSlider(Qt::Horizontal, root);
    mOpacity->setRange(0, 100);
    mOpacity->setValue(100);
    mOpacity->setMinimumHeight(30);
    ro->addWidget(mOpacity, 1);
    mOpacityLabel = new QLabel("100%", root);
    mOpacityLabel->setMinimumWidth(40);
    ro->addWidget(mOpacityLabel);
    v->addLayout(ro);

    auto* bar = new QHBoxLayout;
    auto* addBmp = flatButton(PaintedIcons::Plus, tr("New bitmap layer"), root);
    auto* addVec = flatButton(PaintedIcons::VectorLayer, tr("New vector layer"), root);
    auto* addFolder = flatButton(PaintedIcons::Folder, tr("New folder (groups the current layer)"), root);
    auto* dup = flatButton(PaintedIcons::Duplicate, tr("Duplicate layer"), root);
    mLockButton = flatButton(PaintedIcons::Lock, tr("Lock / unlock layer"), root);
    auto* del = flatButton(PaintedIcons::Trash, tr("Delete layer"), root);
    for (auto* b : {addBmp, addVec, addFolder, dup, mLockButton, del}) bar->addWidget(b);
    bar->addStretch(1);
    v->addLayout(bar);

    auto* bar2 = new QHBoxLayout;
    auto* up = flatButton(PaintedIcons::ArrowUp, tr("Move layer up"), root);
    auto* down = flatButton(PaintedIcons::ArrowDown, tr("Move layer down"), root);
    mAlphaButton = flatButton(PaintedIcons::AlphaLock, tr("Alpha lock (paint only where pixels exist)"), root);
    mClipButton = flatButton(PaintedIcons::Clip, tr("Clip to layer below"), root);
    auto* merge = flatButton(PaintedIcons::MergeDown, tr("Merge down"), root);
    for (auto* b : {up, down, mAlphaButton, mClipButton, merge}) bar2->addWidget(b);
    mAlphaButton->setCheckable(true);
    mClipButton->setCheckable(true);
    mLockButton->setCheckable(true);
    bar2->addStretch(1);
    v->addLayout(bar2);

    mList = new LayerListWidget(root);
    mList->setContextMenuPolicy(Qt::CustomContextMenu);
    v->addWidget(mList, 1);
    mRebuildTimer = new QTimer(this);
    mRebuildTimer->setSingleShot(true);
    mRebuildTimer->setInterval(30);
    connect(mRebuildTimer, &QTimer::timeout, this, &LayerPanel::doRebuild);
    connect(up, &QToolButton::clicked, this, [this]() { onMoveStep(+1); });
    connect(down, &QToolButton::clicked, this, [this]() { onMoveStep(-1); });
    connect(mAlphaButton, &QToolButton::clicked, this, &LayerPanel::onToggleAlphaLock);
    connect(mClipButton, &QToolButton::clicked, this, &LayerPanel::onToggleClip);
    connect(merge, &QToolButton::clicked, this, &LayerPanel::onMergeDown);
    connect(mList, &QListWidget::customContextMenuRequested, this, &LayerPanel::showContextMenu);
    connect(mList, &QListWidget::itemDoubleClicked, this, [this]() { onRename(); });
    setWidget(root);

    connect(addBmp, &QToolButton::clicked, this, &LayerPanel::newBitmapLayer);
    connect(addVec, &QToolButton::clicked, this, &LayerPanel::newVectorLayer);
    connect(addFolder, &QToolButton::clicked, this, &LayerPanel::onAddFolder);
    connect(dup, &QToolButton::clicked, this, &LayerPanel::duplicateLayerClick);
    connect(del, &QToolButton::clicked, this, &LayerPanel::deleteCurrentLayerClick);
    connect(mLockButton, &QToolButton::clicked, this, &LayerPanel::onToggleLock);
    connect(mBlend, QOverload<int>::of(&QComboBox::activated), this, &LayerPanel::onBlendChanged);
    connect(mOpacity, &QSlider::valueChanged, this, &LayerPanel::onOpacityChanged);
    connect(mList, &QListWidget::currentRowChanged, this, &LayerPanel::onRowChanged);
    connect(mList, &LayerListWidget::rowDropped, this, &LayerPanel::onRowDropped);
}

void LayerPanel::updateUI()
{
    if (editor() == nullptr || editor()->object() == nullptr) return;
    if (mSelfChange) { syncControls(); return; }     // selection came from this panel: rows are already right
    rebuild();
}

void LayerPanel::invalidateCanvas()
{
    editor()->getScribbleArea()->onObjectLoaded();
    editor()->updateFrame();
}

QPixmap LayerPanel::makeThumbnail(Layer* layer)
{
    // thumbnail shows the camera frame (what will be exported), not the raw image bounds
    QRectF view(0, 0, 800, 600);
    LayerCamera* cam = editor()->layers()->getCameraLayerBelow(editor()->layers()->currentLayerIndex());
    if (cam == nullptr) cam = static_cast<LayerCamera*>(editor()->layers()->getLastCameraLayer());
    if (cam) view = QRectF(cam->getViewRect());
    if (view.isEmpty()) view = QRectF(0, 0, 800, 600);

    const qreal dpr = qApp->devicePixelRatio();
    const int h = THUMB;
    const int w = qBound(24, qRound(h * view.width() / view.height()), 64);
    QPixmap pm(QSize(w, h) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setClipRect(QRect(0, 0, w, h));
    for (int y = 0; y < h; y += 6)
        for (int x = 0; x < w; x += 6)
            p.fillRect(x, y, 6, 6, ((x + y) / 6) % 2 ? QColor(188, 188, 188) : QColor(236, 236, 236));
    if (layer->type() == Layer::BITMAP)
    {
        auto* bl = static_cast<LayerBitmap*>(layer);
        BitmapImage* img = bl->getLastBitmapImageAtFrame(editor()->currentFrame());
        if (img && !img->image()->isNull())
        {
            const qreal sc = qMin(w / view.width(), h / view.height());
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.translate(w / 2.0, h / 2.0);
            p.scale(sc, sc);
            p.translate(-view.center());
            p.drawImage(img->topLeft(), *img->image());
        }
    }
    else
    {
        p.setPen(QColor(70, 70, 70));
        p.drawText(QRect(0, 0, w, h), Qt::AlignCenter,
                   layer->type() == Layer::VECTOR ? "VEC" : layer->type() == Layer::SOUND ? "SND" : "CAM");
    }
    p.setPen(QColor(90, 90, 96));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRect(0, 0, w - 1, h - 1));
    return pm;
}

QWidget* LayerPanel::makeLayerRow(Layer* layer, int layerIndex, bool inGroup)
{
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(inGroup ? 22 : 4, 2, 4, 2);
    h->setSpacing(6);

    auto* eye = flatButton(layer->visible() ? PaintedIcons::Eye : PaintedIcons::EyeOff, tr("Show / hide"), w);
    connect(eye, &QToolButton::clicked, this, [this, layerIndex]() {
        Layer* l = editor()->object()->getLayer(layerIndex);
        if (!l) return;
        l->switchVisibility();
        editor()->layers()->notifyLayerChanged(l);
        invalidateCanvas();
        rebuild();
    });
    h->addWidget(eye);

    auto* thumb = new QLabel(w);
    QPixmap pm = makeThumbnail(layer);
    thumb->setFixedSize(pm.size() / pm.devicePixelRatio());
    thumb->setPixmap(pm);
    h->addWidget(thumb);

    QString txt = layer->name();
    if (layer->opacity() < 0.995) txt += QString("  (%1%)").arg(qRound(layer->opacity() * 100));
    if (layer->blendMode() != QPainter::CompositionMode_SourceOver) txt += tr("  [blend]");
    if (layer->isClipped()) txt = tr("-> ") + txt;
    if (layer->isAlphaLocked()) txt += tr("  [A]");
    auto* name = new QLabel(txt, w);
    name->setAttribute(Qt::WA_TransparentForMouseEvents);
    h->addWidget(name, 1);

    if (layer->isLocked()) {
        auto* lock = new QLabel(w);
        lock->setPixmap(PaintedIcons::pixmap(PaintedIcons::Lock, iconColor(), 18));
        lock->setAttribute(Qt::WA_TransparentForMouseEvents);
        h->addWidget(lock);
    }
    Q_UNUSED(layerIndex)
    return w;
}

QWidget* LayerPanel::makeGroupRow(int groupId, const QString& name, bool collapsed)
{
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(4, 2, 4, 2);
    auto* arrow = flatButton(collapsed ? PaintedIcons::ChevronRight : PaintedIcons::ChevronDown, tr("Expand / collapse"), w);
    connect(arrow, &QToolButton::clicked, this, [this, groupId]() {
        if (mCollapsed.contains(groupId)) mCollapsed.remove(groupId); else mCollapsed.insert(groupId);
        rebuild();
    });
    h->addWidget(arrow);
    auto* folderIcon = new QLabel(w);
    folderIcon->setPixmap(PaintedIcons::pixmap(PaintedIcons::Folder, iconColor(), 20));
    folderIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    h->addWidget(folderIcon);
    auto* lbl = new QLabel(name, w);
    lbl->setAttribute(Qt::WA_TransparentForMouseEvents);
    lbl->setStyleSheet("font-weight:bold;");
    h->addWidget(lbl, 1);

    // folder eye: toggles all layers inside
    bool anyVisible = false;
    Object* o = editor()->object();
    for (int i = 0; i < o->getLayerCount(); ++i)
        if (o->getLayer(i)->groupId() == groupId && o->getLayer(i)->visible()) anyVisible = true;
    auto* eye = flatButton(anyVisible ? PaintedIcons::Eye : PaintedIcons::EyeOff, tr("Show / hide folder"), w);
    connect(eye, &QToolButton::clicked, this, [this, groupId, anyVisible]() { setGroupVisible(groupId, !anyVisible); });
    h->addWidget(eye);
    return w;
}

void LayerPanel::setGroupVisible(int groupId, bool visible)
{
    Object* o = editor()->object();
    for (int i = 0; i < o->getLayerCount(); ++i)
        if (o->getLayer(i)->groupId() == groupId) o->getLayer(i)->setVisible(visible);
    editor()->getScribbleArea()->onObjectLoaded();
    editor()->updateFrame();
    rebuild();
}

void LayerPanel::rebuild()
{
    if (mRebuildTimer == nullptr) { doRebuild(); return; }
    mRebuildTimer->start();     // coalesce bursts (scrubbing, several signals) and leave the current signal first
}

void LayerPanel::doRebuild()
{
    if (mRebuilding || mList == nullptr || editor() == nullptr || editor()->object() == nullptr) return;
    mRebuilding = true;
    Object* o = editor()->object();
    mList->clear();
    mEntries.clear();

    int current = editor()->layers()->currentLayerIndex();
    int currentRow = -1;
    int lastGroup = -1;
    for (int i = o->getLayerCount() - 1; i >= 0; --i)
    {
        Layer* l = o->getLayer(i);
        int g = l->groupId();
        if (g >= 0 && g != lastGroup)
        {
            Entry e; e.isGroup = true; e.groupId = g;
            mEntries.append(e);
            auto* item = new QListWidgetItem(mList);
            item->setSizeHint(QSize(0, ROW_HEIGHT));
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);   // not selectable / draggable
            mList->setItemWidget(item, makeGroupRow(g, l->groupName(), mCollapsed.contains(g)));
        }
        lastGroup = g;
        if (g >= 0 && mCollapsed.contains(g)) continue;

        Entry e; e.layerIndex = i; e.groupId = g;
        mEntries.append(e);
        auto* item = new QListWidgetItem(mList);
        item->setSizeHint(QSize(0, ROW_HEIGHT));
        mList->setItemWidget(item, makeLayerRow(l, i, g >= 0));
        if (i == current) currentRow = mEntries.size() - 1;
    }
    if (currentRow >= 0) mList->setCurrentRow(currentRow);
    mRebuilding = false;
    syncControls();
}

void LayerPanel::syncControls()
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;
    const bool wasBlocked = mOpacity->blockSignals(true);
    mOpacity->setValue(qRound(l->opacity() * 100));
    mOpacity->blockSignals(wasBlocked);
    mOpacityLabel->setText(QString("%1%").arg(qRound(l->opacity() * 100)));
    int idx = mBlend->findData(static_cast<int>(l->blendMode()));
    mBlend->setCurrentIndex(idx < 0 ? 0 : idx);
    const bool paintable = (l->type() == Layer::BITMAP || l->type() == Layer::VECTOR);
    mBlend->setEnabled(paintable);
    mOpacity->setEnabled(paintable);
    mLockButton->setChecked(l->isLocked());
    mAlphaButton->setChecked(l->isAlphaLocked());
    mAlphaButton->setEnabled(l->type() == Layer::BITMAP);
    mClipButton->setChecked(l->isClipped());
    mClipButton->setEnabled(l->type() == Layer::BITMAP);
}

void LayerPanel::onRowChanged(int row)
{
    if (mRebuilding || row < 0 || row >= mEntries.size()) return;
    const Entry& e = mEntries[row];
    if (e.isGroup) return;
    if (editor()->layers()->currentLayerIndex() == e.layerIndex) { syncControls(); return; }
    mSelfChange = true;
    editor()->layers()->setCurrentLayer(e.layerIndex);
    mSelfChange = false;
    syncControls();
}

void LayerPanel::onBlendChanged(int comboIndex)
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;
    l->setBlendMode(static_cast<QPainter::CompositionMode>(mBlend->itemData(comboIndex).toInt()));
    editor()->layers()->notifyLayerChanged(l);
    invalidateCanvas();
    rebuild();
}

void LayerPanel::onOpacityChanged(int value)
{
    if (mRebuilding) return;
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;
    l->setOpacity(value / 100.0);
    mOpacityLabel->setText(QString("%1%").arg(value));
    editor()->getScribbleArea()->onObjectLoaded();
    editor()->updateFrame();
}

void LayerPanel::onToggleLock()
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;
    l->setLocked(!l->isLocked());
    editor()->layers()->notifyLayerChanged(l);
    rebuild();
}

void LayerPanel::onAddFolder()
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;
    Object* o = editor()->object();
    int maxId = -1;
    for (int i = 0; i < o->getLayerCount(); ++i) maxId = qMax(maxId, o->getLayer(i)->groupId());
    bool ok = false;
    QString name = QInputDialog::getText(this, tr("New folder"), tr("Folder name:"), QLineEdit::Normal,
                                         tr("Folder %1").arg(maxId + 2), &ok);
    if (!ok || name.isEmpty()) return;
    l->setGroupId(maxId + 1);
    l->setGroupName(name);
    rebuild();
}

void LayerPanel::moveLayerTo(int from, int to)
{
    Object* o = editor()->object();
    Layer* moving = o->getLayer(from);
    int pos = from;
    while (pos != to)
    {
        int next = pos < to ? pos + 1 : pos - 1;
        editor()->swapLayers(pos, next);
        if (o->getLayer(next) != moving) break;   // swap refused (e.g. camera constraints)
        pos = next;
    }
    editor()->layers()->setCurrentLayer(moving);
}

void LayerPanel::onRowDropped(int fromRow, int toRow)
{
    if (fromRow < 0 || fromRow >= mEntries.size() || mEntries[fromRow].isGroup) return;
    Object* o = editor()->object();
    const int from = mEntries[fromRow].layerIndex;
    Layer* moving = o->getLayer(from);

    int newGroup = -1; QString newGroupName;
    int dest = 0;
    if (toRow < 0 || toRow >= mEntries.size())
    {
        dest = 0;                       // bottom of the stack, outside any folder
    }
    else
    {
        const Entry& t = mEntries[toRow];
        int targetIdx = -1;
        if (t.isGroup)
        {
            // topmost member of the folder
            for (int i = o->getLayerCount() - 1; i >= 0; --i)
                if (o->getLayer(i)->groupId() == t.groupId) { targetIdx = i; break; }
        }
        else targetIdx = t.layerIndex;
        if (targetIdx < 0) return;
        Layer* tl = o->getLayer(targetIdx);
        newGroup = tl->groupId(); newGroupName = tl->groupName();
        dest = (from < targetIdx) ? targetIdx : targetIdx + 1;   // directly above the target
        if (dest > o->getLayerCount() - 1) dest = o->getLayerCount() - 1;
    }
    const int oldGroup = moving->groupId();
    const QString oldGroupName = moving->groupName();
    moving->setGroupId(newGroup);
    moving->setGroupName(newGroupName);
    moveLayerTo(from, dest);

    // A folder must stay one contiguous block; if the move was refused (camera layer etc.), undo the adoption.
    if (newGroup >= 0)
    {
        int first = -1, last = -1, count = 0;
        for (int i = 0; i < o->getLayerCount(); ++i)
            if (o->getLayer(i)->groupId() == newGroup) { if (first < 0) first = i; last = i; ++count; }
        if (last - first + 1 != count)
        {
            moving->setGroupId(oldGroup);
            moving->setGroupName(oldGroupName);
        }
    }
    editor()->getScribbleArea()->onObjectLoaded();
    editor()->updateFrame();
    rebuild();
}

void LayerPanel::onToggleAlphaLock()
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l || l->type() != Layer::BITMAP) { syncControls(); return; }
    l->setAlphaLocked(!l->isAlphaLocked());
    rebuild();
}

void LayerPanel::onToggleClip()
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l || l->type() != Layer::BITMAP) { syncControls(); return; }
    l->setClipped(!l->isClipped());
    editor()->layers()->notifyLayerChanged(l);
    invalidateCanvas();
    rebuild();
}

void LayerPanel::onRename()
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, tr("Rename layer"), tr("Layer name:"), QLineEdit::Normal, l->name(), &ok);
    if (!ok || name.isEmpty()) return;
    editor()->layers()->renameLayer(l, name);
    rebuild();
}

void LayerPanel::onRemoveFromFolder()
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;
    l->setGroupId(-1);
    l->setGroupName(QString());
    invalidateCanvas();
    rebuild();
}

void LayerPanel::onMoveStep(int direction)
{
    Object* o = editor()->object();
    const int from = editor()->layers()->currentLayerIndex();
    const int to = from + direction;
    if (to < 0 || to >= o->getLayerCount()) return;
    Layer* moving = o->getLayer(from);
    Layer* other = o->getLayer(to);
    if (moving->type() == Layer::CAMERA) return;

    const int oldGroup = moving->groupId();
    const QString oldName = moving->groupName();
    editor()->swapLayers(from, to);
    if (o->getLayer(to) != moving) return;     // refused
    editor()->layers()->setCurrentLayer(moving);

    // keep every folder one contiguous block
    auto contiguous = [o](int g) {
        int first = -1, last = -1, n = 0;
        for (int i = 0; i < o->getLayerCount(); ++i)
            if (o->getLayer(i)->groupId() == g) { if (first < 0) first = i; last = i; ++n; }
        return n == 0 || last - first + 1 == n;
    };
    if (oldGroup >= 0 && !contiguous(oldGroup))
    {
        // stepped out of its folder: the layer now sits next to the folder, not in it
        moving->setGroupId(-1);
        moving->setGroupName(QString());
    }
    const int og = other->groupId();
    if (og >= 0 && og != oldGroup && moving->groupId() < 0)
    {
        // stepped over the border into another folder: adopt it only if it landed strictly inside
        int first = -1, last = -1;
        for (int i = 0; i < o->getLayerCount(); ++i)
            if (o->getLayer(i)->groupId() == og) { if (first < 0) first = i; last = i; }
        if (to > first && to < last) { moving->setGroupId(og); moving->setGroupName(other->groupName()); }
    }
    Q_UNUSED(oldName)
    invalidateCanvas();
    rebuild();
}

void LayerPanel::onMergeDown()
{
    Object* o = editor()->object();
    const int idx = editor()->layers()->currentLayerIndex();
    if (idx <= 0) return;
    Layer* upper = o->getLayer(idx);
    Layer* lower = o->getLayer(idx - 1);
    if (upper->type() != Layer::BITMAP || lower->type() != Layer::BITMAP)
    {
        QMessageBox::information(this, tr("Merge down"), tr("Merge down works between two bitmap layers."));
        return;
    }
    if (QMessageBox::question(this, tr("Merge down"),
            tr("Merge \"%1\" into \"%2\"? This cannot be undone.").arg(upper->name(), lower->name())) != QMessageBox::Yes)
        return;

    auto* up = static_cast<LayerBitmap*>(upper);
    auto* lo = static_cast<LayerBitmap*>(lower);
    QList<int> frames;
    upper->foreachKeyFrame([&frames](KeyFrame* k) { frames.append(k->pos()); });
    const int alpha = qRound(upper->opacity() * 255);
    for (int pos : frames)
    {
        BitmapImage* src = up->getBitmapImageAtFrame(pos);
        if (!src) continue;
        src->loadFile();
        BitmapImage* dst = lo->getBitmapImageAtFrame(pos);
        if (!dst)
        {
            BitmapImage* last = lo->getLastBitmapImageAtFrame(pos);
            BitmapImage* copy = last ? last->clone() : new BitmapImage;
            copy->setPos(pos);
            lo->addKeyFrame(pos, copy);
            dst = lo->getBitmapImageAtFrame(pos);
            if (!dst) continue;
        }
        dst->loadFile();
        BitmapImage tmp = *src;
        if (alpha < 255 && !tmp.image()->isNull())
        {
            QPainter p(tmp.image());
            p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            p.fillRect(tmp.image()->rect(), QColor(0, 0, 0, alpha));
        }
        dst->paste(&tmp, upper->blendMode());
        dst->modification();
    }
    editor()->layers()->deleteLayer(idx);     // the merged layer is gone (no second confirmation)
    invalidateCanvas();
    rebuild();
}

void LayerPanel::showContextMenu(const QPoint& pos)
{
    QListWidgetItem* it = mList->itemAt(pos);
    if (!it) return;
    int row = mList->row(it);
    if (row < 0 || row >= mEntries.size() || mEntries[row].isGroup) return;
    if (editor()->layers()->currentLayerIndex() != mEntries[row].layerIndex)
        editor()->layers()->setCurrentLayer(mEntries[row].layerIndex);
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;

    QMenu menu(this);
    QAction* rename = menu.addAction(tr("Rename..."));
    QAction* dup = menu.addAction(tr("Duplicate"));
    QAction* merge = menu.addAction(tr("Merge down"));
    menu.addSeparator();
    QAction* clip = menu.addAction(tr("Clip to layer below"));
    clip->setCheckable(true); clip->setChecked(l->isClipped());
    QAction* alpha = menu.addAction(tr("Alpha lock"));
    alpha->setCheckable(true); alpha->setChecked(l->isAlphaLocked());
    QAction* lock = menu.addAction(tr("Lock"));
    lock->setCheckable(true); lock->setChecked(l->isLocked());
    menu.addSeparator();
    QAction* up = menu.addAction(tr("Move up"));
    QAction* down = menu.addAction(tr("Move down"));
    QAction* out = l->groupId() >= 0 ? menu.addAction(tr("Remove from folder")) : nullptr;
    menu.addSeparator();
    QAction* del = menu.addAction(tr("Delete"));
    const bool bitmap = l->type() == Layer::BITMAP;
    clip->setEnabled(bitmap); alpha->setEnabled(bitmap); merge->setEnabled(bitmap);

    QAction* r = menu.exec(mList->viewport()->mapToGlobal(pos));
    if (!r) return;
    if (r == rename) onRename();
    else if (r == dup) emit duplicateLayerClick();
    else if (r == merge) onMergeDown();
    else if (r == clip) onToggleClip();
    else if (r == alpha) onToggleAlphaLock();
    else if (r == lock) onToggleLock();
    else if (r == up) onMoveStep(+1);
    else if (r == down) onMoveStep(-1);
    else if (out && r == out) onRemoveFromFolder();
    else if (r == del) emit deleteCurrentLayerClick();
}
