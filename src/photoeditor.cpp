#include "photoeditor.h"
#include "imagepipeline.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QMutexLocker>
#include <algorithm>
#include <cmath>

namespace {
constexpr int kMaxUndoSteps = 40;
constexpr int kMaxPreviewDim = 1280;
constexpr int kFilterThumbDim = 140;
}

PhotoEditor::PhotoEditor(QObject *parent)
    : QObject(parent)
{
    m_renderTimer.setSingleShot(true);
    m_renderTimer.setInterval(16);
    connect(&m_renderTimer, &QTimer::timeout, this, &PhotoEditor::renderPreviewNow);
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

    m_sourcePath = filePath;
    ++m_imageId;
    m_originalFull = img.convertToFormat(QImage::Format_ARGB32);

    if (m_originalFull.width() > kMaxPreviewDim || m_originalFull.height() > kMaxPreviewDim) {
        m_previewBase = m_originalFull.scaled(kMaxPreviewDim, kMaxPreviewDim,
                                              Qt::KeepAspectRatio, Qt::SmoothTransformation);
    } else {
        m_previewBase = m_originalFull;
    }

    // Center-crop a small square thumbnail for fast live filter previews.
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

void PhotoEditor::rotateLeft()
{
    const EditState before = m_state;
    m_state.rotation = (m_state.rotation + 270) % 360;
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::rotateRight()
{
    const EditState before = m_state;
    m_state.rotation = (m_state.rotation + 90) % 360;
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::toggleFlipHorizontal()
{
    const EditState before = m_state;
    m_state.flipH = !m_state.flipH;
    pushUndoSnapshot(before);
    emit parametersChanged();
    renderPreviewNow();
}

void PhotoEditor::toggleFlipVertical()
{
    const EditState before = m_state;
    m_state.flipV = !m_state.flipV;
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

void PhotoEditor::beginStroke(const QString &tool, const QColor &color, qreal width, qreal normX, qreal normY)
{
    m_batchStartState = m_state;
    m_batchActive = true;
    m_drawingStroke = true;

    MarkupStroke stroke;
    stroke.tool = tool.toLower();
    stroke.color = color;
    stroke.width = std::clamp(width, 0.004, 0.06);
    stroke.points.append(QPointF(std::clamp(normX, 0.0, 1.0), std::clamp(normY, 0.0, 1.0)));
    m_state.strokes.append(stroke);

    emit parametersChanged();
    scheduleRender();
}

void PhotoEditor::extendStroke(qreal normX, qreal normY)
{
    if (!m_drawingStroke || m_state.strokes.isEmpty())
        return;

    const QPointF pt(std::clamp(normX, 0.0, 1.0), std::clamp(normY, 0.0, 1.0));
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
    TextAnnotation label;
    label.text = text.trimmed();
    label.color = color;
    label.position = QPointF(std::clamp(normX, 0.05, 0.95), std::clamp(normY, 0.05, 0.95));
    label.size = std::clamp(size, 0.025, 0.14);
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

QString PhotoEditor::saveCopy()
{
    const QFileInfo fi(m_sourcePath);
    QString ext = fi.suffix().toLower();
    if (ext != QLatin1String("jpg") && ext != QLatin1String("jpeg")
        && ext != QLatin1String("png") && ext != QLatin1String("webp")) {
        ext = QStringLiteral("jpg");
    }
    return saveCopyWithOptions(ext, QStringLiteral("original"), 92);
}

QString PhotoEditor::saveCopyWithOptions(const QString &format, const QString &resizeMode, int quality)
{
    if (m_originalFull.isNull() || m_sourcePath.isEmpty())
        return {};

    QImage output = ImagePipeline::applyAll(m_originalFull, m_state, true);
    if (output.isNull())
        return {};

    // Apply optional resize before saving.
    const QString mode = resizeMode.toLower();
    if (mode == QLatin1String("50%")) {
        output = output.scaled(std::max(1, output.width() / 2),
                               std::max(1, output.height() / 2),
                               Qt::KeepAspectRatio, Qt::SmoothTransformation);
    } else if (mode == QLatin1String("1080p") && (output.width() > 1920 || output.height() > 1920)) {
        output = output.scaled(1920, 1920, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    QString ext = format.toLower();
    if (ext == QLatin1String("jpeg"))
        ext = QStringLiteral("jpg");
    if (ext != QLatin1String("jpg") && ext != QLatin1String("png") && ext != QLatin1String("webp"))
        ext = QStringLiteral("jpg");

    const QFileInfo fi(m_sourcePath);
    const QString dir = fi.absolutePath();
    const QString base = fi.completeBaseName();

    QString targetPath = QDir(dir).filePath(QStringLiteral("%1_edited.%2").arg(base, ext));
    int counter = 2;
    while (QFileInfo::exists(targetPath)) {
        targetPath = QDir(dir).filePath(QStringLiteral("%1_edited_%2.%3").arg(base).arg(counter).arg(ext));
        ++counter;
    }

    const int clampedQuality = (ext == QLatin1String("png")) ? -1 : std::clamp(quality, 50, 100);
    if (!output.save(targetPath, nullptr, clampedQuality))
        return {};

    return targetPath;
}

bool PhotoEditor::saveOverwrite()
{
    if (m_originalFull.isNull() || m_sourcePath.isEmpty())
        return false;

    const QImage output = ImagePipeline::applyAll(m_originalFull, m_state, true);
    if (output.isNull())
        return false;

    const QFileInfo fi(m_sourcePath);
    const QString ext = fi.suffix().toLower();
    const int quality = (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg") || ext == QLatin1String("webp")) ? 92 : -1;

    if (!output.save(m_sourcePath, nullptr, quality))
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

void PhotoEditor::renderPreviewNow()
{
    if (m_previewBase.isNull())
        return;

    const bool applyCrop = !m_cropMode;
    QImage rendered = ImagePipeline::applyAll(m_previewBase, m_state, applyCrop);
    QImage origGeom = ImagePipeline::applyGeometry(m_previewBase, m_state, applyCrop);

    {
        QMutexLocker locker(&m_imageMutex);
        m_previewRendered = rendered;
        m_originalRendered = origGeom;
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
        // Strip query string (?r=... or ?id=...)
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
