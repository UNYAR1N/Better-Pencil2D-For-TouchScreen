#include "brushpanel.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QtMath>
#include <QSlider>
#include <QVBoxLayout>

#include <QCheckBox>
#include <QColorDialog>
#include <QPushButton>

#include "brushengine.h"
#include "brushmanagerdialog.h"
#include "editor.h"
#include "stroketool.h"
#include "toolmanager.h"
#include "toolproperties.h"

static const QSize PREVIEW(190, 46);

BrushPanel::BrushPanel(QWidget* parent) : BaseDockWidget(parent)
{
}

static QSlider* makeSlider(int lo, int hi, QWidget* parent)
{
    auto* s = new QSlider(Qt::Horizontal, parent);
    s->setRange(lo, hi);
    s->setMinimumHeight(30);
    return s;
}

void BrushPanel::initUI()
{
    setWindowTitle(tr("Brushes"));
    fillPresets();

    auto* root = new QWidget(this);
    auto* v = new QVBoxLayout(root);
    v->setContentsMargins(6, 6, 6, 6);
    v->setSpacing(4);

    auto addRow = [&](const QString& name, QSlider*& s, QLabel*& l, int lo, int hi) {
        auto* h = new QHBoxLayout;
        auto* n = new QLabel(name, root);
        n->setMinimumWidth(62);
        h->addWidget(n);
        s = makeSlider(lo, hi, root);
        h->addWidget(s, 1);
        l = new QLabel("0", root);
        l->setMinimumWidth(34);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        h->addWidget(l);
        v->addLayout(h);
    };
    addRow(tr("Size"), mSize, mSizeLabel, 1, 200);
    addRow(tr("Softness"), mSoft, mSoftLabel, 0, 100);
    addRow(tr("Stabilizer"), mStab, mStabLabel, 0, 2);
    addRow(tr("Opacity"), mOpacity, mOpacityLabel, 5, 100);
    mOpacity->setValue(qRound(BrushLibrary::instance()->strokeOpacity() * 100));
    mOpacityLabel->setText(QString::number(mOpacity->value()) + "%");
    connect(mOpacity, &QSlider::valueChanged, this, [this](int v2) {
        mOpacityLabel->setText(QString::number(v2) + "%");
        BrushLibrary::instance()->setStrokeOpacity(v2 / 100.0);
    });

    mOutlineRow = new QWidget(root);
    {
        auto* oh = new QHBoxLayout(mOutlineRow);
        oh->setContentsMargins(0, 0, 0, 0);
        oh->addWidget(new QLabel(tr("Line"), mOutlineRow));
        mLineWidth = makeSlider(1, 40, mOutlineRow);
        oh->addWidget(mLineWidth, 1);
        mLineLabel = new QLabel("2", mOutlineRow);
        mLineLabel->setMinimumWidth(24);
        oh->addWidget(mLineLabel);
        mFillOn = new QCheckBox(tr("Fill"), mOutlineRow);
        oh->addWidget(mFillOn);
        mFillColor = new QPushButton(mOutlineRow);
        mFillColor->setFixedSize(34, 26);
        oh->addWidget(mFillColor);
        v->addWidget(mOutlineRow);
        mOutlineRow->hide();
    }
    auto* manageBtn = new QPushButton(tr("Manage brushes..."), root);
    v->addWidget(manageBtn);
    connect(manageBtn, &QPushButton::clicked, this, &BrushPanel::openManager);

    auto* h = new QHBoxLayout;
    h->setSpacing(4);
    mCategories = new QListWidget(root);
    mCategories->setFixedWidth(84);
    mCategories->setFrameShape(QFrame::NoFrame);
    mCategories->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    fillCategories();
    h->addWidget(mCategories);

    mPresets = new QListWidget(root);
    mPresets->setFrameShape(QFrame::NoFrame);
    mPresets->setIconSize(PREVIEW);
    mPresets->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    mPresets->setUniformItemSizes(true);
    h->addWidget(mPresets, 1);
    v->addLayout(h, 1);
    setWidget(root);

    connect(mCategories, &QListWidget::currentRowChanged, this, &BrushPanel::onCategoryChanged);
    connect(mPresets, &QListWidget::itemClicked, this, [this](QListWidgetItem*) { onPresetClicked(mPresets->currentRow()); });
    connect(mSize, &QSlider::valueChanged, this, &BrushPanel::onSizeChanged);
    connect(mSoft, &QSlider::valueChanged, this, &BrushPanel::onSoftnessChanged);
    connect(mStab, &QSlider::valueChanged, this, &BrushPanel::onStabilizerChanged);

    BrushLibrary* lib = BrushLibrary::instance();
    connect(lib, &BrushLibrary::changed, this, &BrushPanel::rebuildLibrary);
    connect(lib, &BrushLibrary::activeChanged, this, &BrushPanel::onLibraryActiveChanged);
    connect(lib, &BrushLibrary::outlineChanged, this, &BrushPanel::updateOutlineRow);
    connect(mLineWidth, &QSlider::valueChanged, this, [this](int v2) {
        mLineLabel->setText(QString::number(v2));
        if (!mSyncing) BrushLibrary::instance()->setLineWidth(v2);
    });
    connect(mFillOn, &QCheckBox::toggled, this, [this](bool on) { if (!mSyncing) BrushLibrary::instance()->setFillEnabled(on); });
    connect(mFillColor, &QPushButton::clicked, this, &BrushPanel::pickFillColor);
    updateOutlineRow();

    showActive();
}

