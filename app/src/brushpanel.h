#ifndef BRUSHPANEL_H
#define BRUSHPANEL_H

#include <QVector>
#include "basedockwidget.h"
#include "pencildef.h"

class QListWidget;
class QSlider;
class QLabel;
class StrokeTool;
class QCheckBox;
class QPushButton;
class QWidget;

/** Huashijie-style brush browser: categories, presets with stroke previews, size/softness/stabilizer. */
class BrushPanel : public BaseDockWidget
{
    Q_OBJECT
public:
    explicit BrushPanel(QWidget* parent);

    void initUI() override;
    void updateUI() override;

    struct Preset {
        QString category;
        QString name;
        ToolType tool;
        qreal width;
        qreal feather;       // 0 = hard edge
        bool pressure;
        int stabilizer;      // 0 none, 1 simple, 2 strong
        QString brushId;     // library brush (stamp or outline); empty for the classic presets
    };

private slots:
    void onCategoryChanged(int row);
    void onPresetClicked(int row);
    void onSizeChanged(int v);
    void onSoftnessChanged(int v);
    void onStabilizerChanged(int v);
    void syncFromTool();
    void rebuildLibrary();
    void onLibraryActiveChanged(const QString& id);
    void updateOutlineRow();
    void showActive();
    void openManager();
    void pickFillColor();

private:
    void fillPresets();
    void fillCategories();
    QPixmap preview(const Preset& p) const;
    StrokeTool* strokeTool() const;

    QListWidget* mCategories = nullptr;
    QListWidget* mPresets = nullptr;
    QSlider* mSize = nullptr;
    QSlider* mSoft = nullptr;
    QSlider* mStab = nullptr;
    QSlider* mOpacity = nullptr;
    QLabel* mOpacityLabel = nullptr;
    QLabel* mSizeLabel = nullptr;
    QLabel* mSoftLabel = nullptr;
    QLabel* mStabLabel = nullptr;
    QWidget* mOutlineRow = nullptr;
    QSlider* mLineWidth = nullptr;
    QLabel* mLineLabel = nullptr;
    QCheckBox* mFillOn = nullptr;
    QPushButton* mFillColor = nullptr;
    QVector<Preset> mAll;
    QVector<int> mShown;       // indices into mAll for current category
    QString mClassicName;      // last classic Brush-tool preset picked (when no library brush is active)
    bool mSyncing = false;
};

#endif
