#include "photoeditor.h"
#include "exifparser.h"
#include "imagepipeline.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QMetaObject>
#include <QMutexLocker>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <functional>

namespace {
constexpr int kMaxUndoSteps = 40;
constexpr int kMaxPreviewDim = 1280;
constexpr int kFilterThumbDim = 140;

bool isFormatWritable(const QString &ext)
{
    const QByteArray fmt = ext.toLower().toLatin1();
    const QList<QByteArray> supported = QImageWriter::supportedImageFormats();
    return supported.contains(fmt);
}
} // namespace

PhotoEditor::PhotoEditor(QObject *parent)
    : QObject(parent)
{
    m_renderPool.setMaxThreadCount(1);

    m_renderTimer.setSingleShot(true);
    m_renderTimer.setInterval(16);
    connect(&m_renderTimer, &QTimer::timeout, this, &PhotoEditor::startAsyncRender);
}

PhotoEditor::~PhotoEditor()
{
    m_renderTimer.stop();
    m_renderPool.clear();
    m_renderPool.waitForDone();
}

bool PhotoEditor::canOverwrite() const
{
    if (m_sourcePath.isEmpty())
        return false;
    const QFileInfo fi(m_sourcePath);
    if (!fi.exists() || !fi.isWritable())
        return false;
    const QString ext = fi.suffix().toLower();
    return isFormatWritable(ext);
}

QStringList PhotoEditor::writableFormats() const
{
    QStringList out;
    if (isFormatWritable(QStringLiteral("jpg")) || isFormatWritable(QStringLiteral("jpeg")))
        out.append(QStringLiteral("jpg"));
    if (isFormatWritable(QStringLiteral("png")))
        out.append(QStringLiteral("png"));
    if (isFormatWritable(QStringLiteral("webp")))
        out.append(QStringLiteral("webp"));
    return out;
}

void PhotoEditor::pushUndoSnapshot(const EditState &beforeState)
{
    if (beforeState == m_state)
        return;

    m_undoStack.append(beforeState);
    if (m_undoStack.size() > kMaxUndoSteps)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    emit historyChanged();
}

void PhotoEditor::beginBatchEdit()
{
    if (m_batchActive)
        return;
    m_batchActive = true;
    m_batchStartState = m_state;
}

void PhotoEditor::endBatchEdit()
{
    if (!m_batchActive)
        return;
    m_batchActive = false;
    pushUndoSnapshot(m_batchStartState);
    renderPreviewNow();
}

void PhotoEditor::undo()
{
    if (m_undoStack.isEmpty())
        return;
    m_redoStack.append(m_state);
    m_state = m_undoStack.takeLast();
    emit parametersChanged();
    emit historyChanged();
    renderPreviewNow();
}

void PhotoEditor::redo()
{
    if (m_redoStack.isEmpty())
        return;
    m_undoStack.append(m_state);
    m_state = m_redoStack.takeLast();
    emit parametersChanged();
    emit historyChanged();
    renderPreviewNow();
}

void PhotoEditor::setCropMode(bool enabled)
{
    if (m_cropMode == enabled)
        return;
    m_cropMode = enabled;
    emit cropModeChanged();
    renderPreviewNow();
}

void PhotoEditor::updateScalar(qreal &field, qreal value, qreal minVal, qreal maxVal)
{
    value = std::clamp(value, minVal, maxVal);
    if (qFuzzyCompare(field, value))
        return;

    const EditState before = m_state;
    field = value;
    if (!m_batchActive)
        pushUndoSnapshot(before);

    emit parametersChanged();
    scheduleRender();
}

