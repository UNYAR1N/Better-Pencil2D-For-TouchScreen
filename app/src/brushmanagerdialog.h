#ifndef BRUSHMANAGERDIALOG_H
#define BRUSHMANAGERDIALOG_H

#include <QDialog>
#include "brushengine.h"

class QListWidget;
class QLabel;
class QLineEdit;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;
class QPushButton;
class QFormLayout;

/** Add, edit, duplicate, delete, import and export brushes; choose the custom brush folder. */
class BrushManagerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit BrushManagerDialog(QWidget* parent = nullptr);

private slots:
    void refreshList();
    void onSelectionChanged();
    void applyEdits();
    void onNew();
    void onDuplicate();
    void onDelete();
    void onImport();
    void onExport();
    void onExportTip();
    void onChooseFolder();
    void onOpenFolder();
    void onUseBrush();

private:
    QString currentId() const;
    QStringList selectedIds() const;
    void loadEditor(const BrushDef* d);
    void setEditorEnabled(bool on);

    QListWidget* mList = nullptr;
    QLabel* mPreview = nullptr;
    QLabel* mFolderLabel = nullptr;
    QLabel* mInfo = nullptr;
    QLineEdit* mName = nullptr;
    QComboBox* mCategory = nullptr;
    QComboBox* mMode = nullptr;
    QComboBox* mGrain = nullptr;
    QDoubleSpinBox* mSpacing = nullptr;
    QDoubleSpinBox* mSizeJitter = nullptr;
    QDoubleSpinBox* mRotation = nullptr;
    QDoubleSpinBox* mRotJitter = nullptr;
    QCheckBox* mFollow = nullptr;
    QDoubleSpinBox* mScatter = nullptr;
    QDoubleSpinBox* mFlow = nullptr;
    QDoubleSpinBox* mFlowJitter = nullptr;
    QSpinBox* mHardness = nullptr;
    QDoubleSpinBox* mGrainScale = nullptr;
    QDoubleSpinBox* mGrainDepth = nullptr;
    QCheckBox* mInvert = nullptr;
    QPushButton* mApply = nullptr;
    QPushButton* mDuplicate = nullptr;
    QPushButton* mDelete = nullptr;
    QPushButton* mUse = nullptr;
    bool mLoading = false;
};

#endif
