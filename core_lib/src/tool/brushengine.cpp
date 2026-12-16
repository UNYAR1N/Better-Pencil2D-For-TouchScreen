#include "brushengine.h"

#include <QBuffer>
#include <QDirIterator>
#include <QSet>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QRadialGradient>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtMath>

#include "qminiz.h"

namespace {

const int TIP = 192;

// ---------- small noise helpers (deterministic) ----------
struct Noise
{
    std::mt19937 rng;
    explicit Noise(int seed) : rng(static_cast<unsigned>(seed * 7919 + 13)) {}
    qreal rnd() { return std::uniform_real_distribution<qreal>(0.0, 1.0)(rng); }
    qreal rnd(qreal a, qreal b) { return a + (b - a) * rnd(); }
};

// value noise on a grid of cells x cells, returns 0..1
QVector<float> valueNoise(int w, int h, int cells, int seed)
{
    Noise n(seed);
    const int gw = cells + 2, gh = cells + 2;
    QVector<float> grid(gw * gh);
    for (float& g : grid) g = static_cast<float>(n.rnd());
    QVector<float> out(w * h);
    for (int y = 0; y < h; ++y)
    {
        const float fy = static_cast<float>(y) * cells / h;
        const int iy = static_cast<int>(fy);
        float ty = fy - iy; ty = ty * ty * (3 - 2 * ty);
        for (int x = 0; x < w; ++x)
        {
            const float fx = static_cast<float>(x) * cells / w;
            const int ix = static_cast<int>(fx);
            float tx = fx - ix; tx = tx * tx * (3 - 2 * tx);
            const float a = grid[iy * gw + ix], b = grid[iy * gw + ix + 1];
            const float c = grid[(iy + 1) * gw + ix], d = grid[(iy + 1) * gw + ix + 1];
            out[y * w + x] = (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
        }
    }
    return out;
}

QImage newTip() { QImage i(TIP, TIP, QImage::Format_ARGB32_Premultiplied); i.fill(Qt::transparent); return i; }

QImage fromAlpha(const QVector<float>& a)   // alpha 0..1 -> white tip
{
    QImage i = newTip();
    for (int y = 0; y < TIP; ++y)
    {
        QRgb* line = reinterpret_cast<QRgb*>(i.scanLine(y));
        for (int x = 0; x < TIP; ++x)
        {
            const int v = qBound(0, qRound(a[y * TIP + x] * 255), 255);
            line[x] = qRgba(v, v, v, v);
        }
    }
    return i;
}

QVector<float> radial(qreal hardness)   // soft round falloff, 0..1
{
    QVector<float> a(TIP * TIP);
    const qreal c = (TIP - 1) / 2.0, r = TIP / 2.0 - 1;
    const qreal h = qBound(0.0, hardness / 100.0, 0.995);
    for (int y = 0; y < TIP; ++y)
        for (int x = 0; x < TIP; ++x)
        {
            const qreal d = qSqrt((x - c) * (x - c) + (y - c) * (y - c)) / r;
            qreal v;
            if (d >= 1.0) v = 0; else if (d <= h) v = 1; else { const qreal t = (d - h) / (1.0 - h); v = 1.0 - t * t * (3 - 2 * t); }
            a[y * TIP + x] = static_cast<float>(v);
        }
    return a;
}

QImage paintShape(const std::function<void(QPainter&)>& draw, bool blur = false)
{
    QImage i = newTip();
    QPainter p(&i);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.translate(TIP / 2.0, TIP / 2.0);
    p.scale(TIP / 200.0, TIP / 200.0);       // design space: -100..100
    draw(p);
    p.end();
    Q_UNUSED(blur)
    return i;
}

QImage multiplyAlpha(const QImage& tip, const QVector<float>& mask)
{
    QImage i = tip.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < TIP; ++y)
    {
        QRgb* line = reinterpret_cast<QRgb*>(i.scanLine(y));
        for (int x = 0; x < TIP; ++x)
        {
            const float f = mask[y * TIP + x];
            line[x] = qRgba(qRound(qRed(line[x]) * f), qRound(qGreen(line[x]) * f), qRound(qBlue(line[x]) * f), qRound(qAlpha(line[x]) * f));
        }
    }
    return i;
}

QPainterPath leafPath()
{
    QPainterPath p;
    p.moveTo(0, 95);
    p.cubicTo(-70, 55, -70, -45, 0, -95);
    p.cubicTo(70, -45, 70, 55, 0, 95);
    return p;
}

}  // namespace

// ===================== tips =====================