void PhotoEditor::setBrightness(qreal v) { updateScalar(m_state.brightness, v, -1.0, 1.0); }
void PhotoEditor::setContrast(qreal v)   { updateScalar(m_state.contrast, v, -1.0, 1.0); }
void PhotoEditor::setSaturation(qreal v) { updateScalar(m_state.saturation, v, -1.0, 1.0); }
void PhotoEditor::setVibrance(qreal v)   { updateScalar(m_state.vibrance, v, -1.0, 1.0); }
void PhotoEditor::setExposure(qreal v)   { updateScalar(m_state.exposure, v, -1.0, 1.0); }
void PhotoEditor::setWarmth(qreal v)     { updateScalar(m_state.warmth, v, -1.0, 1.0); }
void PhotoEditor::setTint(qreal v)       { updateScalar(m_state.tint, v, -1.0, 1.0); }
void PhotoEditor::setHighlights(qreal v) { updateScalar(m_state.highlights, v, -1.0, 1.0); }
void PhotoEditor::setShadows(qreal v)    { updateScalar(m_state.shadows, v, -1.0, 1.0); }
void PhotoEditor::setBlackPoint(qreal v) { updateScalar(m_state.blackPoint, v, -1.0, 1.0); }
void PhotoEditor::setClarity(qreal v)    { updateScalar(m_state.clarity, v, 0.0, 1.0); }
void PhotoEditor::setSharpness(qreal v)  { updateScalar(m_state.sharpness, v, 0.0, 1.0); }
void PhotoEditor::setVignette(qreal v)   { updateScalar(m_state.vignette, v, 0.0, 1.0); }
void PhotoEditor::setStraightenAngle(qreal deg) { updateScalar(m_state.straightenAngle, deg, -45.0, 45.0); }

void PhotoEditor::setFilterName(const QString &name)
{
    const QString normalized = name.toLower();
    if (m_state.filterName == normalized)
        return;

    const EditState before = m_state;
    m_state.filterName = normalized;
    if (!m_batchActive)
        pushUndoSnapshot(before);

    emit parametersChanged();
    scheduleRender();
}

bool PhotoEditor::loadImage(const QString &filePath)
{
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull())
        return false;

    m_renderTimer.stop();
    m_renderPool.clear();
    m_renderPool.waitForDone();
    m_asyncBusy = false;
    m_asyncPending = false;
    ++m_renderGeneration;

    m_sourcePath = filePath;
    ++m_imageId;
    m_cachedGeomImageId = -1;
    m_originalFull = img.convertToFormat(QImage::Format_ARGB32);

    if (m_originalFull.width() > kMaxPreviewDim || m_originalFull.height() > kMaxPreviewDim) {
        m_previewBase = m_originalFull.scaled(kMaxPreviewDim, kMaxPreviewDim,
                                              Qt::KeepAspectRatio, Qt::SmoothTransformation);
    } else {
        m_previewBase = m_originalFull;
    }

    const int side = std::min(m_previewBase.width(), m_previewBase.height());
    const int ox = (m_previewBase.width() - side) / 2;
    const int oy = (m_previewBase.height() - side) / 2;
    {
        QMutexLocker locker(&m_imageMutex);
        m_filterThumbBase = m_previewBase.copy(ox, oy, side, side)
                                .scaled(kFilterThumbDim, kFilterThumbDim,
                                        Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        m_filterThumbCache.clear();
    }

    m_state = EditState{};
    m_undoStack.clear();
    m_redoStack.clear();
    m_batchActive = false;
    m_drawingStroke = false;
    m_cropMode = false;

    emit cropModeChanged();
    emit sourcePathChanged();
    emit parametersChanged();
    emit historyChanged();
    renderPreviewNow();
    return true;
}

