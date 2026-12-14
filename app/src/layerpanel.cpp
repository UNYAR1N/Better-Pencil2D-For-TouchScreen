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
#include <QPalette>

#include "paintedicons.h"
#include "editor.h"
#include "scribblearea.h"
#include "layer.h"
#include "layerbitmap.h"
#include "bitmapimage.h"
#include "layermanager.h"
#include "object.h"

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

    mList = new LayerListWidget(root);
    v->addWidget(mList, 1);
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
    rebuild();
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
        editor()->getScribbleArea()->onObjectLoaded();
    editor()->updateFrame();
        rebuild();
    });
    h->addWidget(eye);

    auto* thumb = new QLabel(w);
    thumb->setFixedSize(THUMB, THUMB);
    QPixmap pm(THUMB, THUMB);
    // checkerboard
    {
        QPainter p(&pm);
        for (int y = 0; y < THUMB; y += 6)
            for (int x = 0; x < THUMB; x += 6)
                p.fillRect(x, y, 6, 6, ((x + y) / 6) % 2 ? QColor(200, 200, 200) : QColor(245, 245, 245));
        if (layer->type() == Layer::BITMAP) {
            auto* bl = static_cast<LayerBitmap*>(layer);
            BitmapImage* img = bl->getLastBitmapImageAtFrame(editor()->currentFrame());
            if (img && !img->image()->isNull()) {
                QImage s = img->image()->scaled(THUMB, THUMB, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                p.drawImage((THUMB - s.width()) / 2, (THUMB - s.height()) / 2, s);
            }
        } else {
            p.setPen(QColor(90, 90, 90));
            p.drawText(QRect(0, 0, THUMB, THUMB), Qt::AlignCenter,
                       layer->type() == Layer::VECTOR ? "VEC" : layer->type() == Layer::SOUND ? "SND" : "CAM");
        }
    }
    thumb->setPixmap(pm);
    h->addWidget(thumb);

    QString txt = layer->name();
    if (layer->opacity() < 0.995) txt += QString("  (%1%)").arg(qRound(layer->opacity() * 100));
    if (layer->blendMode() != QPainter::CompositionMode_SourceOver) txt += tr("  [blend]");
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
    if (mRebuilding || mList == nullptr) return;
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
}

void LayerPanel::onRowChanged(int row)
{
    if (mRebuilding || row < 0 || row >= mEntries.size()) return;
    const Entry& e = mEntries[row];
    if (e.isGroup) return;
    editor()->layers()->setCurrentLayer(e.layerIndex);
    syncControls();
}

void LayerPanel::onBlendChanged(int comboIndex)
{
    Layer* l = editor()->layers()->currentLayer();
    if (!l) return;
    l->setBlendMode(static_cast<QPainter::CompositionMode>(mBlend->itemData(comboIndex).toInt()));
    editor()->layers()->notifyLayerChanged(l);
    editor()->getScribbleArea()->onObjectLoaded();
    editor()->updateFrame();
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
