#include "brushmanagerdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

static QDoubleSpinBox* dspin(double lo, double hi, double step, int dec, QWidget* parent)
{
    auto* s = new QDoubleSpinBox(parent);
    s->setRange(lo, hi);
    s->setSingleStep(step);
    s->setDecimals(dec);
    return s;
}

BrushManagerDialog::BrushManagerDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Brush manager"));
    resize(820, 620);

    auto* root = new QVBoxLayout(this);

    // folder row
    auto* fr = new QHBoxLayout;
    fr->addWidget(new QLabel(tr("Brush folder:"), this));
    mFolderLabel = new QLabel(this);
    mFolderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    fr->addWidget(mFolderLabel, 1);
    auto* chooseBtn = new QPushButton(tr("Choose..."), this);
    auto* openBtn = new QPushButton(tr("Open"), this);
    auto* refreshBtn = new QPushButton(tr("Refresh"), this);
    fr->addWidget(chooseBtn);
    fr->addWidget(openBtn);
    fr->addWidget(refreshBtn);
    root->addLayout(fr);

    auto* body = new QHBoxLayout;
    root->addLayout(body, 1);

    // left: list + buttons
    auto* left = new QVBoxLayout;
    mList = new QListWidget(this);
    mList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    mList->setIconSize(QSize(160, 40));
    mList->setMinimumWidth(260);
    left->addWidget(mList, 1);
    auto* lb1 = new QHBoxLayout;
    auto* newBtn = new QPushButton(tr("New..."), this);
    mDuplicate = new QPushButton(tr("Duplicate"), this);
    mDelete = new QPushButton(tr("Delete"), this);
    lb1->addWidget(newBtn);
    lb1->addWidget(mDuplicate);
    lb1->addWidget(mDelete);
    left->addLayout(lb1);
    auto* lb2 = new QHBoxLayout;
    auto* impBtn = new QPushButton(tr("Import..."), this);
    auto* expBtn = new QPushButton(tr("Export..."), this);
    auto* tipBtn = new QPushButton(tr("Export tip PNG..."), this);
    lb2->addWidget(impBtn);
    lb2->addWidget(expBtn);
    lb2->addWidget(tipBtn);
    left->addLayout(lb2);
    body->addLayout(left, 0);

    // right: editor
    auto* right = new QVBoxLayout;
    mPreview = new QLabel(this);
    mPreview->setMinimumSize(360, 110);
    mPreview->setAlignment(Qt::AlignCenter);
    mPreview->setFrameShape(QFrame::StyledPanel);
    right->addWidget(mPreview);
    mInfo = new QLabel(this);
    mInfo->setWordWrap(true);
    right->addWidget(mInfo);

    auto* form = new QFormLayout;
    mName = new QLineEdit(this);
    mCategory = new QComboBox(this);
    mCategory->setEditable(true);
    mMode = new QComboBox(this);
    mMode->addItem(tr("Stamp"), 0);
    mMode->addItem(tr("Outline only"), 1);
    mGrain = new QComboBox(this);
    mGrain->addItem(tr("None"), "none");
    mGrain->addItem(tr("Paper"), "paper");
    mGrain->addItem(tr("Canvas"), "canvas");
    mGrain->addItem(tr("Rough"), "rough");
    mHardness = new QSpinBox(this);
    mHardness->setRange(0, 100);
    mSpacing = dspin(0.01, 4.0, 0.02, 2, this);
    mSizeJitter = dspin(0, 1, 0.05, 2, this);
    mRotation = dspin(-180, 180, 5, 0, this);
    mRotJitter = dspin(0, 1, 0.05, 2, this);
    mFollow = new QCheckBox(tr("Rotate along the stroke"), this);
    mScatter = dspin(0, 3, 0.05, 2, this);
    mFlow = dspin(0.02, 1, 0.05, 2, this);
    mFlowJitter = dspin(0, 1, 0.05, 2, this);
    mGrainScale = dspin(0.1, 8, 0.1, 1, this);
    mGrainDepth = dspin(0, 1, 0.05, 2, this);
    mInvert = new QCheckBox(tr("Invert tip"), this);
    form->addRow(tr("Name"), mName);
    form->addRow(tr("Category"), mCategory);
    form->addRow(tr("Mode"), mMode);
    form->addRow(tr("Softness (round tips)"), mHardness);
    form->addRow(tr("Spacing"), mSpacing);
    form->addRow(tr("Size jitter"), mSizeJitter);
    form->addRow(tr("Rotation"), mRotation);
    form->addRow(tr("Rotation jitter"), mRotJitter);
    form->addRow(QString(), mFollow);
    form->addRow(tr("Scatter"), mScatter);
    form->addRow(tr("Flow (opacity per dab)"), mFlow);
    form->addRow(tr("Flow jitter"), mFlowJitter);
    form->addRow(tr("Texture"), mGrain);
    form->addRow(tr("Texture scale"), mGrainScale);
    form->addRow(tr("Texture depth"), mGrainDepth);
    form->addRow(QString(), mInvert);
    right->addLayout(form);

    auto* rb = new QHBoxLayout;
    mApply = new QPushButton(tr("Save changes"), this);
    mUse = new QPushButton(tr("Use this brush"), this);
    rb->addWidget(mApply);
    rb->addWidget(mUse);
    rb->addStretch(1);
    right->addLayout(rb);
    right->addStretch(1);
    body->addLayout(right, 1);

    auto* close = new QPushButton(tr("Close"), this);
    auto* cr = new QHBoxLayout;
    cr->addStretch(1);
    cr->addWidget(close);
    root->addLayout(cr);

    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(mList, &QListWidget::itemSelectionChanged, this, &BrushManagerDialog::onSelectionChanged);
    connect(mApply, &QPushButton::clicked, this, &BrushManagerDialog::applyEdits);
    connect(mUse, &QPushButton::clicked, this, &BrushManagerDialog::onUseBrush);
    connect(newBtn, &QPushButton::clicked, this, &BrushManagerDialog::onNew);
    connect(mDuplicate, &QPushButton::clicked, this, &BrushManagerDialog::onDuplicate);
    connect(mDelete, &QPushButton::clicked, this, &BrushManagerDialog::onDelete);
    connect(impBtn, &QPushButton::clicked, this, &BrushManagerDialog::onImport);
    connect(expBtn, &QPushButton::clicked, this, &BrushManagerDialog::onExport);
    connect(tipBtn, &QPushButton::clicked, this, &BrushManagerDialog::onExportTip);
    connect(chooseBtn, &QPushButton::clicked, this, &BrushManagerDialog::onChooseFolder);
    connect(openBtn, &QPushButton::clicked, this, &BrushManagerDialog::onOpenFolder);
    connect(refreshBtn, &QPushButton::clicked, this, [this]() { BrushLibrary::instance()->reload(); refreshList(); });

    setEditorEnabled(false);
    refreshList();
}

