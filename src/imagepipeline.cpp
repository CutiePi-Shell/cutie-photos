#include "imagepipeline.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QTransform>
#include <algorithm>
#include <cmath>

namespace {

inline float clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}

inline int toByte(float v)
{
    return static_cast<int>(std::lround(clamp01(v) * 255.0f));
}

// Applies a named color-grading preset to a single RGB pixel in [0..1].
void applyFilterPreset(const QString &filterName, float &r, float &g, float &b)
{
    if (filterName == QLatin1String("vivid")) {
        const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        r = (luma + (r - luma) * 1.35f - 0.5f) * 1.12f + 0.5f;
        g = (luma + (g - luma) * 1.35f - 0.5f) * 1.12f + 0.5f;
        b = (luma + (b - luma) * 1.35f - 0.5f) * 1.12f + 0.5f;
    } else if (filterName == QLatin1String("warm")) {
        r = r * 1.10f + 0.03f;
        g = g * 1.02f + 0.01f;
        b = b * 0.88f;
    } else if (filterName == QLatin1String("cool")) {
        r = r * 0.88f;
        g = g * 1.00f + 0.01f;
        b = b * 1.12f + 0.03f;
    } else if (filterName == QLatin1String("bw")) {
        const float luma = 0.299f * r + 0.587f * g + 0.114f * b;
        const float bw = (luma - 0.5f) * 1.15f + 0.5f;
        r = g = b = bw;
    } else if (filterName == QLatin1String("sepia")) {
        const float sr = 0.393f * r + 0.769f * g + 0.189f * b;
        const float sg = 0.349f * r + 0.686f * g + 0.168f * b;
        const float sb = 0.272f * r + 0.534f * g + 0.131f * b;
        r = sr;
        g = sg;
        b = sb;
    } else if (filterName == QLatin1String("fade")) {
        const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        r = (luma + (r - luma) * 0.75f) * 0.85f + 0.10f;
        g = (luma + (g - luma) * 0.75f) * 0.85f + 0.10f;
        b = (luma + (b - luma) * 0.75f) * 0.85f + 0.12f;
    } else if (filterName == QLatin1String("dramatic")) {
        const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        r = (luma + (r - luma) * 0.72f - 0.5f) * 1.38f + 0.46f;
        g = (luma + (g - luma) * 0.72f - 0.5f) * 1.38f + 0.46f;
        b = (luma + (b - luma) * 0.72f - 0.5f) * 1.38f + 0.49f;
    }
}

// Fast 3x3 unsharp mask used for both Sharpness (fine edges) and Clarity (midtone punch).
QImage applyUnsharpMask(const QImage &src, float amount, bool midtoneOnly)
{
    const int w = src.width();
    const int h = src.height();
    if (w < 3 || h < 3 || amount <= 0.001f)
        return src;

    QImage dst = src.copy();
    for (int y = 1; y < h - 1; ++y) {
        const QRgb *prev = reinterpret_cast<const QRgb *>(src.constScanLine(y - 1));
        const QRgb *curr = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        const QRgb *next = reinterpret_cast<const QRgb *>(src.constScanLine(y + 1));
        QRgb *out = reinterpret_cast<QRgb *>(dst.scanLine(y));

        for (int x = 1; x < w - 1; ++x) {
            const QRgb c = curr[x];
            const int r = qRed(c);
            const int g = qGreen(c);
            const int b = qBlue(c);

            const int blurR = (qRed(prev[x]) + qRed(next[x]) + qRed(curr[x - 1]) + qRed(curr[x + 1]) + r) / 5;
            const int blurG = (qGreen(prev[x]) + qGreen(next[x]) + qGreen(curr[x - 1]) + qGreen(curr[x + 1]) + g) / 5;
            const int blurB = (qBlue(prev[x]) + qBlue(next[x]) + qBlue(curr[x - 1]) + qBlue(curr[x + 1]) + b) / 5;

            float k = amount;
            if (midtoneOnly) {
                // Weight strongest around 50% luminance to boost midtone micro-contrast.
                const float luma = (0.2126f * r + 0.7152f * g + 0.0722f * b) / 255.0f;
                const float midWeight = 1.0f - std::abs(luma - 0.5f) * 2.0f;
                k *= std::max(0.15f, midWeight);
            }

            const int nr = std::clamp(int(r + (r - blurR) * k), 0, 255);
            const int ng = std::clamp(int(g + (g - blurG) * k), 0, 255);
            const int nb = std::clamp(int(b + (b - blurB) * k), 0, 255);
            out[x] = qRgba(nr, ng, nb, qAlpha(c));
        }
    }
    return dst;
}