void BrushPanel::fillCategories()
{
    const QString keep = mCategories->currentItem() ? mCategories->currentItem()->data(Qt::UserRole).toString() : QString();
    QSignalBlocker b(mCategories);
    mCategories->clear();
    QStringList cats;
    for (const Preset& p : mAll) if (!cats.contains(p.category)) cats << p.category;
    int keepRow = 0;
    for (const QString& c : cats) {
        auto* it = new QListWidgetItem(tr(c.toUtf8().constData()), mCategories);
        it->setData(Qt::UserRole, c);
        it->setSizeHint(QSize(0, 40));
        if (c == keep) keepRow = mCategories->count() - 1;
    }
    mCategories->setCurrentRow(keepRow);
}

void BrushPanel::rebuildLibrary()
{
    fillPresets();
    fillCategories();
    showActive();
    updateOutlineRow();
}

void BrushPanel::onLibraryActiveChanged(const QString& id)
{
    if (!id.isEmpty() && editor() && editor()->tools() && editor()->tools()->currentTool()->type() != BRUSH)
        editor()->tools()->setCurrentTool(BRUSH);
    updateOutlineRow();
    showActive();
}

// Show the category list and the highlighted preset of the brush that is really in use.
void BrushPanel::showActive()
{
    if (!mCategories || !mPresets || mCategories->count() == 0) return;
    const BrushDef* act = BrushLibrary::instance()->active();
    const bool brushTool = !editor() || !editor()->tools() || !editor()->tools()->currentTool() ||
                           editor()->tools()->currentTool()->type() == BRUSH;
    if (!brushTool)
    {
        // other tools keep the list as the user left it, but it must never be empty
        if (mPresets->count() == 0) onCategoryChanged(qMax(0, mCategories->currentRow()));
        return;
    }
    QString wantCat;
    if (act) wantCat = act->category;
    int row = mCategories->currentRow();
    if (!wantCat.isEmpty())
        for (int i = 0; i < mCategories->count(); ++i)
            if (mCategories->item(i)->data(Qt::UserRole).toString() == wantCat) row = i;
    if (row < 0) row = 0;
    {
        QSignalBlocker b(mCategories);
        mCategories->setCurrentRow(row);
    }
    onCategoryChanged(row);
    QSignalBlocker b2(mPresets);
    mPresets->clearSelection();
    mPresets->setCurrentRow(-1);
    for (int i = 0; i < mShown.size(); ++i)
    {
        const Preset& q = mAll[mShown[i]];
        const bool hit = act ? (q.brushId == act->id) : (q.brushId.isEmpty() && q.tool == BRUSH && q.name == mClassicName);
        if (hit) { mPresets->setCurrentRow(i); mPresets->scrollToItem(mPresets->item(i)); }
    }
}