QImage BrushDef::makeTip(const QString& shape, int hardness, int seed)
{
    Noise n(seed);
    if (shape == "square")
        return paintShape([](QPainter& p) { p.drawRect(QRectF(-85, -85, 170, 170)); });
    if (shape == "flat")
        return paintShape([](QPainter& p) { p.drawRoundedRect(QRectF(-95, -38, 190, 76), 12, 12); });
    if (shape == "diamond")
        return paintShape([](QPainter& p) { p.drawPolygon(QPolygonF() << QPointF(0, -95) << QPointF(80, 0) << QPointF(0, 95) << QPointF(-80, 0)); });
    if (shape == "star")
        return paintShape([](QPainter& p) {
            QPolygonF s; for (int i = 0; i < 10; ++i) { const qreal r = (i % 2) ? 40 : 95, a = -M_PI / 2 + i * M_PI / 5; s << QPointF(r * qCos(a), r * qSin(a)); }
            p.drawPolygon(s); });
    if (shape == "heart")
        return paintShape([](QPainter& p) {
            QPainterPath h; h.moveTo(0, 85); h.cubicTo(-120, 0, -70, -90, 0, -35); h.cubicTo(70, -90, 120, 0, 0, 85); p.drawPath(h); });
    if (shape == "leaf" || shape == "leaf2")
        return paintShape([shape](QPainter& p) {
            p.drawPath(leafPath());
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            p.setPen(QPen(Qt::black, 4.5, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(0, 90), QPointF(0, -70));
            for (int i = -2; i <= 2; ++i) if (i) { const qreal y = i * 28; p.drawLine(QPointF(0, y + 26), QPointF(i > 0 ? 38 : -38, y - 2)); (void)shape; }
        });
    if (shape == "grass")
        return paintShape([&n](QPainter& p) {
            for (int b = -2; b <= 2; ++b)
            {
                QPainterPath blade; const qreal x0 = b * 26, lean = b * 14 + n.rnd(-12, 12), top = -90 + qAbs(b) * 14 + n.rnd(-8, 8);
                blade.moveTo(x0 - 9, 95); blade.quadTo(x0 - 4, 0, x0 + lean, top); blade.quadTo(x0 + 6, 0, x0 + 9, 95); blade.closeSubpath(); p.drawPath(blade);
            } });
    if (shape == "petal")
        return paintShape([](QPainter& p) {
            QPainterPath pt; pt.moveTo(0, 92); pt.cubicTo(-90, 40, -70, -80, -14, -92); pt.lineTo(0, -66); pt.lineTo(14, -92); pt.cubicTo(70, -80, 90, 40, 0, 92); p.drawPath(pt); });
    if (shape == "flower")
        return paintShape([](QPainter& p) {
            for (int i = 0; i < 5; ++i) { p.save(); p.rotate(i * 72); p.drawEllipse(QRectF(-24, -95, 48, 74)); p.restore(); }
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut); p.drawEllipse(QRectF(-12, -12, 24, 24)); });
    if (shape == "snow")
        return paintShape([](QPainter& p) {
            p.setBrush(Qt::NoBrush); p.setPen(QPen(Qt::white, 8, Qt::SolidLine, Qt::RoundCap));
            for (int i = 0; i < 6; ++i) { p.save(); p.rotate(i * 60); p.drawLine(QPointF(0, 0), QPointF(0, -90)); p.drawLine(QPointF(0, -55), QPointF(-22, -75)); p.drawLine(QPointF(0, -55), QPointF(22, -75)); p.restore(); } });
    if (shape == "ring")
        return paintShape([](QPainter& p) {
            p.drawEllipse(QRectF(-90, -90, 180, 180)); p.setCompositionMode(QPainter::CompositionMode_DestinationOut); p.drawEllipse(QRectF(-76, -76, 152, 152));
            p.setCompositionMode(QPainter::CompositionMode_SourceOver); p.drawEllipse(QRectF(-52, -62, 30, 20)); });
    if (shape == "dots")
        return paintShape([](QPainter& p) {
            for (int y = -3; y <= 3; ++y) for (int x = -3; x <= 3; ++x) if (x * x + y * y <= 10) p.drawEllipse(QPointF(x * 26, y * 26), 9.0 - 0.6 * qSqrt(x * x + y * y), 9.0 - 0.6 * qSqrt(x * x + y * y)); });
    if (shape == "hatch")
        return paintShape([](QPainter& p) {
            p.setBrush(Qt::NoBrush); p.setPen(QPen(Qt::white, 7, Qt::SolidLine, Qt::RoundCap));
            for (int i = -4; i <= 4; ++i) p.drawLine(QPointF(i * 22 - 60, 95), QPointF(i * 22 + 60, -95)); });
    if (shape == "splatter")
        return paintShape([&n](QPainter& p) {
            for (int i = 0; i < 46; ++i) { const qreal a = n.rnd(0, 2 * M_PI), d = qPow(n.rnd(), 0.6) * 90, r = n.rnd(2.0, 15.0) * (1.0 - d / 140);
                p.drawEllipse(QPointF(d * qCos(a), d * qSin(a)), r, r); } });
    if (shape == "bristle")
        return paintShape([&n](QPainter& p) {
            p.setBrush(Qt::NoBrush);
            for (int i = 0; i < 38; ++i) { const qreal x = n.rnd(-88, 88), h = qSqrt(qMax(0.0, 8100 - x * x)); p.setPen(QPen(QColor(255, 255, 255, qRound(n.rnd(110, 255))), n.rnd(2.0, 6.0), Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(x, -h * n.rnd(0.6, 1.0)), QPointF(x + n.rnd(-4, 4), h * n.rnd(0.6, 1.0))); } });
    if (shape == "chalk" || shape == "charcoal" || shape == "pencilgrain" || shape == "sponge")
    {
        QVector<float> base = radial(shape == "pencilgrain" ? 55 : 35);
        QVector<float> fine = valueNoise(TIP, TIP, shape == "sponge" ? 14 : 48, seed);
        QVector<float> mid = valueNoise(TIP, TIP, 10, seed + 5);
        QVector<float> mask(TIP * TIP);
        const float cut = shape == "charcoal" ? 0.42f : shape == "chalk" ? 0.38f : shape == "sponge" ? 0.5f : 0.46f;
        for (int i = 0; i < mask.size(); ++i)
        {
            float v = fine[i] * 0.7f + mid[i] * 0.3f;
            v = qBound(0.0f, (v - cut) * 4.0f, 1.0f);
            mask[i] = base[i] * v;
        }
        QImage t = fromAlpha(mask);
        if (shape == "charcoal")
        {
            // streaky: stretch horizontally
            QImage streak = t.scaled(TIP / 3, TIP, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).scaled(TIP, TIP, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            return streak;
        }
        return t;
    }
    if (shape == "wash" || shape == "blob" || shape == "wetblob")
    {
        // irregular soft pool: radius wobbles, inside is mottled like pigment in water
        QVector<float> wob = valueNoise(TIP, TIP, 5, seed + 9);
        QVector<float> mott = valueNoise(TIP, TIP, 9, seed + 3);
        QVector<float> a(TIP * TIP);
        const qreal c = (TIP - 1) / 2.0, r = TIP / 2.0 - 2;
        for (int y = 0; y < TIP; ++y)
            for (int x = 0; x < TIP; ++x)
            {
                const qreal d = qSqrt((x - c) * (x - c) + (y - c) * (y - c)) / r;
                const qreal edge = 0.72 + 0.28 * wob[y * TIP + x];
                qreal v = qBound(0.0, (edge - d) / 0.12, 1.0);
                v *= (shape == "wetblob") ? (0.55 + 0.25 * mott[y * TIP + x] + 0.4 * qBound(0.0, (d - 0.6) / 0.3, 1.0) * v) : (0.75 + 0.25 * mott[y * TIP + x]);
                a[y * TIP + x] = static_cast<float>(qBound(0.0, v, 1.0));
            }
        return fromAlpha(a);
    }
    if (shape == "cloud")
    {
        QImage i = newTip(); QPainter p(&i); p.setPen(Qt::NoPen);
        for (int k = 0; k < 16; ++k)
        {
            const qreal a = n.rnd(0, 2 * M_PI), d = n.rnd(0, 55), r = n.rnd(28, 55);
            QRadialGradient g(QPointF(TIP / 2 + d * qCos(a), TIP / 2 + d * qSin(a)), r);
            g.setColorAt(0, QColor(255, 255, 255, 120)); g.setColorAt(1, QColor(255, 255, 255, 0));
            p.setBrush(g); p.drawEllipse(QPointF(TIP / 2 + d * qCos(a), TIP / 2 + d * qSin(a)), r, r);
        }
        return i;
    }
    if (shape == "dryink")   // dry brush: streaky bristles with broken ends
    {
        QVector<float> a = radial(60), col = valueNoise(TIP, 1, 44, seed), brk = valueNoise(TIP, TIP, 12, seed + 2);
        QVector<float> m(TIP * TIP);
        for (int y = 0; y < TIP; ++y)
            for (int x = 0; x < TIP; ++x)
                m[y * TIP + x] = a[y * TIP + x] * qBound(0.0f, (col[x] - 0.3f) * 3.2f, 1.0f) * qBound(0.0f, (brk[y * TIP + x] - 0.15f) * 3.0f, 1.0f);
        return fromAlpha(m);
    }
    // default: round with hardness
    return fromAlpha(radial(hardness));
}

QImage BrushDef::makeGrain(const QString& name)
{
    const int G = 128;
    QImage g(G, G, QImage::Format_Grayscale8);
    if (name == "canvas")
    {
        QVector<float> fine = valueNoise(G, G, 64, 11);
        for (int y = 0; y < G; ++y) { uchar* l = g.scanLine(y); for (int x = 0; x < G; ++x) {
            const float weave = 0.5f + 0.25f * qSin(x * 2 * M_PI / 4.0) + 0.25f * qSin(y * 2 * M_PI / 4.0);
            l[x] = static_cast<uchar>(qBound(0.0f, 255.0f * (0.35f * weave + 0.65f * (0.4f + 0.6f * fine[y * G + x])), 255.0f)); } }
        return g;
    }
    const int cells = name == "rough" ? 22 : 56;
    QVector<float> a = valueNoise(G, G, cells, 21), b = valueNoise(G, G, cells / 2, 22);
    for (int y = 0; y < G; ++y) { uchar* l = g.scanLine(y); for (int x = 0; x < G; ++x) {
        const float v = a[y * G + x] * 0.6f + b[y * G + x] * 0.4f;
        l[x] = static_cast<uchar>(qBound(0.0f, 255.0f * qBound(0.0f, (v - 0.25f) * 1.9f, 1.0f), 255.0f)); } }
    return g;
}

QImage BrushDef::tipFromImage(const QImage& source)
{
    if (source.isNull()) return QImage();
    QImage src = source.convertToFormat(QImage::Format_ARGB32);
    // use the alpha channel when it carries the shape, otherwise the brightness
    int minA = 255, maxA = 0;
    qint64 lum = 0; qint64 cnt = 0;
    for (int y = 0; y < src.height(); y += qMax(1, src.height() / 64))
        for (int x = 0; x < src.width(); x += qMax(1, src.width() / 64))
        {
            const QRgb p = src.pixel(x, y);
            minA = qMin(minA, qAlpha(p)); maxA = qMax(maxA, qAlpha(p));
            lum += qGray(p); ++cnt;
        }
    const bool useAlpha = (maxA - minA) > 40;
    const bool darkInk = !useAlpha && cnt > 0 && (lum / cnt) > 128;   // black on white -> ink is dark
    const int side = qMax(src.width(), src.height());
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const int ox = (side - src.width()) / 2, oy = (side - src.height()) / 2;
    for (int y = 0; y < src.height(); ++y)
        for (int x = 0; x < src.width(); ++x)
        {
            const QRgb p = src.pixel(x, y);
            int a;
            if (useAlpha) a = qAlpha(p);
            else { a = darkInk ? 255 - qGray(p) : qGray(p); a = a * qAlpha(p) / 255; }
            out.setPixel(x + ox, y + oy, qRgba(a, a, a, a));
        }
    if (side > 512) out = out.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return out;
}

void BrushDef::ensure() const
{
    BrushDef* self = const_cast<BrushDef*>(this);
    if (tip.isNull()) self->tip = makeTip(shape, hardness, seed);
    if (grain.isNull() && grainName != "none" && grainName != "image") self->grain = makeGrain(grainName);
}

// ===================== dab =====================

QImage BrushDef::dab(const QColor& color, qreal size, qreal angleDeg, qreal flowValue, const QPointF& center, QPoint* topLeft) const
{
    ensure();
    const int sz = qMax(1, qRound(size));
    QImage scaled;
    auto it = mScaled.constFind(sz);
    if (it != mScaled.constEnd()) scaled = it.value();
    else
    {
        QImage base = tip;
        if (invertTip)
        {
            base = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < base.height(); ++y) { QRgb* l = reinterpret_cast<QRgb*>(base.scanLine(y)); for (int x = 0; x < base.width(); ++x) { const int a = 255 - qAlpha(l[x]); l[x] = qRgba(a, a, a, a); } }
        }
        scaled = base.scaled(sz, sz, Qt::IgnoreAspectRatio, sz < TIP ? Qt::SmoothTransformation : Qt::SmoothTransformation);
        if (mScaled.size() > 40) mScaled.clear();
        mScaled.insert(sz, scaled);
    }
    if (!qFuzzyIsNull(angleDeg))
    {
        QTransform t; t.rotate(angleDeg);
        scaled = scaled.transformed(t, Qt::SmoothTransformation);
    }
    QImage out(scaled.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    {
        QPainter p(&out);
        p.setOpacity(qBound(0.0, flowValue, 1.0));
        p.drawImage(0, 0, scaled);
        p.setOpacity(1.0);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(out.rect(), color);
    }
    const QPoint tl(qRound(center.x() - out.width() / 2.0), qRound(center.y() - out.height() / 2.0));
    if (topLeft) *topLeft = tl;

    if (grainDepth > 0.001 && !grain.isNull())
    {
        const qreal sc = qMax(0.05, grainScale);
        const int gw = grain.width(), gh = grain.height();
        for (int y = 0; y < out.height(); ++y)
        {
            QRgb* line = reinterpret_cast<QRgb*>(out.scanLine(y));
            const int wy = static_cast<int>(qFloor((tl.y() + y) / sc));
            const uchar* g = grain.constScanLine(((wy % gh) + gh) % gh);
            for (int x = 0; x < out.width(); ++x)
            {
                if (!qAlpha(line[x])) continue;
                const int wx = static_cast<int>(qFloor((tl.x() + x) / sc));
                const qreal f = 1.0 - grainDepth * (1.0 - g[((wx % gw) + gw) % gw] / 255.0);
                line[x] = qRgba(qRound(qRed(line[x]) * f), qRound(qGreen(line[x]) * f), qRound(qBlue(line[x]) * f), qRound(qAlpha(line[x]) * f));
            }
        }
    }
    return out;
}

void BrushDef::walk(BrushStrokeState& st, const QPointF& a, const QPointF& b, qreal size, const QColor& color,
                    const std::function<void(const QImage&, const QPoint&)>& onDab) const
{
    const QPointF d = b - a;
    const qreal dist = qSqrt(d.x() * d.x() + d.y() * d.y());
    const qreal step = qMax(0.7, spacing * size);
    const qreal dirAngle = dist > 0.0001 ? qRadiansToDegrees(qAtan2(d.y(), d.x())) : 0.0;
    auto rnd = [&st]() { return std::uniform_real_distribution<qreal>(0.0, 1.0)(st.rng); };
    qreal s = st.carry;
    int guard = 0;
    while (s <= dist + 1e-6 && guard++ < 4000)
    {
        QPointF p = dist > 0.0001 ? a + d * (s / dist) : a;
        const qreal sz = qMax(1.0, size * (1.0 - sizeJitter * rnd()));
        qreal ang = rotation + (followStroke ? dirAngle + 90.0 : 0.0) + rotationJitter * (rnd() * 2.0 - 1.0) * 180.0;
        if (scatter > 0)
        {
            const qreal r = scatter * size * qSqrt(rnd()), t = rnd() * 2 * M_PI;
            p += QPointF(r * qCos(t), r * qSin(t));
        }
        const qreal fl = flow * (1.0 - flowJitter * rnd());
        QPoint tl;
        const QImage img = dab(color, sz, ang, fl, p, &tl);
        onDab(img, tl);
        s += step;
    }
    st.carry = qMax<qreal>(0.0, s - dist);
}

QImage BrushDef::preview(const QSize& size, const QColor& color, qreal brushSize) const
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainterPath path;
    path.moveTo(size.width() * 0.07, size.height() * 0.68);
    path.cubicTo(size.width() * 0.3, size.height() * 0.05, size.width() * 0.6, size.height() * 1.0, size.width() * 0.93, size.height() * 0.32);
    const qreal sz = qMin<qreal>(brushSize, size.height() * 0.72);
    if (mode == Outline)
    {
        QPainterPathStroker st; st.setWidth(sz * 0.7); st.setCapStyle(Qt::RoundCap); st.setJoinStyle(Qt::RoundJoin);
        const QPainterPath region = st.createStroke(path).simplified();
        QPainter p(&img); p.setRenderHint(QPainter::Antialiasing, true);
        if (outlineFill) { p.setPen(Qt::NoPen); p.setBrush(QColor(color.red() / 2, color.green() / 2, color.blue() / 2, 200)); p.drawPath(region); }
        p.setBrush(Qt::NoBrush); p.setPen(QPen(color, qMax<qreal>(1.2, outlineWidth), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.drawPath(region);
        return img;
    }
    BrushStrokeState st; st.reset(12345);
    QPainter p(&img);
    QPointF prev = path.pointAtPercent(0);
    for (int i = 0; i <= 120; ++i)
    {
        const QPointF cur = path.pointAtPercent(i / 120.0);
        walk(st, prev, cur, sz, color, [&p](const QImage& dab, const QPoint& tl) { p.drawImage(tl, dab); });
        prev = cur;
    }
    return img;
}

QPainterPath BrushDef::smoothOpenPath(const QPolygonF& pts)
{
    QPainterPath path;
    const int n = pts.size();
    if (n == 0) return path;
    path.moveTo(pts[0]);
    if (n == 1) { path.lineTo(pts[0] + QPointF(0.01, 0)); return path; }
    if (n == 2) { path.lineTo(pts[1]); return path; }
    path.lineTo((pts[0] + pts[1]) / 2.0);
    for (int i = 1; i < n - 1; ++i) path.quadTo(pts[i], (pts[i] + pts[i + 1]) / 2.0);
    path.lineTo(pts[n - 1]);
    return path;
}

// ===================== json =====================

QJsonObject BrushDef::toJson() const
{
    QJsonObject o;
    o["format"] = "pencil2d-brush";
    o["version"] = 1;
    o["name"] = name; o["category"] = category; o["shape"] = shape; o["grain"] = grainName;
    o["mode"] = mode; o["hardness"] = hardness; o["seed"] = seed; o["spacing"] = spacing;
    o["sizeJitter"] = sizeJitter; o["rotation"] = rotation; o["rotationJitter"] = rotationJitter;
    o["followStroke"] = followStroke; o["scatter"] = scatter; o["flow"] = flow; o["flowJitter"] = flowJitter;
    o["grainScale"] = grainScale; o["grainDepth"] = grainDepth; o["outlineWidth"] = outlineWidth;
    o["outlineFill"] = outlineFill; o["invertTip"] = invertTip;
    return o;
}

BrushDef BrushDef::fromJson(const QJsonObject& o)
{
    BrushDef d;
    d.name = o["name"].toString("Brush"); d.category = o["category"].toString("Custom");
    d.shape = o["shape"].toString("round"); d.grainName = o["grain"].toString("none");
    d.mode = o["mode"].toInt(0); d.hardness = o["hardness"].toInt(100); d.seed = o["seed"].toInt(1);
    d.spacing = qBound(0.01, o["spacing"].toDouble(0.15), 4.0);
    d.sizeJitter = qBound(0.0, o["sizeJitter"].toDouble(0), 1.0);
    d.rotation = o["rotation"].toDouble(0); d.rotationJitter = qBound(0.0, o["rotationJitter"].toDouble(0), 1.0);
    d.followStroke = o["followStroke"].toBool(false); d.scatter = qBound(0.0, o["scatter"].toDouble(0), 5.0);
    d.flow = qBound(0.02, o["flow"].toDouble(1), 1.0); d.flowJitter = qBound(0.0, o["flowJitter"].toDouble(0), 1.0);
    d.grainScale = qBound(0.1, o["grainScale"].toDouble(1), 20.0); d.grainDepth = qBound(0.0, o["grainDepth"].toDouble(0), 1.0);
    d.outlineWidth = qBound(0.3, o["outlineWidth"].toDouble(2), 100.0); d.outlineFill = o["outlineFill"].toBool(false);
    d.invertTip = o["invertTip"].toBool(false);
    return d;
}

// ===================== library =====================

BrushLibrary* BrushLibrary::instance()
{
    static BrushLibrary* lib = new BrushLibrary();
    return lib;
}

BrushLibrary::BrushLibrary()
{
    loadOutlineSettings();
    reload();
    QSettings s("Pencil2D", "Pencil2D");
    mActiveId = s.value("ActiveBrushId", "").toString();
    if (!mActiveId.isEmpty() && !find(mActiveId)) mActiveId.clear();
}

const BrushDef* BrushLibrary::find(const QString& id) const
{
    for (const BrushDef& b : mBrushes) if (b.id == id) return &b;
    return nullptr;
}

BrushDef* BrushLibrary::findMutable(const QString& id)
{
    for (BrushDef& b : mBrushes) if (b.id == id) return &b;
    return nullptr;
}

const BrushDef* BrushLibrary::active() const
{
    return mActiveId.isEmpty() ? nullptr : find(mActiveId);
}

void BrushLibrary::loadOutlineSettings()
{
    QSettings s("Pencil2D", "Pencil2D");
    mLineWidth = qBound(0.3, s.value("OutlineLineWidth", 2.0).toDouble(), 100.0);
    mFillEnabled = s.value("OutlineFillOn", false).toBool();
    mFillColor = QColor(s.value("OutlineFillColor", "#ffffff").toString());
    if (!mFillColor.isValid()) mFillColor = Qt::white;
    mStrokeOpacity = qBound(0.05, s.value("StrokeOpacity", 1.0).toDouble(), 1.0);
}

void BrushLibrary::setLineWidth(qreal w)
{
    mLineWidth = qBound(0.3, w, 100.0);
    QSettings("Pencil2D", "Pencil2D").setValue("OutlineLineWidth", mLineWidth);
    emit outlineChanged();
}

void BrushLibrary::setFillEnabled(bool on)
{
    mFillEnabled = on;
    QSettings("Pencil2D", "Pencil2D").setValue("OutlineFillOn", on);
    emit outlineChanged();
}

void BrushLibrary::setFillColor(const QColor& c)
{
    mFillColor = c;
    QSettings("Pencil2D", "Pencil2D").setValue("OutlineFillColor", c.name());
    emit outlineChanged();
}

void BrushLibrary::setActive(const QString& id)
{
    const QString v = find(id) ? id : QString();
    if (const BrushDef* d = find(v))
    {
        if (d->mode == BrushDef::Outline) { setLineWidth(d->outlineWidth); setFillEnabled(d->outlineFill); }
    }
    if (v == mActiveId) return;
    mActiveId = v;
    QSettings s("Pencil2D", "Pencil2D");
    s.setValue("ActiveBrushId", mActiveId);
    emit activeChanged(mActiveId);
}

QString BrushLibrary::userFolder() const
{
    QSettings s("Pencil2D", "Pencil2D");
    QString f = s.value("BrushFolder").toString();
    if (f.isEmpty()) f = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/brushes";
    return f;
}

void BrushLibrary::setUserFolder(const QString& folder)
{
    QSettings s("Pencil2D", "Pencil2D");
    s.setValue("BrushFolder", folder);
    reload();
}

void BrushLibrary::reload()
{
    mBrushes.clear();
    addBuiltins();
    loadUserFolder();
    emit changed();
}

QString BrushLibrary::makeUniqueId(const QString& base) const
{
    QString clean;
    for (QChar c : base.toLower()) clean += (c.isLetterOrNumber() && c.unicode() < 128) ? c : QChar('-');
    clean = clean.left(40);
    if (clean.isEmpty() || clean.count('-') == clean.size()) clean = "brush";
    QString id = "user:" + clean;
    int n = 2;
    while (find(id)) id = QString("user:%1-%2").arg(clean).arg(n++);
    return id;
}

void BrushLibrary::loadUserFolder()
{
    QDir dir(userFolder());
    if (!dir.exists()) return;
    const QStringList files = dir.entryList(QStringList() << "*.brush.json", QDir::Files, QDir::Name);
    for (const QString& fn : files)
    {
        QFile f(dir.filePath(fn));
        if (!f.open(QIODevice::ReadOnly)) continue;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) continue;
        BrushDef d = BrushDef::fromJson(doc.object());
        d.id = "user:" + fn.left(fn.size() - QString(".brush.json").size());
        d.file = dir.filePath(fn);
        d.builtin = false;
        const QString base = dir.filePath(fn.left(fn.size() - QString(".brush.json").size()));
        if (d.shape == "image")
        {
            d.tip = QImage(base + ".tip.png");
            if (d.tip.isNull()) continue;
        }
        if (d.grainName == "image")
        {
            QImage g(base + ".grain.png");
            if (!g.isNull()) d.grain = g.convertToFormat(QImage::Format_Grayscale8);
            else d.grainName = "none";
        }
        mBrushes.append(d);
    }
}

QStringList BrushLibrary::writeBrushFiles(const BrushDef& def, const QString& folder) const
{
    QStringList written;
    QDir dir(folder);
    if (!dir.mkpath(".")) return written;
    const QString baseName = def.id.startsWith("user:") ? def.id.mid(5) : def.id;
    const QString base = dir.filePath(baseName);
    if (def.shape == "image" && !def.tip.isNull())
    {
        if (def.tip.save(base + ".tip.png", "PNG")) written << baseName + ".tip.png";
    }
    if (def.grainName == "image" && !def.grain.isNull())
    {
        if (def.grain.save(base + ".grain.png", "PNG")) written << baseName + ".grain.png";
    }
    QFile f(base + ".brush.json");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        f.write(QJsonDocument(def.toJson()).toJson(QJsonDocument::Indented));
        written << baseName + ".brush.json";
    }
    return written;
}

QString BrushLibrary::save(BrushDef def)
{
    if (def.name.trimmed().isEmpty()) def.name = "Brush";
    if (def.id.isEmpty() || !def.id.startsWith("user:")) def.id = makeUniqueId(def.name);
    def.builtin = false;
    def.ensure();
    if (def.shape != "image" && def.grainName == "image") { /* keep */ }
    if (writeBrushFiles(def, userFolder()).isEmpty()) return QString();
    BrushDef* existing = findMutable(def.id);
    def.file = userFolder() + "/" + def.id.mid(5) + ".brush.json";
    if (existing) *existing = def; else mBrushes.append(def);
    emit changed();
    if (mActiveId == def.id) emit activeChanged(mActiveId);
    return def.id;
}

bool BrushLibrary::remove(const QString& id)
{
    const BrushDef* b = find(id);
    if (!b || b->builtin) return false;
    const QString base = userFolder() + "/" + id.mid(5);
    QFile::remove(base + ".brush.json"); QFile::remove(base + ".tip.png"); QFile::remove(base + ".grain.png");
    if (mActiveId == id) setActive(QString());
    for (int i = 0; i < mBrushes.size(); ++i) if (mBrushes[i].id == id) { mBrushes.removeAt(i); break; }
    emit changed();
    return true;
}

bool BrushLibrary::exportTipPng(const BrushDef& def, const QString& path)
{
    def.ensure();
    QImage out(def.tip.size(), QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.drawImage(0, 0, def.tip);
    return out.save(path, "PNG");
}

bool BrushLibrary::exportBrushes(const QStringList& ids, const QString& zipPath, QString* message) const
{
    QTemporaryDir tmp;
    if (!tmp.isValid()) { if (message) *message = "Cannot create a temporary folder."; return false; }
    QStringList files;
    for (const QString& id : ids)
    {
        const BrushDef* b = find(id);
        if (!b) continue;
        BrushDef copy = *b;
        copy.ensure();
        if (copy.shape != "image") { /* procedural: only json needed, tip regenerates */ }
        copy.id = "user:" + id.mid(id.indexOf(':') + 1).replace(':', '-');
        for (const QString& rel : writeBrushFiles(copy, tmp.path())) files << QDir(tmp.path()).filePath(rel);
    }
    if (files.isEmpty()) { if (message) *message = "Nothing to export."; return false; }
    const Status st = MiniZ::compressFolder(zipPath, tmp.path(), files, "application/x-pencil2d-brushes");
    if (!st.ok()) { if (message) *message = "Could not write the file."; return false; }
    if (message) *message = QString("Exported %1 brush(es).").arg(ids.size());
    return true;
}

// ===================== import =====================

static quint32 be32(const uchar* p) { return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3]; }
static quint16 be16(const uchar* p) { return static_cast<quint16>((p[0] << 8) | p[1]); }

QList<BrushDef> BrushLibrary::parseGbr(const QByteArray& data, const QString& fallbackName)
{
    QList<BrushDef> out;
    const uchar* d = reinterpret_cast<const uchar*>(data.constData());
    const int n = data.size();
    if (n < 28) return out;
    const quint32 headerSize = be32(d), version = be32(d + 4), w = be32(d + 8), h = be32(d + 12), bytes = be32(d + 16);
    if (w == 0 || h == 0 || w > 4096 || h > 4096 || headerSize > static_cast<quint32>(n)) return out;
    qint64 pos = headerSize;
    quint32 spacing = 25; QString name = fallbackName;
    if (version >= 2 && n >= 28 && memcmp(d + 20, "GIMP", 4) == 0)
    {
        spacing = be32(d + 24);
        if (headerSize > 28) name = QString::fromUtf8(data.mid(28, static_cast<int>(headerSize) - 28)).trimmed().remove(QChar(0));
    }
    else if (version == 1)
    {
        name = QString::fromUtf8(data.mid(20, static_cast<int>(headerSize) - 20)).trimmed().remove(QChar(0));
    }
    if (bytes != 1 && bytes != 4 && bytes != 2 && bytes != 3) return out;
    if (pos + static_cast<qint64>(w) * h * bytes > n) return out;
    QImage tip(static_cast<int>(w), static_cast<int>(h), QImage::Format_ARGB32);
    const uchar* px = d + pos;
    for (quint32 y = 0; y < h; ++y)
        for (quint32 x = 0; x < w; ++x)
        {
            const uchar* q = px + (y * w + x) * bytes;
            int a;
            if (bytes == 1) a = q[0];                          // GIMP mask: 255 = full coverage
            else if (bytes == 2) a = q[1];
            else if (bytes == 3) a = 255 - qGray(q[0], q[1], q[2]);
            else a = q[3];
            tip.setPixel(static_cast<int>(x), static_cast<int>(y), qRgba(a, a, a, a));
        }
    BrushDef b;
    b.name = name.isEmpty() ? fallbackName : name;
    b.shape = "image";
    b.tip = BrushDef::tipFromImage(tip);
    b.spacing = qBound(0.02, spacing / 100.0, 3.0);
    b.category = "Imported";
    out.append(b);
    return out;
}

// Photoshop brush presets (.abr): version 1/2 sampled brushes and version 6+ ("8BIM samp") sampled tips.
static QImage abrReadImage(const uchar* d, int n, int& pos, int top, int left, int bottom, int right, int depth, int comp)
{
    const int w = right - left, h = bottom - top;
    if (w <= 0 || h <= 0 || w > 8000 || h > 8000 || (depth != 8 && depth != 16)) return QImage();
    const int bpp = depth / 8;
    QImage img(w, h, QImage::Format_Grayscale8);
    QByteArray row;
    if (comp == 0)
    {
        if (static_cast<qint64>(pos) + static_cast<qint64>(w) * h * bpp > n) return QImage();
        for (int y = 0; y < h; ++y)
        {
            uchar* l = img.scanLine(y);
            for (int x = 0; x < w; ++x) l[x] = d[pos + (y * w + x) * bpp];
        }
        pos += w * h * bpp;
        return img;
    }
    if (comp == 1)
    {
        // PackBits: first the table of compressed row sizes (2 bytes each), then the rows
        if (static_cast<qint64>(pos) + 2 * h > n) return QImage();
        QVector<int> sizes(h);
        for (int y = 0; y < h; ++y) sizes[y] = be16(d + pos + 2 * y);
        pos += 2 * h;
        for (int y = 0; y < h; ++y)
        {
            const int rowBytes = w * bpp;
            QByteArray rowData; rowData.reserve(rowBytes);
            int p = pos; const int end = pos + sizes[y];
            if (end > n) return QImage();
            while (p < end && rowData.size() < rowBytes)
            {
                const int c = static_cast<qint8>(d[p++]);
                if (c >= 0) { const int cnt = c + 1; for (int k = 0; k < cnt && p < end; ++k) rowData.append(static_cast<char>(d[p++])); }
                else if (c != -128) { const int cnt = 1 - c; if (p >= end) break; const char v = static_cast<char>(d[p++]); rowData.append(QByteArray(cnt, v)); }
            }
            pos = end;
            if (rowData.size() < rowBytes) rowData.append(QByteArray(rowBytes - rowData.size(), 0));
            uchar* l = img.scanLine(y);
            for (int x = 0; x < w; ++x) l[x] = static_cast<uchar>(rowData[x * bpp]);
        }
        return img;
    }
    return QImage();
}

QList<BrushDef> BrushLibrary::parseAbr(const QByteArray& data, const QString& fallbackName)
{
    QList<BrushDef> out;
    const uchar* d = reinterpret_cast<const uchar*>(data.constData());
    const int n = data.size();
    if (n < 8) return out;
    const int version = be16(d);
    auto addTip = [&](const QImage& gray, const QString& name, qreal spacing) {
        if (gray.isNull()) return;
        QImage argb(gray.size(), QImage::Format_ARGB32);
        for (int y = 0; y < gray.height(); ++y) for (int x = 0; x < gray.width(); ++x) { const int a = qGray(gray.pixel(x, y)); argb.setPixel(x, y, qRgba(a, a, a, a)); }
        BrushDef b; b.name = name; b.shape = "image"; b.tip = BrushDef::tipFromImage(argb); b.spacing = qBound(0.02, spacing, 3.0); b.category = "Imported";
        out.append(b);
    };
    if (version == 1 || version == 2)
    {
        const int count = be16(d + 2);
        int pos = 4;
        for (int i = 0; i < count && pos + 6 <= n; ++i)
        {
            const int type = be16(d + pos); const int size = static_cast<int>(be32(d + pos + 2)); pos += 6;
            const int next = pos + size;
            if (size < 0 || next > n) break;
            if (type == 2)
            {
                int p = pos + 4;                       // misc
                const qreal spacing = be16(d + p) / 100.0; p += 2;
                QString name = QString("%1 %2").arg(fallbackName).arg(i + 1);
                if (version == 2)
                {
                    const int len = static_cast<int>(be32(d + p)); p += 4;
                    QString nm; for (int k = 0; k < len && p + 1 < next; ++k) { nm += QChar(be16(d + p)); p += 2; }
                    nm.remove(QChar(0)); if (!nm.isEmpty()) name = nm;
                }
                p += 1;                                // antialiasing
                p += 8;                                // short bounds
                const int top = static_cast<int>(be32(d + p)), left = static_cast<int>(be32(d + p + 4)), bottom = static_cast<int>(be32(d + p + 8)), right = static_cast<int>(be32(d + p + 12));
                p += 16;
                const int depth = be16(d + p); p += 2;
                const int comp = d[p]; p += 1;
                addTip(abrReadImage(d, n, p, top, left, bottom, right, depth, comp), name, spacing);
            }
            pos = next;
        }
        return out;
    }
    // version 6+: blocks "8BIM" + key + length; the 'samp' block holds the bitmap tips
    const QByteArray samp("samp");
    int idx = data.indexOf("8BIMsamp");
    if (idx < 0) return out;
    int pos = idx + 8;
    if (pos + 4 > n) return out;
    const int sectionLen = static_cast<int>(be32(d + pos)); pos += 4;
    const int sectionEnd = qMin(n, pos + sectionLen);
    int index = 0;
    while (pos + 4 < sectionEnd)
    {
        const int itemLen = static_cast<int>(be32(d + pos));
        const int itemStart = pos + 4;
        int itemEnd = itemStart + itemLen;
        if (itemLen <= 0 || itemEnd > n) break;
        // key is a pascal string, then some header bytes; find the bounds that make sense
        const int keyLen = d[itemStart];
        int base = itemStart + 1 + keyLen;
        QImage tip;
        for (int skip : {10, 9, 8, 11, 12, 0, 4, 2})
        {
            int p = base + skip;
            if (p + 23 > itemEnd) continue;
            const int top = static_cast<int>(be32(d + p)), left = static_cast<int>(be32(d + p + 4)), bottom = static_cast<int>(be32(d + p + 8)), right = static_cast<int>(be32(d + p + 12));
            const int depth = be16(d + p + 16);
            const int comp = d[p + 18];
            if (bottom - top < 2 || right - left < 2 || (comp != 0 && comp != 1)) continue;
            // the next bounds block (second copy) precedes the pixel data in some files
            int q = p + 19;
            tip = abrReadImage(d, itemEnd, q, top, left, bottom, right, depth, comp);
            if (tip.isNull()) { q = p + 19 + 0; continue; }
            break;
        }
        addTip(tip, QString("%1 %2").arg(fallbackName).arg(++index), 0.25);
        pos = itemEnd;
        pos = (pos + 3) & ~3;      // items are padded to 4 bytes
    }
    return out;
}

static QString baseNameOf(const QString& path) { return QFileInfo(path).completeBaseName(); }

int BrushLibrary::importFile(const QString& path, QString* message)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    const QString name = baseNameOf(path);
    int count = 0;
    QStringList notes;

    auto addDef = [&](BrushDef d) {
        if (d.name.trimmed().isEmpty()) d.name = name;
        if (d.category.isEmpty() || d.category == "Custom") d.category = "Imported";
        if (!save(d).isEmpty()) ++count;
    };

    auto importImageTip = [&](const QImage& img, const QString& nm, const QImage& grain = QImage()) {
        if (img.isNull()) return;
        BrushDef d; d.name = nm; d.shape = "image"; d.tip = BrushDef::tipFromImage(img); d.spacing = 0.2; d.category = "Imported";
        if (!grain.isNull()) { d.grain = grain.convertToFormat(QImage::Format_Grayscale8); d.grainName = "image"; d.grainDepth = 0.6; }
        addDef(d);
    };

    if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "webp" || ext == "tif" || ext == "tiff")
    {
        importImageTip(QImage(path), name);
    }
    else if (ext == "gbr" || ext == "gih")
    {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) for (const BrushDef& d : parseGbr(f.readAll(), name)) addDef(d);
    }
    else if (ext == "abr")
    {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly))
        {
            const QList<BrushDef> list = parseAbr(f.readAll(), name);
            for (const BrushDef& d : list) addDef(d);
            if (list.isEmpty()) notes << "No bitmap brushes were found in this .abr file (computed brushes are not supported).";
        }
    }
    else
    {
        // archives: own packs, Procreate (.brush, .brushset), Krita bundles, plain zips of tips
        QTemporaryDir tmp;
        if (tmp.isValid() && MiniZ::uncompressFolder(path, tmp.path() + "/x").ok())
        {
            QDir root(tmp.path());
            QStringList own;
            QDirIterator* dummy = nullptr; Q_UNUSED(dummy)
            QStringList all;
            std::function<void(const QString&)> scan = [&](const QString& dirPath) {
                QDir dir(dirPath);
                for (const QFileInfo& fi : dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
                {
                    if (fi.isDir()) scan(fi.absoluteFilePath()); else all << fi.absoluteFilePath();
                }
            };
            scan(tmp.path());
            QSet<QString> used;
            for (const QString& f : all)
            {
                if (!f.endsWith(".brush.json")) continue;
                QFile jf(f);
                if (!jf.open(QIODevice::ReadOnly)) continue;
                const QJsonDocument doc = QJsonDocument::fromJson(jf.readAll());
                if (!doc.isObject()) continue;
                BrushDef d = BrushDef::fromJson(doc.object());
                const QString stem = f.left(f.size() - QString(".brush.json").size());
                if (d.shape == "image") d.tip = QImage(stem + ".tip.png");
                if (d.grainName == "image") d.grain = QImage(stem + ".grain.png").convertToFormat(QImage::Format_Grayscale8);
                used << f << stem + ".tip.png" << stem + ".grain.png";
                if (d.shape == "image" && d.tip.isNull()) continue;
                d.id.clear();
                addDef(d);
            }
            // Procreate: folders containing Shape.png (+ Grain.png)
            int shapeCount = 0, shapeIndex = 0;
            for (const QString& f : all) if (QFileInfo(f).fileName().compare("Shape.png", Qt::CaseInsensitive) == 0) ++shapeCount;
            for (const QString& f : all)
            {
                if (QFileInfo(f).fileName().compare("Shape.png", Qt::CaseInsensitive) != 0) continue;
                const QString dir = QFileInfo(f).absolutePath();
                QImage grain; const QString gp = dir + "/Grain.png";
                if (QFile::exists(gp)) { grain = QImage(gp); used << gp; }
                used << f;
                const QString nm = shapeCount > 1 ? name + " " + QString::number(++shapeIndex) : name;
                importImageTip(QImage(f), nm, grain);
            }
            for (const QString& f : all)
            {
                if (used.contains(f)) continue;
                const QString e = QFileInfo(f).suffix().toLower();
                if (e == "png" || e == "jpg" || e == "jpeg" || e == "bmp")
                {
                    const QString fn = QFileInfo(f).fileName().toLower();
                    if (fn.contains("thumb") || fn.contains("preview") || fn.contains("icon")) continue;
                    importImageTip(QImage(f), baseNameOf(f));
                }
                else if (e == "gbr") { QFile bf(f); if (bf.open(QIODevice::ReadOnly)) for (const BrushDef& d : parseGbr(bf.readAll(), baseNameOf(f))) addDef(d); }
                else if (e == "abr") { QFile bf(f); if (bf.open(QIODevice::ReadOnly)) for (const BrushDef& d : parseAbr(bf.readAll(), baseNameOf(f))) addDef(d); }
            }
        }
        else notes << "This file is not a supported brush archive.";
    }
    if (message)
    {
        *message = count > 0 ? QString("Imported %1 brush(es).").arg(count) : QString("Nothing could be imported from this file.");
        if (!notes.isEmpty()) *message += " " + notes.join(" ");
    }
    return count;
}