// Pixelates circular brush stamps along a mosaic stroke (ideal for hiding faces/text).
void applyMosaicStroke(QImage &img, const MarkupStroke &stroke)
{
    if (stroke.points.isEmpty())
        return;

    const int w = img.width();
    const int h = img.height();
    const int minDim = std::min(w, h);
    const int radius = std::max(8, int(std::lround(stroke.width * minDim * 1.4)));
    const int blockSize = std::max(6, minDim / 48);

    // Precompute a pixelated copy of the image once per stroke for clean aligned mosaic blocks.
    const int smallW = std::max(1, w / blockSize);
    const int smallH = std::max(1, h / blockSize);
    QImage pixelated = img.scaled(smallW, smallH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                          .scaled(w, h, Qt::IgnoreAspectRatio, Qt::FastTransformation);

    // Build a mask along the stroke path so overlapping stamps look smooth.
    QImage mask(w, h, QImage::Format_Alpha8);
    mask.fill(0);
    {
        QPainter mp(&mask);
        mp.setRenderHint(QPainter::Antialiasing, true);
        QPen pen(Qt::white, radius * 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        mp.setPen(pen);
        if (stroke.points.size() == 1) {
            const QPointF p(stroke.points[0].x() * w, stroke.points[0].y() * h);
            mp.drawPoint(p);
        } else {
            QPainterPath path;
            path.moveTo(stroke.points[0].x() * w, stroke.points[0].y() * h);
            for (int i = 1; i < stroke.points.size(); ++i)
                path.lineTo(stroke.points[i].x() * w, stroke.points[i].y() * h);
            mp.drawPath(path);
        }
    }

    for (int y = 0; y < h; ++y) {
        const uchar *mLine = mask.constScanLine(y);
        const QRgb *pLine = reinterpret_cast<const QRgb *>(pixelated.constScanLine(y));
        QRgb *dstLine = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            if (mLine[x] > 127)
                dstLine[x] = pLine[x];
        }
    }
}

// Paints pen, highlighter, arrow, rectangle, and text annotations onto the image.
void applyMarkupOverlays(QImage &img, const EditState &state)
{
    if (state.strokes.isEmpty() && state.texts.isEmpty())
        return;

    const int w = img.width();
    const int h = img.height();
    const qreal minDim = std::min(w, h);

    // 1. Apply mosaic strokes first so drawings/text can sit cleanly on top.
    for (const MarkupStroke &stroke : state.strokes) {
        if (stroke.tool == QLatin1String("mosaic"))
            applyMosaicStroke(img, stroke);
    }

    // 2. Paint vector strokes & text.
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    for (const MarkupStroke &stroke : state.strokes) {
        if (stroke.tool == QLatin1String("mosaic") || stroke.points.isEmpty())
            continue;

        QColor c = stroke.color;
        qreal penWidth = std::max(2.0, stroke.width * minDim);
        if (stroke.tool == QLatin1String("highlighter")) {
            c.setAlphaF(0.42);
            penWidth *= 2.4;
        }

        QPen pen(c, penWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);

        if (stroke.tool == QLatin1String("pen") || stroke.tool == QLatin1String("highlighter")) {
            if (stroke.points.size() == 1) {
                painter.drawPoint(QPointF(stroke.points[0].x() * w, stroke.points[0].y() * h));
            } else {
                QPainterPath path;
                path.moveTo(stroke.points[0].x() * w, stroke.points[0].y() * h);
                for (int i = 1; i < stroke.points.size(); ++i)
                    path.lineTo(stroke.points[i].x() * w, stroke.points[i].y() * h);
                painter.drawPath(path);
            }
        } else if (stroke.tool == QLatin1String("rect") && stroke.points.size() >= 2) {
            const QPointF p1(stroke.points.first().x() * w, stroke.points.first().y() * h);
            const QPointF p2(stroke.points.last().x() * w, stroke.points.last().y() * h);
            painter.drawRect(QRectF(p1, p2).normalized());
        } else if (stroke.tool == QLatin1String("arrow") && stroke.points.size() >= 2) {
            const QPointF p1(stroke.points.first().x() * w, stroke.points.first().y() * h);
            const QPointF p2(stroke.points.last().x() * w, stroke.points.last().y() * h);
            painter.drawLine(p1, p2);

            const double angle = std::atan2(p2.y() - p1.y(), p2.x() - p1.x());
            const double headLen = std::max(14.0, penWidth * 3.2);
            const QPointF h1(p2.x() - headLen * std::cos(angle - 0.5),
                             p2.y() - headLen * std::sin(angle - 0.5));
            const QPointF h2(p2.x() - headLen * std::cos(angle + 0.5),
                             p2.y() - headLen * std::sin(angle + 0.5));
            painter.drawLine(p2, h1);
            painter.drawLine(p2, h2);
        }
    }

    for (const TextAnnotation &label : state.texts) {
        if (label.text.trimmed().isEmpty())
            continue;
        QFont font(QStringLiteral("Lato"));
        font.setPixelSize(std::max(14, int(std::lround(label.size * h))));
        font.setBold(true);
        painter.setFont(font);

        const QPointF center(label.position.x() * w, label.position.y() * h);
        const QFontMetrics fm(font);
        const QRect textRect = fm.boundingRect(label.text);
        const QPointF drawPos(center.x() - textRect.width() / 2.0,
                              center.y() + textRect.height() / 3.0);

        // Subtle dark drop shadow keeps text legible over any photo.
        painter.setPen(QColor(0, 0, 0, 170));
        painter.drawText(drawPos + QPointF(2, 2), label.text);
        painter.setPen(label.color);
        painter.drawText(drawPos, label.text);
    }
}

} // namespace

