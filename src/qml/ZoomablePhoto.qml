import QtQuick

Item {
    id: zoomRoot

    property url imageSource: ""
    property int fileRevision: 0
    property bool isCurrent: true

    property real zoomScale: 1.0
    property real minScale: 1.0
    property real maxScale: 5.0
    property real panX: 0.0
    property real panY: 0.0
    property real dismissOffsetY: 0.0

    readonly property bool isZoomed: zoomScale > 1.01
    readonly property bool isPinching: pinchHandler.active
    readonly property bool isDismissDragging: dismissDragHandler.active

    signal singleTapped()
    signal dismissOffsetChanged(real offsetY)
    signal dismissRequested()

    clip: true

    onIsCurrentChanged: {
        if (!isCurrent)
            resetZoom(false)
    }

    onFileRevisionChanged: {
        photoImage.source = ""
        photoImage.source = zoomRoot.imageSource
    }

    function clampPan() {
        var paintedW = photoImage.paintedWidth * zoomScale
        var paintedH = photoImage.paintedHeight * zoomScale
        var maxX = Math.max(0, (paintedW - width) / 2)
        var maxY = Math.max(0, (paintedH - height) / 2)
        panX = Math.max(-maxX, Math.min(maxX, panX))
        panY = Math.max(-maxY, Math.min(maxY, panY))
    }

    function resetZoom(animated) {
        zoomAnim.stop()
        dismissOffsetY = 0
        if (animated) {
            zoomAnimTargetScale = 1.0
            zoomAnimTargetX = 0.0
            zoomAnimTargetY = 0.0
            zoomAnim.start()
        } else {
            zoomScale = 1.0
            panX = 0.0
            panY = 0.0
        }
    }

    function toggleDoubleTapZoom(tapPos) {
        zoomAnim.stop()
        if (zoomScale > 1.05) {
            resetZoom(true)
        } else {
            var target = 2.5
            var dx = (width / 2 - tapPos.x) * (target - 1.0)
            var dy = (height / 2 - tapPos.y) * (target - 1.0)
            var maxX = Math.max(0, (photoImage.paintedWidth * target - width) / 2)
            var maxY = Math.max(0, (photoImage.paintedHeight * target - height) / 2)
            zoomAnimTargetScale = target
            zoomAnimTargetX = Math.max(-maxX, Math.min(maxX, dx))
            zoomAnimTargetY = Math.max(-maxY, Math.min(maxY, dy))
            zoomAnim.start()
        }
    }

    property real zoomAnimTargetScale: 1.0
    property real zoomAnimTargetX: 0.0
    property real zoomAnimTargetY: 0.0

    ParallelAnimation {
        id: zoomAnim
        NumberAnimation {
            target: zoomRoot; property: "zoomScale"
            to: zoomRoot.zoomAnimTargetScale; duration: 220; easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: zoomRoot; property: "panX"
            to: zoomRoot.zoomAnimTargetX; duration: 220; easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: zoomRoot; property: "panY"
            to: zoomRoot.zoomAnimTargetY; duration: 220; easing.type: Easing.OutCubic
        }
    }

    NumberAnimation {
        id: dismissBounceAnim
        target: zoomRoot
        property: "dismissOffsetY"
        to: 0
        duration: 180
        easing.type: Easing.OutCubic
    }

    onDismissOffsetYChanged: dismissOffsetChanged(dismissOffsetY)

    Image {
        id: photoImage
        anchors.centerIn: parent
        width: parent.width
        height: parent.height
        source: zoomRoot.imageSource
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        autoTransform: true
        cache: false
        smooth: true
        mipmap: true

        readonly property real dismissScale: Math.max(0.72, 1.0 - Math.max(0, zoomRoot.dismissOffsetY) / 900.0)

        transform: [
            Scale {
                origin.x: photoImage.width / 2
                origin.y: photoImage.height / 2
                xScale: zoomRoot.zoomScale * photoImage.dismissScale
                yScale: zoomRoot.zoomScale * photoImage.dismissScale
            },
            Translate {
                x: zoomRoot.panX
                y: zoomRoot.panY + zoomRoot.dismissOffsetY
            }
        ]
    }

    // Pinch-to-zoom handler
    PinchHandler {
        id: pinchHandler
        target: null
        minimumRotation: 0
        maximumRotation: 0
        grabPermissions: PointerHandler.CanTakeOverFromAnything

        property real startScale: 1.0
        property real startPanX: 0.0
        property real startPanY: 0.0
        property point startCentroid: Qt.point(0, 0)

        onActiveChanged: {
            if (active) {
                zoomAnim.stop()
                if (zoomRoot.dismissOffsetY > 0)
                    dismissBounceAnim.start()
                startScale = zoomRoot.zoomScale
                startPanX = zoomRoot.panX
                startPanY = zoomRoot.panY
                startCentroid = centroid.position
            } else {
                if (zoomRoot.zoomScale < 1.02)
                    zoomRoot.resetZoom(true)
                else
                    zoomRoot.clampPan()
            }
        }

        onActiveScaleChanged: {
            if (!active)
                return
            var newScale = Math.max(zoomRoot.minScale, Math.min(zoomRoot.maxScale, startScale * activeScale))
            var ratio = newScale / startScale
            var cx = startCentroid.x - zoomRoot.width / 2
            var cy = startCentroid.y - zoomRoot.height / 2
            var moveX = centroid.position.x - startCentroid.x
            var moveY = centroid.position.y - startCentroid.y

            zoomRoot.zoomScale = newScale
            zoomRoot.panX = startPanX * ratio + cx * (1 - ratio) + moveX
            zoomRoot.panY = startPanY * ratio + cy * (1 - ratio) + moveY
            zoomRoot.clampPan()
        }
    }

    // Pan when zoomed in
    DragHandler {
        id: panHandler
        target: null
        enabled: zoomRoot.isZoomed && !pinchHandler.active
        minimumPointCount: 1
        maximumPointCount: 1

        property real startPanX: 0.0
        property real startPanY: 0.0

        onActiveChanged: {
            if (active) {
                zoomAnim.stop()
                startPanX = zoomRoot.panX
                startPanY = zoomRoot.panY
            }
        }

        onTranslationChanged: {
            if (!active)
                return
            zoomRoot.panX = startPanX + translation.x
            zoomRoot.panY = startPanY + translation.y
            zoomRoot.clampPan()
        }
    }

    // Vertical swipe-down to dismiss when at 1x zoom (horizontal swipes still go to pager)
    DragHandler {
        id: dismissDragHandler
        target: null
        enabled: !zoomRoot.isZoomed && !pinchHandler.active
        xAxis.enabled: false
        yAxis.enabled: true
        minimumPointCount: 1
        maximumPointCount: 1

        onActiveChanged: {
            if (active) {
                dismissBounceAnim.stop()
            } else {
                if (zoomRoot.dismissOffsetY > 120) {
                    zoomRoot.dismissRequested()
                } else {
                    dismissBounceAnim.start()
                }
            }
        }

        onTranslationChanged: {
            if (!active)
                return
            zoomRoot.dismissOffsetY = Math.max(0, translation.y)
        }
    }

    // Mouse wheel zoom support for desktop testing
    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: function(event) {
            zoomAnim.stop()
            var factor = event.angleDelta.y > 0 ? 1.15 : (1.0 / 1.15)
            zoomRoot.zoomScale = Math.max(zoomRoot.minScale, Math.min(zoomRoot.maxScale, zoomRoot.zoomScale * factor))
            if (zoomRoot.zoomScale <= 1.02) {
                zoomRoot.zoomScale = 1.0
                zoomRoot.panX = 0
                zoomRoot.panY = 0
            } else {
                zoomRoot.clampPan()
            }
        }
    }

    // Single tap toggles top bar, double tap toggles zoom
    TapHandler {
        onTapped: {
            if (doubleTapTimer.running) {
                doubleTapTimer.stop()
                zoomRoot.toggleDoubleTapZoom(point.position)
            } else {
                doubleTapTimer.start()
            }
        }
    }

    Timer {
        id: doubleTapTimer
        interval: 230
        repeat: false
        onTriggered: zoomRoot.singleTapped()
    }
}