void BrushPanel::updateOutlineRow()
{
    if (!mOutlineRow) return;
    BrushLibrary* lib = BrushLibrary::instance();
    const BrushDef* d = lib->active();
    const bool outline = d && d->mode == BrushDef::Outline;
    mOutlineRow->setVisible(outline);
    const bool was = mSyncing;
    mSyncing = true;
    mLineWidth->setValue(qRound(lib->lineWidth()));
    mLineLabel->setText(QString::number(mLineWidth->value()));
    mFillOn->setChecked(lib->fillEnabled());
    mFillColor->setStyleSheet(QString("background-color: %1;").arg(lib->fillColor().name()));
    mSyncing = was;
}

void BrushPanel::pickFillColor()
{
    BrushLibrary* lib = BrushLibrary::instance();
    const QColor c = QColorDialog::getColor(lib->fillColor(), this, tr("Fill color"));
    if (c.isValid()) lib->setFillColor(c);
}

void BrushPanel::openManager()
{
    BrushManagerDialog dlg(this);
    dlg.exec();
}

void BrushPanel::updateUI()
{
    if (editor() && editor()->tools())
    {
        static bool connected = false;
        if (!connected) {
            connect(editor()->tools(), &ToolManager::toolChanged, this, &BrushPanel::syncFromTool);
            connect(editor()->tools(), &ToolManager::toolChanged, this, [this](ToolType) { showActive(); });
            connected = true;
        }
    }
    syncFromTool();
}

void BrushPanel::fillPresets()
{
    // category, name, tool, width, feather, pressure, stabilizer
    mAll = {
        {"Pencil", "Pencil HB",        PENCIL, 3,   0,  true,  0},
        {"Pencil", "Pencil soft",      PENCIL, 6,   30, true,  0},
        {"Pencil", "Sketch",           PENCIL, 2,   10, true,  0},
        {"Pencil", "Fine liner",       PENCIL, 1.5, 0,  false, 1},
        {"Ink",    "Hard round",       BRUSH,  5,   0,  false, 0},
        {"Ink",    "G-pen",            PEN,    4,   0,  true,  1},
        {"Ink",    "Fine pen",         PEN,    2,   0,  true,  1},
        {"Ink",    "Line art",         PEN,    3,   0,  true,  2},
        {"Ink",    "Thick marker pen", PEN,    12,  0,  false, 1},
        {"Soft",   "Soft round",       BRUSH,  20,  70, false, 0},
        {"Soft",   "Airbrush",         BRUSH,  40,  95, false, 0},
        {"Soft",   "Blur brush",       BRUSH,  60,  100,false, 0},
        {"Soft",   "Watercolor-ish",   BRUSH,  30,  55, true,  0},
        {"Paint",  "Flat brush",       BRUSH,  25,  10, true,  1},
        {"Paint",  "Round brush",      BRUSH,  18,  25, true,  1},
        {"Paint",  "Big fill brush",   BRUSH,  80,  15, false, 1},
        {"Eraser", "Hard eraser",      ERASER, 12,  0,  false, 0},
        {"Eraser", "Soft eraser",      ERASER, 30,  60, false, 0},
        {"Eraser", "Fine eraser",      ERASER, 4,   0,  true,  0},
        {"Smudge", "Smudge",           SMUDGE, 25,  40, true,  0},
    };
    for (const BrushDef& d : BrushLibrary::instance()->all())
    {
        Preset p;
        p.category = d.category;
        p.name = d.name;
        p.tool = BRUSH;
        p.width = 0;
        p.feather = 0;
        p.pressure = true;
        p.stabilizer = 1;
        p.brushId = d.id;
        mAll.append(p);
    }
}

