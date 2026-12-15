#ifndef LASSOMODEBAR_H
#define LASSOMODEBAR_H

#include <QFrame>

class Editor;
class QToolButton;
class SelectTool;

/** Floating pill at the bottom of the canvas: Select | Fill | Erase, shown while a lasso/polygon is active. */
class LassoModeBar : public QFrame
{
    Q_OBJECT
public:
    LassoModeBar(Editor* editor, QWidget* canvas);

    static int storedAction();            // last chosen lasso action (1 = Fill, 2 = Erase, 0 = Select)
    static void storeAction(int action);

public slots:
    void refresh();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void choose(int action);
    void reposition();
    SelectTool* selectTool() const;

    Editor* mEditor = nullptr;
    QWidget* mCanvas = nullptr;
    QToolButton* mButtons[3] = {nullptr, nullptr, nullptr};
    QToolButton* mShapeButtons[3] = {nullptr, nullptr, nullptr};   // free hand, polygon, brush
    class QSlider* mSizeSlider = nullptr;
    class QLabel* mSizeLabel = nullptr;
    class QFrame* mSeparator = nullptr;
    void chooseShape(int index);
    bool mConnected = false;
};

#endif
