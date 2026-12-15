#ifndef LAYERPANEL_H
#define LAYERPANEL_H

#include <QListWidget>
#include <QSet>
#include <QVector>
#include "basedockwidget.h"

class QComboBox;
class QSlider;
class QLabel;
class QToolButton;
class QTimer;
class QMenu;
class Layer;

/** QListWidget that reports a drop instead of moving items itself. */
class LayerListWidget : public QListWidget
{
    Q_OBJECT
public:
    explicit LayerListWidget(QWidget* parent = nullptr);
signals:
    void rowDropped(int fromRow, int toRow); // toRow == -1: dropped on empty space
protected:
    void dropEvent(QDropEvent* event) override;
};

/** Layer panel with thumbnails, folders, blend mode, opacity and drag reordering. */
class LayerPanel : public BaseDockWidget
{
    Q_OBJECT
public:
    explicit LayerPanel(QWidget* parent);

    void initUI() override;
    void updateUI() override;

signals:
    void newBitmapLayer();
    void newVectorLayer();
    void duplicateLayerClick();
    void deleteCurrentLayerClick();

private slots:
    void onRowChanged(int row);
    void onRowDropped(int fromRow, int toRow);
    void onBlendChanged(int comboIndex);
    void onOpacityChanged(int value);
    void onAddFolder();
    void onToggleLock();
    void onToggleAlphaLock();
    void onToggleClip();
    void onMergeDown();
    void onMoveStep(int direction);
    void onRename();
    void onRemoveFromFolder();
    void showContextMenu(const QPoint& pos);
    void doRebuild();

private:
    struct Entry { bool isGroup = false; int groupId = -1; int layerIndex = -1; };

    void rebuild();            // deferred and coalesced: never destroys widgets inside their own signal
    void invalidateCanvas();
    QPixmap makeThumbnail(Layer* layer);
    void syncControls();
    QWidget* makeLayerRow(Layer* layer, int layerIndex, bool inGroup);
    QWidget* makeGroupRow(int groupId, const QString& name, bool collapsed);
    void setGroupVisible(int groupId, bool visible);
    void moveLayerTo(int from, int to);

    LayerListWidget* mList = nullptr;
    QComboBox* mBlend = nullptr;
    QSlider* mOpacity = nullptr;
    QLabel* mOpacityLabel = nullptr;
    QToolButton* mLockButton = nullptr;
    QToolButton* mAlphaButton = nullptr;
    QToolButton* mClipButton = nullptr;
    QTimer* mRebuildTimer = nullptr;
    bool mSelfChange = false;
    QVector<Entry> mEntries;
    QSet<int> mCollapsed;
    bool mRebuilding = false;
};

#endif // LAYERPANEL_H