QString BrushManagerDialog::currentId() const
{
    const auto items = mList->selectedItems();
    return items.size() == 1 ? items.first()->data(Qt::UserRole).toString() : QString();
}

QStringList BrushManagerDialog::selectedIds() const
{
    QStringList ids;
    for (QListWidgetItem* it : mList->selectedItems()) ids << it->data(Qt::UserRole).toString();
    return ids;
}

void BrushManagerDialog::setEditorEnabled(bool on)
{
    const QList<QWidget*> ws = { mName, mCategory, mMode, mGrain, mSpacing, mSizeJitter, mRotation, mRotJitter, mFollow,
                                 mScatter, mFlow, mFlowJitter, mHardness, mGrainScale, mGrainDepth, mInvert, mApply };
    for (QWidget* w : ws) w->setEnabled(on);
}

void BrushManagerDialog::refreshList()
{
    BrushLibrary* lib = BrushLibrary::instance();
    mFolderLabel->setText(lib->userFolder());
    const QString keep = currentId();
    mList->blockSignals(true);
    mList->clear();
    QStringList cats;
    for (const BrushDef& d : lib->all())
    {
        if (!cats.contains(d.category)) cats << d.category;
        auto* it = new QListWidgetItem(QIcon(QPixmap::fromImage(d.preview(QSize(160, 40), QColor(60, 60, 70), 18))),
                                       QString("%1 / %2%3").arg(d.category, d.name, d.builtin ? QString() : QString("  *")), mList);
        it->setData(Qt::UserRole, d.id);
        it->setSizeHint(QSize(0, 46));
        if (d.id == keep) it->setSelected(true);
    }
    mList->blockSignals(false);
    const QString curCat = mCategory->currentText();
    mCategory->clear();
    mCategory->addItems(cats);
    if (!cats.contains("Custom")) mCategory->addItem("Custom");
    mCategory->setEditText(curCat);
    onSelectionChanged();
}

