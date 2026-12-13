#ifndef BRUSHPANEL_H
#define BRUSHPANEL_H

#include <QVector>
#include "basedockwidget.h"
#include "pencildef.h"

class QListWidget;
class QSlider;
class QLabel;
class StrokeTool;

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
    };

private slots:
    void onCategoryChanged(int row);
    void onPresetClicked(int row);
    void onSizeChanged(int v);
    void onSoftnessChanged(int v);
    void onStabilizerChanged(int v);
    void syncFromTool();

private:
    void fillPresets();
    QPixmap preview(const Preset& p) const;
    StrokeTool* strokeTool() const;

    QListWidget* mCategories = nullptr;
    QListWidget* mPresets = nullptr;
    QSlider* mSize = nullptr;
    QSlider* mSoft = nullptr;
    QSlider* mStab = nullptr;
    QLabel* mSizeLabel = nullptr;
    QLabel* mSoftLabel = nullptr;
    QLabel* mStabLabel = nullptr;
    QVector<Preset> mAll;
    QVector<int> mShown;       // indices into mAll for current category
    bool mSyncing = false;
};

#endif