void PhotoEditor::resetAll()
{
    if (m_state.isIdentity())
        return;

    const EditState before = m_state;
    m_state = EditState{};
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::autoEnhance()
{
    if (m_previewBase.isNull())
        return;

    const EditState before = m_state;
    m_state = ImagePipeline::computeAutoEnhance(m_previewBase, m_state);
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::transformOverlaysAndCrop(const std::function<QPointF(const QPointF &)> &ptMap, bool swapAspect)
{
    // Transform crop box corners through ptMap so the crop region tracks the rotated/flipped photo.
    const QPointF c1 = ptMap(QPointF(m_state.cropX, m_state.cropY));
    const QPointF c2 = ptMap(QPointF(m_state.cropX + m_state.cropW, m_state.cropY + m_state.cropH));
    const qreal nx = std::clamp(std::min(c1.x(), c2.x()), 0.0, 1.0);
    const qreal ny = std::clamp(std::min(c1.y(), c2.y()), 0.0, 1.0);
    const qreal nw = std::clamp(swapAspect ? m_state.cropH : m_state.cropW, 0.1, 1.0);
    const qreal nh = std::clamp(swapAspect ? m_state.cropW : m_state.cropH, 0.1, 1.0);
    m_state.cropX = std::clamp(nx, 0.0, 1.0 - nw);
    m_state.cropY = std::clamp(ny, 0.0, 1.0 - nh);
    m_state.cropW = nw;
    m_state.cropH = nh;

    for (MarkupStroke &stroke : m_state.strokes) {
        for (QPointF &pt : stroke.points)
            pt = ptMap(pt);
    }
    for (TextAnnotation &label : m_state.texts)
        label.position = ptMap(label.position);
}

void PhotoEditor::rotateLeft()
{
    const EditState before = m_state;
    m_state.rotation = (m_state.rotation + 270) % 360;
    transformOverlaysAndCrop([](const QPointF &p) {
        return QPointF(p.y(), 1.0 - p.x());
    }, true);
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::rotateRight()
{
    const EditState before = m_state;
    m_state.rotation = (m_state.rotation + 90) % 360;
    transformOverlaysAndCrop([](const QPointF &p) {
        return QPointF(1.0 - p.y(), p.x());
    }, true);
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::toggleFlipHorizontal()
{
    const EditState before = m_state;
    m_state.flipH = !m_state.flipH;
    const bool swappedAxes = (m_state.rotation == 90 || m_state.rotation == 270);
    transformOverlaysAndCrop([swappedAxes](const QPointF &p) {
        return swappedAxes ? QPointF(p.x(), 1.0 - p.y()) : QPointF(1.0 - p.x(), p.y());
    }, false);
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::toggleFlipVertical()
{
    const EditState before = m_state;
    m_state.flipV = !m_state.flipV;
    const bool swappedAxes = (m_state.rotation == 90 || m_state.rotation == 270);
    transformOverlaysAndCrop([swappedAxes](const QPointF &p) {
        return swappedAxes ? QPointF(1.0 - p.x(), p.y()) : QPointF(p.x(), 1.0 - p.y());
    }, false);
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::setCropRect(qreal x, qreal y, qreal w, qreal h)
{
    w = std::clamp(w, 0.1, 1.0);
    h = std::clamp(h, 0.1, 1.0);
    x = std::clamp(x, 0.0, 1.0 - w);
    y = std::clamp(y, 0.0, 1.0 - h);

    if (qFuzzyCompare(m_state.cropX, x) && qFuzzyCompare(m_state.cropY, y)
        && qFuzzyCompare(m_state.cropW, w) && qFuzzyCompare(m_state.cropH, h)) {
        return;
    }

    const EditState before = m_state;
    m_state.cropX = x;
    m_state.cropY = y;
    m_state.cropW = w;
    m_state.cropH = h;
    if (!m_batchActive)
        pushUndoSnapshot(before);

    emit parametersChanged();
    if (!m_cropMode)
        scheduleRender();
}

void PhotoEditor::resetCrop()
{
    setCropRect(0.0, 0.0, 1.0, 1.0);
}

QPointF PhotoEditor::mapViewToFrame(qreal normX, qreal normY) const
{
    const qreal cx = std::clamp(normX, 0.0, 1.0);
    const qreal cy = std::clamp(normY, 0.0, 1.0);
    if (m_cropMode)
        return QPointF(cx, cy);
    return QPointF(std::clamp(m_state.cropX + cx * m_state.cropW, 0.0, 1.0),
                   std::clamp(m_state.cropY + cy * m_state.cropH, 0.0, 1.0));
}

void PhotoEditor::beginStroke(const QString &tool, const QColor &color, qreal width, qreal normX, qreal normY)
{
    m_batchStartState = m_state;
    m_batchActive = true;
    m_drawingStroke = true;

    const qreal viewScale = m_cropMode ? 1.0 : std::min(m_state.cropW, m_state.cropH);
    MarkupStroke stroke;
    stroke.tool = tool.toLower();
    stroke.color = color;
    stroke.width = std::clamp(width * viewScale, 0.002, 0.06);
    stroke.points.append(mapViewToFrame(normX, normY));
    m_state.strokes.append(stroke);

    emit parametersChanged();
    scheduleRender();
}

void PhotoEditor::extendStroke(qreal normX, qreal normY)
{
    if (!m_drawingStroke || m_state.strokes.isEmpty())
        return;

    const QPointF pt = mapViewToFrame(normX, normY);
    MarkupStroke &stroke = m_state.strokes.last();

    if (stroke.tool == QLatin1String("arrow") || stroke.tool == QLatin1String("rect")) {
        if (stroke.points.size() == 1)
            stroke.points.append(pt);
        else
            stroke.points[1] = pt;
    } else {
        stroke.points.append(pt);
    }

    scheduleRender();
}

void PhotoEditor::endStroke()
{
    if (!m_drawingStroke)
        return;
    m_drawingStroke = false;
    m_batchActive = false;
    pushUndoSnapshot(m_batchStartState);
    renderPreviewNow();
}

void PhotoEditor::addTextAnnotation(const QString &text, const QColor &color, qreal normX, qreal normY, qreal size)
{
    if (text.trimmed().isEmpty())
        return;

    const EditState before = m_state;
    const qreal heightScale = m_cropMode ? 1.0 : m_state.cropH;
    TextAnnotation label;
    label.text = text.trimmed();
    label.color = color;
    label.position = mapViewToFrame(std::clamp(normX, 0.05, 0.95), std::clamp(normY, 0.05, 0.95));
    label.size = std::clamp(size * heightScale, 0.015, 0.14);
    m_state.texts.append(label);

    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::clearMarkup()
{
    if (!hasMarkup())
        return;

    const EditState before = m_state;
    m_state.strokes.clear();
    m_state.texts.clear();
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

QImage PhotoEditor::applyResizeOption(const QImage &src, const QString &resizeMode)
{
    if (src.isNull())
        return src;
    const QString mode = resizeMode.toLower();
    if (mode == QLatin1String("50%")) {
        return src.scaled(std::max(1, src.width() / 2),
                          std::max(1, src.height() / 2),
                          Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (mode == QLatin1String("1080p") && (src.width() > 1920 || src.height() > 1920)) {
        return src.scaled(1920, 1920, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return src;
}

bool PhotoEditor::writeEncodedAtomically(const QImage &image, const QString &targetPath,
                                         const QString &ext, int quality) const
{
    if (image.isNull() || targetPath.isEmpty())
        return false;

    const QString fmt = ext.toLower();
    if (!isFormatWritable(fmt))
        return false;

    const bool isJpeg = (fmt == QLatin1String("jpg") || fmt == QLatin1String("jpeg"));
    const int clampedQuality = (fmt == QLatin1String("png") || fmt == QLatin1String("bmp"))
        ? -1
        : std::clamp(quality, 50, 100);

    QByteArray encoded;
    {
        QBuffer buffer(&encoded);
        if (!buffer.open(QIODevice::WriteOnly))
            return false;
        QImageWriter writer(&buffer, fmt.toLatin1());
        if (clampedQuality >= 0)
            writer.setQuality(clampedQuality);
        if (!writer.write(image))
            return false;
    }

    if (isJpeg && !m_sourcePath.isEmpty()) {
        const QByteArray exifSeg = ExifParser::extractExifSegment(
            m_sourcePath, image.width(), image.height());
        if (!exifSeg.isEmpty())
            encoded = ExifParser::injectExifSegment(encoded, exifSeg);
    }

    QSaveFile saveFile(targetPath);
    if (!saveFile.open(QIODevice::WriteOnly))
        return false;
    if (saveFile.write(encoded) != encoded.size()) {
        saveFile.cancelWriting();
        return false;
    }
    return saveFile.commit();
}

QString PhotoEditor::saveCopy()
{
    const QFileInfo fi(m_sourcePath);
    QString ext = fi.suffix().toLower();
    if (!isFormatWritable(ext) || (ext != QLatin1String("jpg") && ext != QLatin1String("jpeg")
                                   && ext != QLatin1String("png") && ext != QLatin1String("webp"))) {
        ext = QStringLiteral("jpg");
    }
    return saveCopyWithOptions(ext, QStringLiteral("original"), 92);
}

QString PhotoEditor::saveCopyWithOptions(const QString &format, const QString &resizeMode, int quality)
{
    if (m_originalFull.isNull() || m_sourcePath.isEmpty())
        return {};

    QString ext = format.toLower();
    if (ext == QLatin1String("jpeg"))
        ext = QStringLiteral("jpg");
    if (ext != QLatin1String("jpg") && ext != QLatin1String("png") && ext != QLatin1String("webp"))
        ext = QStringLiteral("jpg");
    if (!isFormatWritable(ext))
        return {};

    QImage output = ImagePipeline::applyAll(m_originalFull, m_state, true);
    output = applyResizeOption(output, resizeMode);
    if (output.isNull())
        return {};

    const QFileInfo fi(m_sourcePath);
    const QString dir = fi.absolutePath();
    const QString base = fi.completeBaseName();

    QString targetPath = QDir(dir).filePath(QStringLiteral("%1_edited.%2").arg(base, ext));
    int counter = 2;
    while (QFileInfo::exists(targetPath)) {
        targetPath = QDir(dir).filePath(QStringLiteral("%1_edited_%2.%3").arg(base).arg(counter).arg(ext));
        ++counter;
    }

    if (!writeEncodedAtomically(output, targetPath, ext, quality))
        return {};

    return targetPath;
}

bool PhotoEditor::saveOverwrite()
{
    return saveOverwriteWithOptions(QStringLiteral("original"), 92);
}

bool PhotoEditor::saveOverwriteWithOptions(const QString &resizeMode, int quality)
{
    if (m_originalFull.isNull() || m_sourcePath.isEmpty() || !canOverwrite())
        return false;

    const QFileInfo fi(m_sourcePath);
    const QString ext = fi.suffix().toLower();

    QImage output = ImagePipeline::applyAll(m_originalFull, m_state, true);
    output = applyResizeOption(output, resizeMode);
    if (output.isNull())
        return false;

    if (!writeEncodedAtomically(output, m_sourcePath, ext, quality))
        return false;

    loadImage(m_sourcePath);
    return true;
}

QImage PhotoEditor::previewImageSnapshot() const
{
    QMutexLocker locker(&m_imageMutex);
    return m_previewRendered;
}

QImage PhotoEditor::originalPreviewSnapshot() const
{
    QMutexLocker locker(&m_imageMutex);
    return m_originalRendered;
}

QImage PhotoEditor::filterThumbnailSnapshot(const QString &filterName)
{
    QMutexLocker locker(&m_imageMutex);
    if (m_filterThumbBase.isNull())
        return {};

    const QString key = filterName.toLower();
    if (!m_filterThumbCache.contains(key))
        m_filterThumbCache.insert(key, ImagePipeline::renderFilterThumbnail(m_filterThumbBase, key));

    return m_filterThumbCache.value(key);
}

void PhotoEditor::scheduleRender()
{
    m_renderTimer.start();
}

void PhotoEditor::startAsyncRender()
{
    if (m_previewBase.isNull())
        return;

    if (m_asyncBusy) {
        m_asyncPending = true;
        return;
    }

    m_asyncBusy = true;
    m_asyncPending = false;

    const QImage base = m_previewBase;
    const EditState state = m_state;
    const bool applyCrop = !m_cropMode;
    const quint64 gen = ++m_renderGeneration;
    const int imgId = m_imageId;

    const bool needGeom = (m_cachedGeomImageId != imgId)
        || (m_cachedGeomRot != state.rotation)
        || !EditState::nearZero(m_cachedGeomStraight - state.straightenAngle)
        || (m_cachedGeomFlipH != state.flipH)
        || (m_cachedGeomFlipV != state.flipV)
        || (m_cachedGeomApplyCrop != applyCrop)
        || (applyCrop && (!EditState::nearZero(m_cachedGeomCropX - state.cropX)
                          || !EditState::nearZero(m_cachedGeomCropY - state.cropY)
                          || !EditState::nearZero(m_cachedGeomCropW - state.cropW)
                          || !EditState::nearZero(m_cachedGeomCropH - state.cropH)));

    m_renderPool.start([this, base, state, applyCrop, gen, imgId, needGeom]() {
        QImage rendered = ImagePipeline::applyAll(base, state, applyCrop);
        QImage origGeom;
        if (needGeom)
            origGeom = ImagePipeline::applyGeometry(base, state, applyCrop);

        QMetaObject::invokeMethod(this, [this, rendered, origGeom, state, applyCrop, gen, imgId, needGeom]() {
            m_asyncBusy = false;
            if (imgId != m_imageId)
                return;

            if (gen == m_renderGeneration || !m_asyncPending) {
                {
                    QMutexLocker locker(&m_imageMutex);
                    m_previewRendered = rendered;
                    if (needGeom)
                        m_originalRendered = origGeom;
                }
                if (needGeom) {
                    m_cachedGeomImageId = imgId;
                    m_cachedGeomRot = state.rotation;
                    m_cachedGeomStraight = state.straightenAngle;
                    m_cachedGeomFlipH = state.flipH;
                    m_cachedGeomFlipV = state.flipV;
                    m_cachedGeomApplyCrop = applyCrop;
                    m_cachedGeomCropX = state.cropX;
                    m_cachedGeomCropY = state.cropY;
                    m_cachedGeomCropW = state.cropW;
                    m_cachedGeomCropH = state.cropH;
                }
                m_previewWidth = rendered.width();
                m_previewHeight = rendered.height();
                ++m_revision;
                emit revisionChanged();
            }

            if (m_asyncPending)
                startAsyncRender();
        }, Qt::QueuedConnection);
    });
}

void PhotoEditor::renderPreviewNow()
{
    if (m_previewBase.isNull())
        return;

    m_renderTimer.stop();
    m_renderPool.clear();
    m_renderPool.waitForDone();
    m_asyncBusy = false;
    m_asyncPending = false;
    ++m_renderGeneration;

    const bool applyCrop = !m_cropMode;
    QImage rendered = ImagePipeline::applyAll(m_previewBase, m_state, applyCrop);

    const bool needGeom = (m_cachedGeomImageId != m_imageId)
        || (m_cachedGeomRot != m_state.rotation)
        || !EditState::nearZero(m_cachedGeomStraight - m_state.straightenAngle)
        || (m_cachedGeomFlipH != m_state.flipH)
        || (m_cachedGeomFlipV != m_state.flipV)
        || (m_cachedGeomApplyCrop != applyCrop)
        || (applyCrop && (!EditState::nearZero(m_cachedGeomCropX - m_state.cropX)
                          || !EditState::nearZero(m_cachedGeomCropY - m_state.cropY)
                          || !EditState::nearZero(m_cachedGeomCropW - m_state.cropW)
                          || !EditState::nearZero(m_cachedGeomCropH - m_state.cropH)));

    QImage origGeom;
    if (needGeom)
        origGeom = ImagePipeline::applyGeometry(m_previewBase, m_state, applyCrop);

    {
        QMutexLocker locker(&m_imageMutex);
        m_previewRendered = rendered;
        if (needGeom)
            m_originalRendered = origGeom;
    }

    if (needGeom) {
        m_cachedGeomImageId = m_imageId;
        m_cachedGeomRot = m_state.rotation;
        m_cachedGeomStraight = m_state.straightenAngle;
        m_cachedGeomFlipH = m_state.flipH;
        m_cachedGeomFlipV = m_state.flipV;
        m_cachedGeomApplyCrop = applyCrop;
        m_cachedGeomCropX = m_state.cropX;
        m_cachedGeomCropY = m_state.cropY;
        m_cachedGeomCropW = m_state.cropW;
        m_cachedGeomCropH = m_state.cropH;
    }

    m_previewWidth = rendered.width();
    m_previewHeight = rendered.height();
    ++m_revision;
    emit revisionChanged();
}

EditorImageProvider::EditorImageProvider(PhotoEditor *editor)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_editor(editor)
{
}

QImage EditorImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    QImage img;
    if (m_editor) {
        const int qPos = id.indexOf(QLatin1Char('?'));
        const QString cleanId = (qPos >= 0) ? id.left(qPos) : id;

        if (cleanId.startsWith(QLatin1String("filter/"))) {
            img = m_editor->filterThumbnailSnapshot(cleanId.mid(7));
        } else if (cleanId == QLatin1String("original")) {
            img = m_editor->originalPreviewSnapshot();
        } else {
            img = m_editor->previewImageSnapshot();
        }
    }

    if (size)
        *size = img.size();

    if (!img.isNull() && requestedSize.width() > 0 && requestedSize.height() > 0)
        return img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    return img;
}
