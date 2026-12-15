#include "lassomodebar.h"

#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QSettings>
#include <QToolButton>
#include <QSlider>
#include <QLabel>

#include "editor.h"
#include "toolmanager.h"
#include "selecttool.h"
#include "paintedicons.h"

LassoModeBar::LassoModeBar(Editor* editor, QWidget* canvas) : QFrame(canvas), mEditor(editor), mCanvas(canvas)
{
    setObjectName("LassoModeBar");
    setStyleSheet(
        "#LassoModeBar { background: #2b2c31; border: 1px solid #55565c; border-radius: 10px; }"
        "#LassoModeBar QToolButton { color: #d8d8dc; background: transparent; border: none;"
        " border-radius: 8px; padding: 6px 14px; font-size: 15px; }"
        "#LassoModeBar QToolButton:checked { background: #3d3f47; color: #4aa3ff; }");

    auto* h = new QHBoxLayout(this);
    h->setContentsMargins(4, 4, 4, 4);
    h->setSpacing(2);

    struct ShapeDef { PaintedIcons::Glyph glyph; const char* text; } shapes[3] = {
        {PaintedIcons::Lasso, "Free"},
        {PaintedIcons::Polygon, "Polygon"},
        {PaintedIcons::BrushShape, "Brush"},
    };
    for (int i = 0; i < 3; ++i)
    {
        auto* b = new QToolButton(this);
        b->setText(tr(shapes[i].text));
        b->setIcon(PaintedIcons::icon(shapes[i].glyph, QColor(216, 216, 220), 22));
        b->setIconSize(QSize(22, 22));
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setCheckable(true);
        b->setMinimumHeight(44);
        b->setFocusPolicy(Qt::NoFocus);
        mShapeButtons[i] = b;
        h->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, i]() { chooseShape(i + 1); });
    }
    mSeparator = new QFrame(this);
    mSeparator->setFrameShape(QFrame::VLine);
    mSeparator->setStyleSheet("color: #55565c;");
    h->addWidget(mSeparator);

    struct Def { PaintedIcons::Glyph glyph; const char* text; } defs[3] = {
        {PaintedIcons::Select, "Select"},
        {PaintedIcons::LassoFill, "Fill"},
        {PaintedIcons::LassoErase, "Erase"},
    };
    for (int i = 0; i < 3; ++i)
    {
        auto* b = new QToolButton(this);
        b->setText(tr(defs[i].text));
        b->setIcon(PaintedIcons::icon(defs[i].glyph, QColor(216, 216, 220), 22));
        b->setIconSize(QSize(22, 22));
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setCheckable(true);
        b->setMinimumHeight(44);
        b->setFocusPolicy(Qt::NoFocus);
        mButtons[i] = b;
        h->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, i]() { choose(i); });
    }
    mSizeLabel = new QLabel(tr("Size"), this);
    mSizeLabel->setStyleSheet("color: #d8d8dc; padding-left: 8px;");
    mSizeSlider = new QSlider(Qt::Horizontal, this);
    mSizeSlider->setRange(4, 200);
    mSizeSlider->setFixedWidth(110);
    mSizeSlider->setMinimumHeight(40);
    h->addWidget(mSizeLabel);
    h->addWidget(mSizeSlider);
    connect(mSizeSlider, &QSlider::valueChanged, this, [this](int v) {
        if (SelectTool* st = selectTool()) st->setBrushWidth(v);
    });
    canvas->installEventFilter(this);
    hide();
    connect(editor->tools(), &ToolManager::toolChanged, this, [this](ToolType) { refresh(); });
    connect(editor->tools(), &ToolManager::toolsReset, this, [this]() { refresh(); });
}

int LassoModeBar::storedAction()
{
    QSettings s("Pencil2D", "Pencil2D");
    return qBound(0, s.value("LassoAction", 1).toInt(), 2);
}

void LassoModeBar::storeAction(int action)
{
    QSettings s("Pencil2D", "Pencil2D");
    s.setValue("LassoAction", action);
}

SelectTool* LassoModeBar::selectTool() const
{
    return dynamic_cast<SelectTool*>(mEditor->tools()->getTool(SELECT));
}

void LassoModeBar::choose(int action)
{
    SelectTool* st = selectTool();
    if (!st) return;
    st->setAction(static_cast<SelectTool::Action>(action));
    if (st->shape() == SelectTool::Shape::Rectangle && action != 0) st->setShape(SelectTool::Shape::Lasso);
    if (action != 0) storeAction(action);
    refresh();
}

void LassoModeBar::chooseShape(int index)
{
    SelectTool* st = selectTool();
    if (!st) return;
    st->setShape(static_cast<SelectTool::Shape>(index));
    refresh();
}

void LassoModeBar::refresh()
{
    SelectTool* st = selectTool();
    if (st && !mConnected)
    {
        connect(st, &SelectTool::shapeChanged, this, [this](int) { refresh(); });
        mConnected = true;
    }
    const bool active = st && mEditor->tools()->currentTool() && mEditor->tools()->currentTool()->type() == SELECT
                        && (st->shape() != SelectTool::Shape::Rectangle || st->action() != SelectTool::Action::Select);
    if (active)
    {
        const int a = static_cast<int>(st->action());
        for (int i = 0; i < 3; ++i) mButtons[i]->setChecked(i == a);
        const int sh = static_cast<int>(st->shape());
        for (int i = 0; i < 3; ++i) mShapeButtons[i]->setChecked(sh == i + 1);
        const bool brush = st->shape() == SelectTool::Shape::Brush;
        mSizeLabel->setVisible(brush);
        mSizeSlider->setVisible(brush);
        { QSignalBlocker b(mSizeSlider); mSizeSlider->setValue(st->brushWidth()); }
        adjustSize();
        reposition();
        show();
        raise();
    }
    else
    {
        hide();
    }
}

void LassoModeBar::reposition()
{
    move((mCanvas->width() - width()) / 2, mCanvas->height() - height() - 28);
}

bool LassoModeBar::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == mCanvas && event->type() == QEvent::Resize && isVisible()) reposition();
    return QFrame::eventFilter(watched, event);
}