// ===================== built in brushes =====================

void BrushLibrary::addBuiltins()
{
    struct P { const char* cat; const char* name; const char* shape; int hard; qreal spacing, sizeJit, rot, rotJit; bool follow; qreal scatter, flow, flowJit; const char* grain; qreal gScale, gDepth; };
    static const P table[] = {
        // category   name                shape         hard  spacing sJit  rot  rJit follow scat  flow  fJit grain     gSc  gDepth
        {"Pencil",    "Graphite",         "pencilgrain", 100, 0.10,  0.0,  0,   0.0, false, 0.00, 0.75, 0.1, "paper",   1.0, 0.55},
        {"Pencil",    "Soft graphite",    "pencilgrain", 100, 0.08,  0.0,  0,   0.0, false, 0.00, 0.40, 0.1, "paper",   1.0, 0.65},
        {"Pencil",    "6B pencil",        "pencilgrain", 100, 0.07,  0.1,  0,   0.5, false, 0.02, 0.85, 0.1, "rough",   1.0, 0.60},
        {"Pencil",    "Colored pencil",   "pencilgrain", 100, 0.07,  0.05, 0,   0.5, false, 0.03, 0.60, 0.2, "canvas",  1.0, 0.65},
        {"Pencil",    "Mechanical",       "round",       100, 0.08,  0.0,  0,   0.0, false, 0.00, 1.00, 0.0, "none",    1.0, 0.0},
        {"Pencil",    "Crayon",           "chalk",       100, 0.08,  0.1,  0,   1.0, false, 0.04, 0.85, 0.1, "rough",   1.0, 0.75},
        {"Pen",       "Technical pen",    "round",       100, 0.06,  0.0,  0,   0.0, false, 0.00, 1.00, 0.0, "none",    1.0, 0.0},
        {"Pen",       "Marker",           "flat",        100, 0.08,  0.0,  45,  0.0, false, 0.00, 0.85, 0.0, "none",    1.0, 0.0},
        {"Pen",       "Brush pen",        "round",        85, 0.05,  0.08, 0,   0.0, false, 0.00, 1.00, 0.0, "none",    1.0, 0.0},
        {"Pen",       "Calligraphy",      "flat",        100, 0.05,  0.0,  35,  0.0, false, 0.00, 1.00, 0.0, "none",    1.0, 0.0},
        {"Pen",       "Dry ink",          "dryink",      100, 0.10,  0.05, 0,   0.0, true,  0.00, 0.95, 0.1, "none",    1.0, 0.0},
        {"Pen",       "Square nib",       "square",      100, 0.07,  0.0,  30,  0.0, false, 0.00, 1.00, 0.0, "none",    1.0, 0.0},
        {"Watercolor","Watercolor wash",  "wash",        100, 0.12,  0.10, 0,   1.0, false, 0.03, 0.16, 0.2, "paper",   1.0, 0.45},
        {"Watercolor","Wet watercolor",   "wetblob",     100, 0.10,  0.10, 0,   1.0, false, 0.02, 0.22, 0.2, "paper",   1.0, 0.35},
        {"Watercolor","Soft wash",        "wash",        100, 0.07,  0.05, 0,   1.0, false, 0.00, 0.09, 0.1, "none",    1.0, 0.0},
        {"Watercolor","Ink wash",         "wash",        100, 0.07,  0.15, 0,   1.0, false, 0.00, 0.32, 0.2, "paper",   1.0, 0.30},
        {"Watercolor","Dry watercolor",   "dryink",      100, 0.12,  0.10, 0,   0.0, true,  0.00, 0.32, 0.2, "rough",   1.0, 0.70},
        {"Watercolor","Splash",           "splatter",    100, 1.00,  0.60, 0,   1.0, false, 0.70, 0.65, 0.3, "none",    1.0, 0.0},
        {"Paint",     "Oil bristle",      "bristle",     100, 0.06,  0.05, 0,   0.0, true,  0.00, 0.90, 0.1, "canvas",  1.0, 0.35},
        {"Paint",     "Flat oil",         "flat",        100, 0.07,  0.0,  0,   0.0, true,  0.00, 0.92, 0.0, "rough",   1.0, 0.35},
        {"Paint",     "Impasto",          "bristle",     100, 0.05,  0.10, 0,   0.0, true,  0.00, 1.00, 0.0, "canvas",  1.0, 0.65},
        {"Paint",     "Gouache",          "round",        80, 0.08,  0.0,  0,   0.0, false, 0.00, 0.92, 0.0, "paper",   1.0, 0.25},
        {"Paint",     "Sponge",           "sponge",      100, 0.40,  0.20, 0,   1.0, false, 0.10, 0.70, 0.2, "none",    1.0, 0.0},
        {"Paint",     "Palette knife",    "flat",        100, 0.03,  0.0,  0,   0.0, true,  0.00, 1.00, 0.0, "rough",   1.0, 0.20},
        {"Charcoal",  "Charcoal",         "charcoal",    100, 0.10,  0.05, 0,   0.0, true,  0.00, 0.80, 0.1, "rough",   1.0, 0.55},
        {"Charcoal",  "Chalk",            "chalk",       100, 0.09,  0.05, 0,   1.0, false, 0.02, 0.85, 0.1, "rough",   1.0, 0.65},
        {"Charcoal",  "Pastel",           "chalk",       100, 0.08,  0.10, 0,   1.0, false, 0.03, 0.60, 0.2, "canvas",  1.0, 0.75},
        {"Charcoal",  "Soft charcoal",    "charcoal",    100, 0.07,  0.10, 0,   0.0, true,  0.00, 0.40, 0.2, "paper",   1.0, 0.60},
        {"Texture",   "Stipple",          "dots",        100, 0.60,  0.30, 0,   1.0, false, 0.20, 0.90, 0.1, "none",    1.0, 0.0},
        {"Texture",   "Halftone",         "dots",        100, 0.95,  0.0,  0,   0.0, false, 0.00, 1.00, 0.0, "none",    1.0, 0.0},
        {"Texture",   "Cross hatch",      "hatch",       100, 0.55,  0.0,  0,   0.0, true,  0.00, 0.90, 0.0, "none",    1.0, 0.0},
        {"Texture",   "Sand",             "splatter",    100, 0.35,  0.50, 0,   1.0, false, 0.50, 0.80, 0.3, "none",    1.0, 0.0},
        {"Texture",   "Clouds",           "cloud",       100, 0.16,  0.20, 0,   1.0, false, 0.10, 0.25, 0.3, "none",    1.0, 0.0},
        {"Texture",   "Paper grain",      "sponge",      100, 0.12,  0.10, 0,   1.0, false, 0.00, 0.60, 0.2, "paper",   1.0, 0.50},
        {"Nature",    "Leaf",             "leaf",        100, 0.85,  0.30, 0,   0.15,true,  0.15, 1.00, 0.0, "none",    1.0, 0.0},
        {"Nature",    "Leaf scatter",     "leaf",        100, 1.40,  0.50, 0,   1.0, false, 1.00, 1.00, 0.0, "none",    1.0, 0.0},
        {"Nature",    "Grass",            "grass",       100, 0.45,  0.30, 0,   0.1, false, 0.30, 1.00, 0.0, "none",    1.0, 0.0},
        {"Nature",    "Sakura petals",    "petal",       100, 1.20,  0.40, 0,   1.0, false, 0.80, 0.95, 0.1, "none",    1.0, 0.0},
        {"Nature",    "Flowers",          "flower",      100, 1.60,  0.40, 0,   1.0, false, 0.50, 1.00, 0.0, "none",    1.0, 0.0},
        {"Nature",    "Snow",             "snow",        100, 1.50,  0.60, 0,   1.0, false, 1.00, 0.95, 0.1, "none",    1.0, 0.0},
        {"Shapes",    "Stars",            "star",        100, 1.30,  0.40, 0,   1.0, false, 0.50, 1.00, 0.0, "none",    1.0, 0.0},
        {"Shapes",    "Hearts",           "heart",       100, 1.30,  0.40, 0,   0.2, false, 0.40, 1.00, 0.0, "none",    1.0, 0.0},
        {"Shapes",    "Bubbles",          "ring",        100, 1.20,  0.60, 0,   0.0, false, 0.70, 0.90, 0.1, "none",    1.0, 0.0},
        {"Shapes",    "Diamonds",         "diamond",     100, 1.10,  0.30, 0,   0.3, false, 0.30, 1.00, 0.0, "none",    1.0, 0.0},
        {"Shapes",    "Squares",          "square",      100, 1.10,  0.30, 0,   1.0, false, 0.30, 1.00, 0.0, "none",    1.0, 0.0},
    };
    auto slug = [](const QString& s) { QString o; for (QChar c : s.toLower()) o += (c.isLetterOrNumber() && c.unicode() < 128) ? c : QChar('-'); return o; };
    for (const P& p : table)
    {
        BrushDef d;
        d.id = "builtin:" + slug(p.name); d.name = p.name; d.category = p.cat; d.shape = p.shape; d.hardness = p.hard;
        d.spacing = p.spacing; d.sizeJitter = p.sizeJit; d.rotation = p.rot; d.rotationJitter = p.rotJit; d.followStroke = p.follow;
        d.scatter = p.scatter; d.flow = p.flow; d.flowJitter = p.flowJit; d.grainName = p.grain; d.grainScale = p.gScale; d.grainDepth = p.gDepth;
        d.seed = 3 + static_cast<int>(slug(p.name).size()); d.builtin = true;
        mBrushes.append(d);
    }
    struct O { const char* name; qreal width; bool fill; };
    static const O outlines[] = { {"Outline 1px", 1.0, false}, {"Outline 2px", 2.0, false}, {"Outline 4px", 4.0, false},
                                  {"Outline + fill", 2.5, true}, {"Bold outline + fill", 6.0, true} };
    for (const O& o : outlines)
    {
        BrushDef d; d.id = "builtin:" + slug(o.name); d.name = o.name; d.category = "Outline"; d.mode = BrushDef::Outline;
        d.outlineWidth = o.width; d.outlineFill = o.fill; d.builtin = true; mBrushes.append(d);
    }
}

void BrushLibrary::setStrokeOpacity(qreal o)
{
    o = qBound<qreal>(0.05, o, 1.0);
    if (qAbs(o - mStrokeOpacity) < 0.0001) return;
    mStrokeOpacity = o;
    QSettings s("Pencil2D", "Pencil2D");
    s.setValue("StrokeOpacity", o);
    emit strokeOpacityChanged();
}
