#ifndef BRUSHENGINE_H
#define BRUSHENGINE_H

#include <functional>
#include <random>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPainterPath>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QColor>

/** Running state of one stamped stroke. */
struct BrushStrokeState
{
    qreal carry = 0;                 // distance left until the next dab
    std::mt19937 rng;
    BrushStrokeState() : rng(std::random_device{}()) {}
    void reset(unsigned seed = 0) { carry = 0; rng.seed(seed ? seed : std::random_device{}()); }
};

/** One brush: a tip image (or procedural shape) stamped along the stroke, or an outline-only stroke. */
class BrushDef
{
public:
    enum Mode { Stamp = 0, Outline = 1 };

    QString id;
    QString name;
    QString category = "Custom";
    QString shape = "round";         // procedural shape name, or "image" for an imported tip
    QString grainName = "none";      // none, paper, canvas, rough, or "image"
    int mode = Stamp;
    int hardness = 100;              // round tips: 0 (soft) .. 100 (hard)
    int seed = 1;
    qreal spacing = 0.15;            // distance between dabs as a fraction of the size
    qreal sizeJitter = 0;            // 0..1
    qreal rotation = 0;              // degrees
    qreal rotationJitter = 0;        // 0..1 (1 = any angle)
    bool followStroke = false;       // rotate the tip along the stroke direction
    qreal scatter = 0;               // random offset, fraction of size
    qreal flow = 1.0;                // opacity of one dab
    qreal flowJitter = 0;
    qreal grainScale = 1.0;
    qreal grainDepth = 0.0;          // 0 = no grain
    qreal outlineWidth = 2.0;        // Outline mode: line width in pixels
    bool outlineFill = false;        // Outline mode: fill the inside with the back color
    bool invertTip = false;

    bool builtin = false;
    QString file;                    // json file of a user brush

    QImage tip;                      // white tip with alpha, square (generated or imported)
    QImage grain;                    // grayscale texture 0..255 (255 = no grain effect)

    BrushDef() = default;

    void ensure() const;             // build tip / grain when missing
    QImage dab(const QColor& color, qreal size, qreal angleDeg, qreal flow, const QPointF& center, QPoint* topLeft) const;
    void walk(BrushStrokeState& st, const QPointF& a, const QPointF& b, qreal size, const QColor& color,
              const std::function<void(const QImage&, const QPoint&)>& onDab) const;
    QImage preview(const QSize& size, const QColor& color, qreal brushSize) const;

    QJsonObject toJson() const;
    static BrushDef fromJson(const QJsonObject& o);

    static QImage makeTip(const QString& shape, int hardness, int seed);
    static QImage makeGrain(const QString& name);
    static QPainterPath smoothOpenPath(const QPolygonF& points);
    static QImage tipFromImage(const QImage& source);   // any picture -> white tip with alpha

private:
    mutable QHash<int, QImage> mScaled;
};

/** All brushes: built in, from the user folder, imported. */
class BrushLibrary : public QObject
{
    Q_OBJECT
public:
    static BrushLibrary* instance();

    const QList<BrushDef>& all() const { return mBrushes; }
    const BrushDef* find(const QString& id) const;
    BrushDef* findMutable(const QString& id);
    const BrushDef* active() const;
    QString activeId() const { return mActiveId; }
    void setActive(const QString& id);            // empty id = the normal round brush

    // outline brush settings (line color is the front color)
    qreal lineWidth() const { return mLineWidth; }
    void setLineWidth(qreal w);
    bool fillEnabled() const { return mFillEnabled; }
    void setFillEnabled(bool on);
    QColor fillColor() const { return mFillColor; }
    // transparency of drawn strokes (Brush/Pen/Pencil): 0.05 .. 1.0, applied to the whole stroke at once
    qreal strokeOpacity() const { return mStrokeOpacity; }
    void setStrokeOpacity(qreal o);
    void setFillColor(const QColor& c);

    QString userFolder() const;
    void setUserFolder(const QString& folder);
    void reload();

    QString save(BrushDef def);                   // writes into the user folder, returns the id ("" on failure)
    bool remove(const QString& id);
    QString makeUniqueId(const QString& base) const;

    /** Import png/jpg/bmp tips, GIMP .gbr, Photoshop .abr, Procreate .brush/.brushset, Krita bundles, own packs. */
    int importFile(const QString& path, QString* message = nullptr);
    bool exportBrushes(const QStringList& ids, const QString& zipPath, QString* message = nullptr) const;
    static bool exportTipPng(const BrushDef& def, const QString& path);

    static QList<BrushDef> parseGbr(const QByteArray& data, const QString& fallbackName);
    static QList<BrushDef> parseAbr(const QByteArray& data, const QString& fallbackName);

signals:
    void outlineChanged();
    void strokeOpacityChanged();
    void changed();
    void activeChanged(const QString& id);

private:
    BrushLibrary();
    void addBuiltins();
    void loadUserFolder();
    QStringList writeBrushFiles(const BrushDef& def, const QString& folder) const;

    QList<BrushDef> mBrushes;
    QString mActiveId;
    qreal mLineWidth = 2.0;
    bool mFillEnabled = false;
    QColor mFillColor = Qt::white;
    qreal mStrokeOpacity = 1.0;
    void loadOutlineSettings();
};

#endif
