#ifndef PHOTOEDITOR_H
#define PHOTOEDITOR_H

#include "editstate.h"

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QVector>

// Stateful controller bridging QML editor controls and the stateless ImagePipeline.
class PhotoEditor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString sourcePath READ sourcePath NOTIFY sourcePathChanged)
    Q_PROPERTY(int imageId READ imageId NOTIFY sourcePathChanged)
    Q_PROPERTY(bool canOverwrite READ canOverwrite NOTIFY sourcePathChanged)
    Q_PROPERTY(QStringList writableFormats READ writableFormats CONSTANT)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(int previewWidth READ previewWidth NOTIFY revisionChanged)
    Q_PROPERTY(int previewHeight READ previewHeight NOTIFY revisionChanged)
    Q_PROPERTY(bool hasChanges READ hasChanges NOTIFY parametersChanged)
    Q_PROPERTY(bool hasMarkup READ hasMarkup NOTIFY parametersChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool cropMode READ cropMode WRITE setCropMode NOTIFY cropModeChanged)

    // Tone & color adjustments
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY parametersChanged)
    Q_PROPERTY(qreal contrast READ contrast WRITE setContrast NOTIFY parametersChanged)
    Q_PROPERTY(qreal saturation READ saturation WRITE setSaturation NOTIFY parametersChanged)
    Q_PROPERTY(qreal vibrance READ vibrance WRITE setVibrance NOTIFY parametersChanged)
    Q_PROPERTY(qreal exposure READ exposure WRITE setExposure NOTIFY parametersChanged)
    Q_PROPERTY(qreal warmth READ warmth WRITE setWarmth NOTIFY parametersChanged)
    Q_PROPERTY(qreal tint READ tint WRITE setTint NOTIFY parametersChanged)
    Q_PROPERTY(qreal highlights READ highlights WRITE setHighlights NOTIFY parametersChanged)
    Q_PROPERTY(qreal shadows READ shadows WRITE setShadows NOTIFY parametersChanged)
    Q_PROPERTY(qreal blackPoint READ blackPoint WRITE setBlackPoint NOTIFY parametersChanged)
    Q_PROPERTY(qreal clarity READ clarity WRITE setClarity NOTIFY parametersChanged)
    Q_PROPERTY(qreal sharpness READ sharpness WRITE setSharpness NOTIFY parametersChanged)
    Q_PROPERTY(qreal vignette READ vignette WRITE setVignette NOTIFY parametersChanged)
    Q_PROPERTY(QString filterName READ filterName WRITE setFilterName NOTIFY parametersChanged)

    // Geometry
    Q_PROPERTY(int rotation READ rotation NOTIFY parametersChanged)
    Q_PROPERTY(qreal straightenAngle READ straightenAngle WRITE setStraightenAngle NOTIFY parametersChanged)
    Q_PROPERTY(bool flipHorizontal READ flipHorizontal NOTIFY parametersChanged)
    Q_PROPERTY(bool flipVertical READ flipVertical NOTIFY parametersChanged)

    // Crop
    Q_PROPERTY(qreal cropX READ cropX NOTIFY parametersChanged)
    Q_PROPERTY(qreal cropY READ cropY NOTIFY parametersChanged)
    Q_PROPERTY(qreal cropWidth READ cropWidth NOTIFY parametersChanged)
    Q_PROPERTY(qreal cropHeight READ cropHeight NOTIFY parametersChanged)