namespace ImagePipeline {

QImage applyGeometry(const QImage &src, const EditState &state, bool applyCrop)
{
    QImage img = src;
    if (img.isNull())
        return img;

    // 1. 90-degree steps and flips.
    if (state.rotation != 0 || state.flipH || state.flipV) {
        QTransform transform;
        if (state.rotation != 0)
            transform.rotate(state.rotation);
        if (state.flipH || state.flipV)
            transform.scale(state.flipH ? -1.0 : 1.0, state.flipV ? -1.0 : 1.0);
        img = img.transformed(transform, Qt::SmoothTransformation);
    }

    // 2. Fine straighten (-45..+45 deg) with automatic zoom-in so no empty corner triangles show.
    if (!EditState::nearZero(state.straightenAngle)) {
        constexpr double kPi = 3.14159265358979323846;
        const double rad = std::abs(state.straightenAngle) * kPi / 180.0;
        const double w = img.width();
        const double h = img.height();
        const double cosA = std::cos(rad);
        const double sinA = std::sin(rad);

        // Scale needed so the original aspect-ratio frame stays completely filled.
        const double scaleW = (w * cosA + h * sinA) / w;
        const double scaleH = (w * sinA + h * cosA) / h;
        const double zoom = std::max(scaleW, scaleH);

        QImage rotated(img.size(), QImage::Format_ARGB32);
        rotated.fill(Qt::black);
        QPainter p(&rotated);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.translate(w / 2.0, h / 2.0);
        p.rotate(state.straightenAngle);
        p.scale(zoom, zoom);
        p.drawImage(QPointF(-w / 2.0, -h / 2.0), img);
        img = rotated;
    }

    // 3. Crop rectangle.
    if (applyCrop && (!EditState::nearZero(state.cropX) || !EditState::nearZero(state.cropY)
                      || !EditState::nearZero(state.cropW - 1.0) || !EditState::nearZero(state.cropH - 1.0))) {
        const int cx = std::clamp(int(std::lround(state.cropX * img.width())), 0, img.width() - 1);
        const int cy = std::clamp(int(std::lround(state.cropY * img.height())), 0, img.height() - 1);
        const int cw = std::clamp(int(std::lround(state.cropW * img.width())), 1, img.width() - cx);
        const int ch = std::clamp(int(std::lround(state.cropH * img.height())), 1, img.height() - cy);
        img = img.copy(cx, cy, cw, ch);
    }

    return img;
}

QImage applyAll(const QImage &src, const EditState &state, bool applyCrop)
{
    QImage img = applyGeometry(src, state, applyCrop);
    if (img.isNull())
        return img;
    if (img.format() != QImage::Format_ARGB32)
        img = img.convertToFormat(QImage::Format_ARGB32);

    const bool hasPixelEdits = !EditState::nearZero(state.brightness)
        || !EditState::nearZero(state.contrast)
        || !EditState::nearZero(state.saturation)
        || !EditState::nearZero(state.vibrance)
        || !EditState::nearZero(state.exposure)
        || !EditState::nearZero(state.warmth)
        || !EditState::nearZero(state.tint)
        || !EditState::nearZero(state.highlights)
        || !EditState::nearZero(state.shadows)
        || !EditState::nearZero(state.blackPoint)
        || !EditState::nearZero(state.vignette)
        || state.filterName != QLatin1String("original");

    if (hasPixelEdits) {
        const float exposureGain = std::pow(2.0f, float(state.exposure) * 1.5f);
        const float brightOffset = float(state.brightness) * 0.45f;
        const float contrastFactor = float(1.0 + state.contrast * 0.85);
        const float satFactor = float(1.0 + state.saturation);
        const float vibranceAmt = float(state.vibrance) * 0.75f;
        const float warmthAmt = float(state.warmth) * 0.22f;
        const float tintAmt = float(state.tint) * 0.18f;
        const float highAmt = float(state.highlights) * 0.35f;
        const float shadAmt = float(state.shadows) * 0.35f;
        const float blackAmt = float(state.blackPoint) * 0.25f;
        const float vigAmt = float(state.vignette) * 0.85f;
        const bool hasFilter = (state.filterName != QLatin1String("original"));

        const int w = img.width();
        const int h = img.height();
        const float invHalfW = w > 1 ? 2.0f / float(w - 1) : 0.0f;
        const float invHalfH = h > 1 ? 2.0f / float(h - 1) : 0.0f;

        for (int y = 0; y < h; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
            const float ny = float(y) * invHalfH - 1.0f;
            const float ny2 = ny * ny;

            for (int x = 0; x < w; ++x) {
                const QRgb px = line[x];
                const int a = qAlpha(px);
                float r = qRed(px) / 255.0f;
                float g = qGreen(px) / 255.0f;
                float b = qBlue(px) / 255.0f;

                // Exposure & brightness
                r = r * exposureGain + brightOffset;
                g = g * exposureGain + brightOffset;
                b = b * exposureGain + brightOffset;

                // Black point (crushes or lifts deepest shadows)
                if (blackAmt != 0.0f) {
                    const float denom = std::max(0.15f, 1.0f - blackAmt);
                    r = (r - blackAmt) / denom;
                    g = (g - blackAmt) / denom;
                    b = (b - blackAmt) / denom;
                }

                // Contrast around midpoint
                r = (r - 0.5f) * contrastFactor + 0.5f;
                g = (g - 0.5f) * contrastFactor + 0.5f;
                b = (b - 0.5f) * contrastFactor + 0.5f;

                // Highlights & shadows
                if (highAmt != 0.0f || shadAmt != 0.0f) {
                    const float luma = clamp01(0.2126f * r + 0.7152f * g + 0.0722f * b);
                    const float shadowMask = (1.0f - luma) * (1.0f - luma);
                    const float highMask = luma * luma;
                    const float delta = shadAmt * shadowMask + highAmt * highMask;
                    r += delta;
                    g += delta;
                    b += delta;
                }

                // Warmth (blue <-> amber) & Tint (green <-> magenta)
                if (warmthAmt != 0.0f || tintAmt != 0.0f) {
                    r += warmthAmt + tintAmt * 0.5f;
                    g += warmthAmt * 0.2f - tintAmt;
                    b += -warmthAmt + tintAmt * 0.5f;
                }

                // Vibrance: boosts muted colors more than already-saturated colors
                if (vibranceAmt != 0.0f) {
                    const float maxC = std::max({r, g, b});
                    const float minC = std::min({r, g, b});
                    const float currentSat = maxC - minC;
                    const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                    const float boost = 1.0f + vibranceAmt * (1.0f - clamp01(currentSat));
                    r = luma + (r - luma) * boost;
                    g = luma + (g - luma) * boost;
                    b = luma + (b - luma) * boost;
                }

                // Saturation
                if (satFactor != 1.0f) {
                    const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                    r = luma + (r - luma) * satFactor;
                    g = luma + (g - luma) * satFactor;
                    b = luma + (b - luma) * satFactor;
                }

                // Named filter preset
                if (hasFilter)
                    applyFilterPreset(state.filterName, r, g, b);

                // Vignette
                if (vigAmt > 0.0f) {
                    const float nx = float(x) * invHalfW - 1.0f;
                    const float dist2 = nx * nx + ny2;
                    const float factor = std::max(0.0f, 1.0f - vigAmt * dist2 * 0.55f);
                    r *= factor;
                    g *= factor;
                    b *= factor;
                }

                line[x] = qRgba(toByte(r), toByte(g), toByte(b), a);
            }
        }
    }

    if (state.clarity > 0.001)
        img = applyUnsharpMask(img, float(state.clarity) * 1.4f, true);

    if (state.sharpness > 0.001)
        img = applyUnsharpMask(img, float(state.sharpness) * 1.6f, false);

    applyMarkupOverlays(img, state);
    return img;
}

QImage renderFilterThumbnail(const QImage &smallBase, const QString &filterName)
{
    if (smallBase.isNull() || filterName == QLatin1String("original"))
        return smallBase;

    QImage img = (smallBase.format() == QImage::Format_ARGB32)
        ? smallBase.copy()
        : smallBase.convertToFormat(QImage::Format_ARGB32);

    const int w = img.width();
    const int h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb px = line[x];
            float r = qRed(px) / 255.0f;
            float g = qGreen(px) / 255.0f;
            float b = qBlue(px) / 255.0f;
            applyFilterPreset(filterName, r, g, b);
            line[x] = qRgba(toByte(r), toByte(g), toByte(b), qAlpha(px));
        }
    }
    return img;
}

