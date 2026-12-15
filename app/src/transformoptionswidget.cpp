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
#include "transformoptionswidget.h"
#include "selecttool.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QComboBox>
#include "ui_transformoptionswidget.h"

#include "editor.h"
#include "toolmanager.h"
#include "transformtool.h"

TransformOptionsWidget::TransformOptionsWidget(Editor* editor, QWidget *parent) :
    BaseWidget(parent),
    ui(new Ui::TransformOptionsWidget), mEditor(editor)
{
    ui->setupUi(this);
    initUI();
}

TransformOptionsWidget::~TransformOptionsWidget()
{
    delete ui;
}

void TransformOptionsWidget::initUI()
{
    // Selection shape (Select tool only): rectangle, free hand lasso, polygon
    mShapeRow = new QWidget(this);
    auto* row = new QHBoxLayout(mShapeRow);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(new QLabel(tr("Shape:"), mShapeRow));
    mShapeCombo = new QComboBox(mShapeRow);
    mShapeCombo->addItem(tr("Rectangle"));
    mShapeCombo->addItem(tr("Lasso (free hand)"));
    mShapeCombo->addItem(tr("Polygon (click points)"));
    mShapeCombo->addItem(tr("Brush (paint the area)"));
    mShapeCombo->setToolTip(tr("Lasso/Polygon: hold Shift to add to the selection, Ctrl to subtract.\n"
                               "Polygon: click the first point, double click or press Enter to finish, Esc to cancel."));
    row->addWidget(mShapeCombo, 1);
    ui->verticalLayout_2->insertWidget(0, mShapeRow);
    connect(mShapeCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        if (auto* select = dynamic_cast<SelectTool*>(mTransformTool)) {
            if (index == 0) select->setAction(SelectTool::Action::Select);
            select->setShape(static_cast<SelectTool::Shape>(index));
        }
    });

    makeConnectionsFromUIToModel();
}

void TransformOptionsWidget::updateUI()
{
    TransformTool* currentTool = mEditor->tools()->currentTransformTool();
    if (currentTool == nullptr) { return; }

    updatePropertyVisibility();
    updateToolConnections(currentTool);
    const TransformToolProperties selectP = currentTool->transformSettings();

    if (currentTool->isPropertyEnabled(TransformToolProperties::SHOWSELECTIONINFO_ENABLED)) {
        setShowSelectionInfo(selectP.showSelectionInfoEnabled());
    }

    if (currentTool->isPropertyEnabled(TransformToolProperties::ANTI_ALIASING_ENABLED)) {
        setAntiAliasingEnabled(selectP.antiAliasingEnabled());
    }
}

void TransformOptionsWidget::updatePropertyVisibility()
{
    TransformTool* currentTool = mEditor->tools()->currentTransformTool();
    if (mEditor->tools()->currentTransformTool() == nullptr) { return; }

    ui->antiAliasingCheckBox->setVisible(currentTool->isPropertyEnabled(TransformToolProperties::ANTI_ALIASING_ENABLED));

    auto* select = dynamic_cast<SelectTool*>(currentTool);
    mShapeRow->setVisible(select != nullptr);
    if (select) {
        QSignalBlocker blocker(mShapeCombo);
        mShapeCombo->setCurrentIndex(static_cast<int>(select->shape()));
        if (mConnectedSelect != select) {
            mConnectedSelect = select;
            connect(select, &SelectTool::shapeChanged, this, [this](int shape) {
                QSignalBlocker b(mShapeCombo);
                mShapeCombo->setCurrentIndex(shape);
            });
        }
    }
}

void TransformOptionsWidget::updateToolConnections(BaseTool* tool)
{
    if (mTransformTool) {
        disconnect(mTransformTool, nullptr, this, nullptr);
    }

    mTransformTool = static_cast<TransformTool*>(tool);

    makeConnectionFromModelToUI(mTransformTool);
}

void TransformOptionsWidget::makeConnectionsFromUIToModel()
{
    connect(ui->showSelectionInfoCheckBox, &QCheckBox::clicked, this, [=](bool enabled) {
       mTransformTool->setShowSelectionInfo(enabled);
    });

    connect(ui->antiAliasingCheckBox, &QCheckBox::clicked, this, [=](bool enabled) {
       mTransformTool->setAntiAliasingEnabled(enabled);
    });
}

void TransformOptionsWidget::makeConnectionFromModelToUI(TransformTool* transformTool)
{
    connect(transformTool, &TransformTool::showSelectionInfoChanged, this, &TransformOptionsWidget::setShowSelectionInfo);
    connect(transformTool, &TransformTool::antiAliasingChanged, this, &TransformOptionsWidget::setAntiAliasingEnabled);
}

void TransformOptionsWidget::setShowSelectionInfo(bool enabled)
{
    QSignalBlocker b(ui->showSelectionInfoCheckBox);
    ui->showSelectionInfoCheckBox->setChecked(enabled);
}

void TransformOptionsWidget::setAntiAliasingEnabled(bool enabled)
{
    QSignalBlocker b(ui->antiAliasingCheckBox);
    ui->antiAliasingCheckBox->setChecked(enabled);
}
