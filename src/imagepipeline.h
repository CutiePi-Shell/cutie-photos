#ifndef IMAGEPIPELINE_H
#define IMAGEPIPELINE_H

#include "editstate.h"

#include <QImage>
#include <QString>

// Pure, stateless image-processing functions used for both live preview and full-res export.
namespace ImagePipeline {

// Applies 90-degree rotation, flips, free straighten (-45..+45 deg), and optional crop.
QImage applyGeometry(const QImage &src, const EditState &state, bool applyCrop);

// Runs the complete pipeline: geometry -> color/tone/filter/vignette -> clarity/sharpness -> mosaic & markup.
QImage applyAll(const QImage &src, const EditState &state, bool applyCrop);

// Renders a small thumbnail with only the requested filter preset applied (for live filter cards).
QImage renderFilterThumbnail(const QImage &smallBase, const QString &filterName);

// Computes balanced brightness, contrast, shadows, highlights, and vibrance from image luminance.
EditState computeAutoEnhance(const QImage &src, const EditState &current);

} // namespace ImagePipeline

#endif // IMAGEPIPELINE_H