public:
    explicit PhotoEditor(QObject *parent = nullptr);
    ~PhotoEditor() override;

    QString sourcePath() const { return m_sourcePath; }
    int imageId() const { return m_imageId; }
    bool canOverwrite() const;
    QStringList writableFormats() const;
    int revision() const { return m_revision; }
    int previewWidth() const { return m_previewWidth; }
    int previewHeight() const { return m_previewHeight; }
    bool hasChanges() const { return !m_state.isIdentity(); }
    bool hasMarkup() const { return !m_state.strokes.isEmpty() || !m_state.texts.isEmpty(); }
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }

    bool cropMode() const { return m_cropMode; }
    void setCropMode(bool enabled);

    qreal brightness() const { return m_state.brightness; }
    void setBrightness(qreal value);

    qreal contrast() const { return m_state.contrast; }
    void setContrast(qreal value);

    qreal saturation() const { return m_state.saturation; }
    void setSaturation(qreal value);

    qreal vibrance() const { return m_state.vibrance; }
    void setVibrance(qreal value);

    qreal exposure() const { return m_state.exposure; }
    void setExposure(qreal value);

    qreal warmth() const { return m_state.warmth; }
    void setWarmth(qreal value);

    qreal tint() const { return m_state.tint; }
    void setTint(qreal value);

    qreal highlights() const { return m_state.highlights; }
    void setHighlights(qreal value);

    qreal shadows() const { return m_state.shadows; }
    void setShadows(qreal value);

    qreal blackPoint() const { return m_state.blackPoint; }
    void setBlackPoint(qreal value);

    qreal clarity() const { return m_state.clarity; }
    void setClarity(qreal value);

    qreal sharpness() const { return m_state.sharpness; }
    void setSharpness(qreal value);

    qreal vignette() const { return m_state.vignette; }
    void setVignette(qreal value);

    QString filterName() const { return m_state.filterName; }
    void setFilterName(const QString &name);

    int rotation() const { return m_state.rotation; }
    qreal straightenAngle() const { return m_state.straightenAngle; }
    void setStraightenAngle(qreal degrees);
    bool flipHorizontal() const { return m_state.flipH; }
    bool flipVertical() const { return m_state.flipV; }

    qreal cropX() const { return m_state.cropX; }
    qreal cropY() const { return m_state.cropY; }
    qreal cropWidth() const { return m_state.cropW; }
    qreal cropHeight() const { return m_state.cropH; }

    // Lifecycle & history
    Q_INVOKABLE bool loadImage(const QString &filePath);
    Q_INVOKABLE void beginBatchEdit();
    Q_INVOKABLE void endBatchEdit();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE void autoEnhance();

    // Geometry actions
    Q_INVOKABLE void rotateLeft();
    Q_INVOKABLE void rotateRight();
    Q_INVOKABLE void toggleFlipHorizontal();
    Q_INVOKABLE void toggleFlipVertical();
    Q_INVOKABLE void setCropRect(qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE void resetCrop();

    // Markup, mosaic blur, and text overlays
    Q_INVOKABLE void beginStroke(const QString &tool, const QColor &color, qreal width, qreal normX, qreal normY);
    Q_INVOKABLE void extendStroke(qreal normX, qreal normY);
    Q_INVOKABLE void endStroke();
    Q_INVOKABLE void addTextAnnotation(const QString &text, const QColor &color, qreal normX, qreal normY, qreal size);
    Q_INVOKABLE void clearMarkup();

    // Save / Export
    Q_INVOKABLE QString saveCopy();
    Q_INVOKABLE QString saveCopyWithOptions(const QString &format, const QString &resizeMode, int quality);
    Q_INVOKABLE bool saveOverwrite();
    Q_INVOKABLE bool saveOverwriteWithOptions(const QString &resizeMode, int quality);

    // Thread-safe snapshots used by EditorImageProvider
    QImage previewImageSnapshot() const;
    QImage originalPreviewSnapshot() const;
    QImage filterThumbnailSnapshot(const QString &filterName);

signals:
    void sourcePathChanged();
    void revisionChanged();
    void parametersChanged();
    void cropModeChanged();
    void historyChanged();

private:
    void pushUndoSnapshot(const EditState &beforeState);
    void scheduleRender();
    void startAsyncRender();
    void renderPreviewNow();
    void updateScalar(qreal &field, qreal value, qreal minVal, qreal maxVal);
    QPointF mapViewToFrame(qreal normX, qreal normY) const;
    void transformOverlaysAndCrop(const std::function<QPointF(const QPointF &)> &ptMap, bool swapAspect);
    bool writeEncodedAtomically(const QImage &image, const QString &targetPath,
                                const QString &ext, int quality) const;
    static QImage applyResizeOption(const QImage &src, const QString &resizeMode);

    QString m_sourcePath;
    int m_imageId = 0;
    QImage m_originalFull;
    QImage m_previewBase;
    QImage m_filterThumbBase;

    EditState m_state;
    QVector<EditState> m_undoStack;
    QVector<EditState> m_redoStack;
    bool m_batchActive = false;
    EditState m_batchStartState;

    mutable QMutex m_imageMutex;
    QImage m_previewRendered;
    QImage m_originalRendered;
    QHash<QString, QImage> m_filterThumbCache;

    // Geometry cache so slider ticks skip recomputing m_originalRendered when geometry is unchanged.
    int m_cachedGeomImageId = -1;
    int m_cachedGeomRot = 0;
    qreal m_cachedGeomStraight = 0.0;
    bool m_cachedGeomFlipH = false;
    bool m_cachedGeomFlipV = false;
    bool m_cachedGeomApplyCrop = true;
    qreal m_cachedGeomCropX = 0.0;
    qreal m_cachedGeomCropY = 0.0;
    qreal m_cachedGeomCropW = 1.0;
    qreal m_cachedGeomCropH = 1.0;

    int m_revision = 0;
    int m_previewWidth = 0;
    int m_previewHeight = 0;
    bool m_cropMode = false;
    bool m_drawingStroke = false;

    QTimer m_renderTimer;
    QThreadPool m_renderPool;
    quint64 m_renderGeneration = 0;
    bool m_asyncBusy = false;
    bool m_asyncPending = false;
};

class EditorImageProvider : public QQuickImageProvider
{
public:
    explicit EditorImageProvider(PhotoEditor *editor);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    PhotoEditor *m_editor = nullptr;
};

#endif // PHOTOEDITOR_H