void BrushManagerDialog::loadEditor(const BrushDef* d)
{
    mLoading = true;
    if (!d)
    {
        mPreview->clear();
        mInfo->setText(tr("Select a brush on the left. Built-in brushes can be duplicated and then edited."));
        setEditorEnabled(false);
        mLoading = false;
        return;
    }
    mName->setText(d->name);
    mCategory->setEditText(d->category);
    mMode->setCurrentIndex(d->mode == BrushDef::Outline ? 1 : 0);
    int gi = mGrain->findData(d->grainName);
    mGrain->setCurrentIndex(gi < 0 ? 0 : gi);
    mHardness->setValue(d->hardness);
    mSpacing->setValue(d->spacing);
    mSizeJitter->setValue(d->sizeJitter);
    mRotation->setValue(d->rotation);
    mRotJitter->setValue(d->rotationJitter);
    mFollow->setChecked(d->followStroke);
    mScatter->setValue(d->scatter);
    mFlow->setValue(d->flow);
    mFlowJitter->setValue(d->flowJitter);
    mGrainScale->setValue(d->grainScale);
    mGrainDepth->setValue(d->grainDepth);
    mInvert->setChecked(d->invertTip);
    mPreview->setPixmap(QPixmap::fromImage(d->preview(QSize(360, 100), QColor(60, 60, 70), 34)));
    mInfo->setText(d->builtin ? tr("Built-in brush (read only). Use Duplicate to make an editable copy.")
                              : tr("Custom brush: %1").arg(d->file));
    setEditorEnabled(!d->builtin);
    mLoading = false;
}

void BrushManagerDialog::onSelectionChanged()
{
    BrushLibrary* lib = BrushLibrary::instance();
    const QString id = currentId();
    const BrushDef* d = id.isEmpty() ? nullptr : lib->find(id);
    loadEditor(d);
    mDuplicate->setEnabled(d != nullptr);
    mUse->setEnabled(d != nullptr);
    bool anyUser = false;
    for (const QString& s : selectedIds()) { const BrushDef* b = lib->find(s); if (b && !b->builtin) anyUser = true; }
    mDelete->setEnabled(anyUser);
}

void BrushManagerDialog::applyEdits()
{
    BrushLibrary* lib = BrushLibrary::instance();
    const BrushDef* cur = lib->find(currentId());
    if (!cur || cur->builtin) return;
    BrushDef d = *cur;
    d.name = mName->text().trimmed().isEmpty() ? cur->name : mName->text().trimmed();
    d.category = mCategory->currentText().trimmed().isEmpty() ? QString("Custom") : mCategory->currentText().trimmed();
    d.mode = mMode->currentData().toInt();
    d.grainName = d.grainName == "image" && d.grain.isNull() ? QString("none") : mGrain->currentData().toString();
    if (cur->grainName == "image") d.grainName = "image";
    d.hardness = mHardness->value();
    d.spacing = mSpacing->value();
    d.sizeJitter = mSizeJitter->value();
    d.rotation = mRotation->value();
    d.rotationJitter = mRotJitter->value();
    d.followStroke = mFollow->isChecked();
    d.scatter = mScatter->value();
    d.flow = mFlow->value();
    d.flowJitter = mFlowJitter->value();
    d.grainScale = mGrainScale->value();
    d.grainDepth = mGrainDepth->value();
    d.invertTip = mInvert->isChecked();
    if (d.shape != "image") d.tip = QImage();   // procedural tips regenerate with the new softness
    d.ensure();
    const QString id = lib->save(d);
    if (id.isEmpty()) { QMessageBox::warning(this, tr("Brush manager"), tr("Could not save the brush.")); return; }
    refreshList();
}