EditState computeAutoEnhance(const QImage &src, const EditState &current)
{
    EditState next = current;
    if (src.isNull())
        return next;

    // Analyze luminance histogram on a small sample to keep Auto Enhance instant.
    QImage sample = (src.width() > 256 || src.height() > 256)
        ? src.scaled(256, 256, Qt::KeepAspectRatio, Qt::FastTransformation)
        : src;
    if (sample.format() != QImage::Format_ARGB32)
        sample = sample.convertToFormat(QImage::Format_ARGB32);

    int hist[256] = {0};
    double lumaSum = 0.0;
    double satSum = 0.0;
    const int total = sample.width() * sample.height();

    for (int y = 0; y < sample.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(sample.constScanLine(y));
        for (int x = 0; x < sample.width(); ++x) {
            const float r = qRed(line[x]) / 255.0f;
            const float g = qGreen(line[x]) / 255.0f;
            const float b = qBlue(line[x]) / 255.0f;
            const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            ++hist[std::clamp(int(luma * 255.0f), 0, 255)];
            lumaSum += luma;
            satSum += (std::max({r, g, b}) - std::min({r, g, b}));
        }
    }

    if (total <= 0)
        return next;

    // Find 2nd and 98th percentile luminance to measure dynamic range.
    int acc = 0;
    int lowBin = 0;
    int highBin = 255;
    for (int i = 0; i < 256; ++i) {
        acc += hist[i];
        if (acc <= total * 0.02)
            lowBin = i;
        if (acc <= total * 0.98)
            highBin = i;
    }

    const double meanLuma = lumaSum / double(total);
    const double meanSat = satSum / double(total);
    const double spread = (highBin - lowBin) / 255.0;

    // Gentle, natural-looking auto corrections.
    next.brightness = std::clamp((0.50 - meanLuma) * 0.55, -0.30, 0.35);
    next.contrast = std::clamp((0.88 - spread) * 0.65, 0.05, 0.40);
    next.shadows = (lowBin < 18 && meanLuma < 0.48) ? 0.22 : 0.08;
    next.highlights = (highBin > 240) ? -0.18 : 0.0;
    next.vibrance = std::clamp((0.32 - meanSat) * 0.85, 0.08, 0.35);
    next.clarity = 0.12;
    return next;
}

} // namespace ImagePipeline
