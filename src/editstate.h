#ifndef EDITSTATE_H
#define EDITSTATE_H

#include <QColor>
#include <QPointF>
#include <QString>
#include <QVector>
#include <cmath>

// Normalized (0.0 .. 1.0) drawing or mosaic stroke on top of the photo.
struct MarkupStroke {
    // Supported tools: "pen", "highlighter", "arrow", "rect", "mosaic"
    QString tool;
    QColor color = Qt::red;
    qreal width = 0.012; // Relative to image shortest side
    QVector<QPointF> points;

    bool operator==(const MarkupStroke &o) const
    {
        return tool == o.tool && color == o.color
            && std::abs(width - o.width) < 1e-4 && points == o.points;
    }
};

// Normalized (0.0 .. 1.0) text label placed on the photo.
struct TextAnnotation {
    QString text;
    QPointF position = QPointF(0.5, 0.5);
    QColor color = Qt::white;
    qreal size = 0.05; // Relative to image height

    bool operator==(const TextAnnotation &o) const
    {
        return text == o.text && position == o.position
            && color == o.color && std::abs(size - o.size) < 1e-4;
    }
};

// Single immutable-style snapshot of every non-destructive edit.
// Storing the whole state in one plain struct keeps Undo/Redo trivial.
struct EditState {
    // Tone & color adjustments (-1.0 .. 1.0 unless noted)
    qreal brightness = 0.0;
    qreal contrast = 0.0;
    qreal saturation = 0.0;
    qreal vibrance = 0.0;
    qreal exposure = 0.0;
    qreal warmth = 0.0;
    qreal tint = 0.0;
    qreal highlights = 0.0;
    qreal shadows = 0.0;
    qreal blackPoint = 0.0;
    qreal clarity = 0.0;     // 0.0 .. 1.0
    qreal sharpness = 0.0;   // 0.0 .. 1.0
    qreal vignette = 0.0;    // 0.0 .. 1.0

    // Filter preset: original, vivid, warm, cool, bw, sepia, fade, dramatic
    QString filterName = QStringLiteral("original");

    // Geometry
    int rotation = 0;           // 0, 90, 180, 270
    qreal straightenAngle = 0.0; // -45.0 .. +45.0 degrees
    bool flipH = false;
    bool flipV = false;

    // Normalized crop box (0.0 .. 1.0)
    qreal cropX = 0.0;
    qreal cropY = 0.0;
    qreal cropW = 1.0;
    qreal cropH = 1.0;

    // Markup & mosaic overlays (stored in post-geometry normalized coordinates)
    QVector<MarkupStroke> strokes;
    QVector<TextAnnotation> texts;

    static bool nearZero(qreal v) { return std::abs(v) < 0.001; }

    bool isIdentity() const
    {
        return nearZero(brightness) && nearZero(contrast) && nearZero(saturation)
            && nearZero(vibrance) && nearZero(exposure) && nearZero(warmth)
            && nearZero(tint) && nearZero(highlights) && nearZero(shadows)
            && nearZero(blackPoint) && nearZero(clarity) && nearZero(sharpness)
            && nearZero(vignette) && filterName == QLatin1String("original")
            && rotation == 0 && nearZero(straightenAngle) && !flipH && !flipV
            && nearZero(cropX) && nearZero(cropY)
            && nearZero(cropW - 1.0) && nearZero(cropH - 1.0)
            && strokes.isEmpty() && texts.isEmpty();
    }

    bool operator==(const EditState &o) const
    {
        return nearZero(brightness - o.brightness)
            && nearZero(contrast - o.contrast)
            && nearZero(saturation - o.saturation)
            && nearZero(vibrance - o.vibrance)
            && nearZero(exposure - o.exposure)
            && nearZero(warmth - o.warmth)
            && nearZero(tint - o.tint)
            && nearZero(highlights - o.highlights)
            && nearZero(shadows - o.shadows)
            && nearZero(blackPoint - o.blackPoint)
            && nearZero(clarity - o.clarity)
            && nearZero(sharpness - o.sharpness)
            && nearZero(vignette - o.vignette)
            && filterName == o.filterName
            && rotation == o.rotation
            && nearZero(straightenAngle - o.straightenAngle)
            && flipH == o.flipH
            && flipV == o.flipV
            && nearZero(cropX - o.cropX)
            && nearZero(cropY - o.cropY)
            && nearZero(cropW - o.cropW)
            && nearZero(cropH - o.cropH)
            && strokes == o.strokes
            && texts == o.texts;
    }

    bool operator!=(const EditState &o) const { return !(*this == o); }
};

#endif // EDITSTATE_H