void BrushManagerDialog::onNew()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Create a brush from a picture"), QString(),
                                                      tr("Pictures (*.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff)"));
    if (path.isEmpty()) return;
    QString msg;
    const int n = BrushLibrary::instance()->importFile(path, &msg);
    if (n == 0) QMessageBox::information(this, tr("Brush manager"), msg);
    refreshList();
}

void BrushManagerDialog::onDuplicate()
{
    BrushLibrary* lib = BrushLibrary::instance();
    const BrushDef* cur = lib->find(currentId());
    if (!cur) return;
    BrushDef d = *cur;
    d.ensure();
    d.builtin = false;
    d.file.clear();
    d.id.clear();
    d.name = cur->name + " copy";
    if (d.category.isEmpty()) d.category = "Custom";
    if (cur->builtin) d.category = "Custom";
    const QString id = lib->save(d);
    refreshList();
    for (int i = 0; i < mList->count(); ++i)
        if (mList->item(i)->data(Qt::UserRole).toString() == id) { mList->clearSelection(); mList->item(i)->setSelected(true); mList->scrollToItem(mList->item(i)); }
}

void BrushManagerDialog::onDelete()
{
    BrushLibrary* lib = BrushLibrary::instance();
    QStringList del;
    for (const QString& s : selectedIds()) { const BrushDef* b = lib->find(s); if (b && !b->builtin) del << s; }
    if (del.isEmpty()) return;
    if (QMessageBox::question(this, tr("Brush manager"), tr("Delete %1 brush(es)?").arg(del.size())) != QMessageBox::Yes) return;
    for (const QString& s : del) lib->remove(s);
    refreshList();
}

void BrushManagerDialog::onImport()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Import brushes"), QString(),
        tr("Brush files (*.abr *.gbr *.gih *.brush *.brushset *.p2dbrushes *.zip *.bundle *.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff);;All files (*)"));
    if (files.isEmpty()) return;
    int total = 0;
    QStringList msgs;
    for (const QString& f : files)
    {
        QString msg;
        total += BrushLibrary::instance()->importFile(f, &msg);
        msgs << QFileInfo(f).fileName() + ": " + msg;
    }
    refreshList();
    QMessageBox::information(this, tr("Brush manager"), tr("Imported %1 brush(es).").arg(total) + "\n\n" + msgs.join("\n"));
}

void BrushManagerDialog::onExport()
{
    QStringList ids = selectedIds();
    if (ids.isEmpty())
    {
        for (const BrushDef& d : BrushLibrary::instance()->all()) if (!d.builtin) ids << d.id;
    }
    if (ids.isEmpty()) { QMessageBox::information(this, tr("Brush manager"), tr("Select the brushes to export.")); return; }
    QString path = QFileDialog::getSaveFileName(this, tr("Export brushes"), "brushes.p2dbrushes", tr("Brush pack (*.p2dbrushes)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(".p2dbrushes", Qt::CaseInsensitive)) path += ".p2dbrushes";
    QString msg;
    BrushLibrary::instance()->exportBrushes(ids, path, &msg);
    QMessageBox::information(this, tr("Brush manager"), msg);
}

void BrushManagerDialog::onExportTip()
{
    const BrushDef* d = BrushLibrary::instance()->find(currentId());
    if (!d) return;
    const QString path = QFileDialog::getSaveFileName(this, tr("Export tip picture"), d->name + ".png", tr("PNG (*.png)"));
    if (path.isEmpty()) return;
    BrushDef copy = *d;
    copy.ensure();
    if (!BrushLibrary::exportTipPng(copy, path)) QMessageBox::warning(this, tr("Brush manager"), tr("Could not write the file."));
}

void BrushManagerDialog::onChooseFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose the brush folder"), BrushLibrary::instance()->userFolder());
    if (dir.isEmpty()) return;
    BrushLibrary::instance()->setUserFolder(dir);
    refreshList();
}

void BrushManagerDialog::onOpenFolder()
{
    QDir().mkpath(BrushLibrary::instance()->userFolder());
    QDesktopServices::openUrl(QUrl::fromLocalFile(BrushLibrary::instance()->userFolder()));
}

void BrushManagerDialog::onUseBrush()
{
    const QString id = currentId();
    if (id.isEmpty()) return;
    BrushLibrary::instance()->setActive(id);
    accept();
}