QPixmap BrushPanel::preview(const Preset& p) const
{
    if (!p.brushId.isEmpty())
    {
        const BrushDef* d = BrushLibrary::instance()->find(p.brushId);
        const qreal dpr2 = 2.0;
        QPixmap pm2(PREVIEW * dpr2);
        pm2.setDevicePixelRatio(dpr2);
        pm2.fill(Qt::transparent);
        QPainter g2(&pm2);
        if (d)
        {
            const QImage im = d->preview(PREVIEW * 2, QColor(225, 225, 230), 40);
            g2.drawImage(QRect(QPoint(0, 0), PREVIEW), im);
        }
        QFont f2 = g2.font(); f2.setPointSizeF(8.5); g2.setFont(f2);
        g2.setPen(QColor(235, 235, 240));
        g2.drawText(QRect(6, PREVIEW.height() - 16, PREVIEW.width() - 12, 14), Qt::AlignLeft | Qt::AlignVCenter, p.name);
        return pm2;
    }
    const qreal dpr = 2.0;
    QPixmap pm(PREVIEW * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter g(&pm);
    g.setRenderHint(QPainter::Antialiasing);

    QPainterPath path;
    path.moveTo(10, PREVIEW.height() * 0.72);
    path.cubicTo(PREVIEW.width() * 0.3, PREVIEW.height() * 0.0,
                 PREVIEW.width() * 0.6, PREVIEW.height() * 1.1,
                 PREVIEW.width() - 10, PREVIEW.height() * 0.3);

    const qreal w = qBound<qreal>(1.2, p.width * 0.45, PREVIEW.height() * 0.62);
    QColor c(225, 225, 230);
    if (p.tool == ERASER) c = QColor(255, 150, 150);
    if (p.tool == SMUDGE) c = QColor(150, 200, 255);

    const int layers = p.feather > 0 ? 6 : 1;
    for (int i = layers; i >= 1; --i)
    {
        qreal k = static_cast<qreal>(i) / layers;
        QColor cc = c;
        qreal spread = 1.0 + (p.feather / 100.0) * 1.2 * k;
        cc.setAlphaF(layers == 1 ? 1.0 : 0.16 + 0.5 * (1.0 - k));
        QPen pen(cc, w * spread, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        g.setPen(pen);
        g.drawPath(path);
    }
    if (p.pressure) {
        // taper hint: overdraw thin ends
        g.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        g.setPen(QPen(Qt::black, w * 0.9, Qt::SolidLine, Qt::RoundCap));
        g.drawPoint(QPointF(10, PREVIEW.height() * 0.72));
    }
    g.setCompositionMode(QPainter::CompositionMode_SourceOver);
    QFont f = g.font(); f.setPointSizeF(8.5); g.setFont(f);
    g.setPen(QColor(235, 235, 240));
    g.drawText(QRect(6, PREVIEW.height() - 16, PREVIEW.width() - 12, 14), Qt::AlignLeft | Qt::AlignVCenter,
               QCoreApplication::translate("BrushPanel", p.name.toUtf8().constData()));
    return pm;
}

void BrushPanel::onCategoryChanged(int row)
{
    if (row < 0) return;
    const QString cat = mCategories->item(row)->data(Qt::UserRole).toString();
    mPresets->clear();
    mShown.clear();
    for (int i = 0; i < mAll.size(); ++i)
    {
        if (mAll[i].category != cat) continue;
        mShown.append(i);
        auto* it = new QListWidgetItem(QIcon(preview(mAll[i])), QString(), mPresets);
        it->setSizeHint(QSize(0, 52));
        it->setToolTip(tr(mAll[i].name.toUtf8().constData()));
    }
}

StrokeTool* BrushPanel::strokeTool() const
{
    return editor() ? editor()->tools()->currentStrokeTool() : nullptr;
}

void BrushPanel::onPresetClicked(int row)
{
    if (mSyncing || row < 0 || row >= mShown.size() || !editor()) return;
    const Preset& p = mAll[mShown[row]];
    // only a preset of the Brush tool changes which library brush is in use; Pen/Pencil/Eraser presets leave it alone
    if (p.tool == BRUSH) { mClassicName = p.brushId.isEmpty() ? p.name : QString(); BrushLibrary::instance()->setActive(p.brushId); }
    editor()->tools()->setCurrentTool(p.tool);
    if (!p.brushId.isEmpty()) { syncFromTool(); return; }
    StrokeTool* st = strokeTool();
    if (!st) return;
    if (st->isPropertyEnabled(StrokeToolProperties::WIDTH_VALUE)) st->setWidth(p.width);
    if (st->isPropertyEnabled(StrokeToolProperties::FEATHER_VALUE)) {
        st->setFeatherEnabled(p.feather > 0);
        if (p.feather > 0) st->setFeather(p.feather);
    }
    if (st->isPropertyEnabled(StrokeToolProperties::PRESSURE_ENABLED)) st->setPressureEnabled(p.pressure);
    if (st->isPropertyEnabled(StrokeToolProperties::STABILIZATION_VALUE)) st->setStablizationLevel(p.stabilizer);
    syncFromTool();
}

void BrushPanel::onSizeChanged(int v)
{
    mSizeLabel->setText(QString::number(v));
    if (mSyncing) return;
    if (StrokeTool* st = strokeTool()) st->setWidth(v);
}

void BrushPanel::onSoftnessChanged(int v)
{
    mSoftLabel->setText(QString::number(v));
    if (mSyncing) return;
    if (StrokeTool* st = strokeTool()) {
        if (st->isPropertyEnabled(StrokeToolProperties::FEATHER_VALUE)) {
            st->setFeatherEnabled(v > 0);
            if (v > 0) st->setFeather(v);
        }
    }
}

void BrushPanel::onStabilizerChanged(int v)
{
    static const char* names[] = {"Off", "Low", "High"};
    mStabLabel->setText(tr(names[qBound(0, v, 2)]));
    if (mSyncing) return;
    if (StrokeTool* st = strokeTool())
        if (st->isPropertyEnabled(StrokeToolProperties::STABILIZATION_VALUE)) st->setStablizationLevel(v);
}

void BrushPanel::syncFromTool()
{
    StrokeTool* st = strokeTool();
    const bool on = st != nullptr;
    mSize->setEnabled(on && st->isPropertyEnabled(StrokeToolProperties::WIDTH_VALUE));
    mSoft->setEnabled(on && st->isPropertyEnabled(StrokeToolProperties::FEATHER_VALUE));
    mStab->setEnabled(on && st->isPropertyEnabled(StrokeToolProperties::STABILIZATION_VALUE));
    if (!on) return;

    mSyncing = true;
    const StrokeToolProperties& p = st->strokeToolProperties();
    if (mSize->isEnabled()) {
        PropertyInfo wi = p.getInfo(StrokeToolProperties::WIDTH_VALUE);
        mSize->setRange(qCeil(wi.minReal()), qFloor(wi.maxReal()));
        mSize->setValue(qRound(wi.realValue()));
        mSizeLabel->setText(QString::number(mSize->value()));
    }
    if (mSoft->isEnabled()) {
        PropertyInfo fi = p.getInfo(StrokeToolProperties::FEATHER_VALUE);
        mSoft->setRange(0, qFloor(fi.maxReal()));
        mSoft->setValue(p.featherEnabled() ? qRound(fi.realValue()) : 0);
        mSoftLabel->setText(QString::number(mSoft->value()));
    }
    if (mStab->isEnabled()) {
        mStab->setValue(p.stabilizerLevel());
        onStabilizerChanged(mStab->value());
    }
    mSyncing = false;
}
