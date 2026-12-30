import Cutie
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: dialogOverlay

    property var photo: ({})
    property var exifInfo: ({})
    property var histogramData: ({})

    signal closeRequested()

    anchors.fill: parent
    color: Qt.rgba(0, 0, 0, 0.68)

    function loadForPhoto(photoObj) {
        photo = photoObj || ({})
        if (photo.filePath) {
            exifInfo = photoModel.photoDetails(photo.filePath)
            histogramData = photoModel.photoHistogram(photo.filePath)
        } else {
            exifInfo = ({})
            histogramData = ({})
        }
        histCanvas.requestPaint()
    }

    MouseArea {
        anchors.fill: parent
        onClicked: dialogOverlay.closeRequested()
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 32, 360)
        height: Math.min(parent.height - 64, scrollArea.contentHeight + 36)
        radius: 16
        color: Atmosphere.primaryColor
        border.color: Atmosphere.secondaryAlphaColor
        border.width: 1

        MouseArea { anchors.fill: parent }

        Flickable {
            id: scrollArea
            anchors.fill: parent
            anchors.margins: 18
            contentWidth: width
            contentHeight: contentCol.implicitHeight
            clip: true

            ColumnLayout {
                id: contentCol
                width: scrollArea.width
                spacing: 10

                CutieLabel {
                    text: qsTr("Photo Details & EXIF")
                    font.pixelSize: 18
                    font.weight: Font.Bold
                }

                // RGB Histogram panel
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 96
                    radius: 10
                    color: Qt.rgba(0, 0, 0, 0.35)
                    border.color: Atmosphere.secondaryAlphaColor
                    border.width: 1

                    Canvas {
                        id: histCanvas
                        anchors.fill: parent
                        anchors.margins: 8

                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            var hist = dialogOverlay.histogramData
                            if (!hist || !hist.r || hist.r.length === 0)
                                return

                            function drawChannel(arr, fillStyle, strokeStyle) {
                                var n = arr.length
                                ctx.beginPath()
                                ctx.moveTo(0, height)
                                for (var i = 0; i < n; ++i) {
                                    var x = (i / (n - 1)) * width
                                    var y = height - arr[i] * (height - 4)
                                    ctx.lineTo(x, y)
                                }
                                ctx.lineTo(width, height)
                                ctx.closePath()
                                ctx.fillStyle = fillStyle
                                ctx.fill()
                                ctx.strokeStyle = strokeStyle
                                ctx.lineWidth = 1.2
                                ctx.stroke()
                            }

                            drawChannel(hist.r, "rgba(255, 80, 80, 0.32)", "rgba(255, 100, 100, 0.85)")
                            drawChannel(hist.g, "rgba(80, 220, 120, 0.32)", "rgba(100, 235, 140, 0.85)")
                            drawChannel(hist.b, "rgba(80, 150, 255, 0.32)", "rgba(110, 175, 255, 0.85)")
                        }
                    }

                    Text {
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.margins: 6
                        text: qsTr("RGB Histogram")
                        font.family: "Lato"
                        font.pixelSize: 10
                        color: "#cccccc"
                    }
                }

                // EXIF camera info (only shown when tags exist)
                Rectangle {
                    visible: !!(dialogOverlay.exifInfo.camera || dialogOverlay.exifInfo.iso
                                || dialogOverlay.exifInfo.shutter || dialogOverlay.exifInfo.aperture
                                || dialogOverlay.exifInfo.focalLength)
                    Layout.fillWidth: true
                    Layout.preferredHeight: exifCol.implicitHeight + 18
                    radius: 10
                    color: Atmosphere.secondaryAlphaColor

                    ColumnLayout {
                        id: exifCol
                        anchors.fill: parent
                        anchors.margins: 9
                        spacing: 4

                        CutieLabel {
                            visible: !!dialogOverlay.exifInfo.camera
                            text: "📷 " + (dialogOverlay.exifInfo.camera || "")
                            font.pixelSize: 13
                            font.weight: Font.Bold
                        }

                        CutieLabel {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            opacity: 0.9
                            text: {
                                var parts = []
                                if (dialogOverlay.exifInfo.focalLength) parts.push(dialogOverlay.exifInfo.focalLength)
                                if (dialogOverlay.exifInfo.aperture)    parts.push(dialogOverlay.exifInfo.aperture)
                                if (dialogOverlay.exifInfo.shutter)     parts.push(dialogOverlay.exifInfo.shutter)
                                if (dialogOverlay.exifInfo.iso)         parts.push(dialogOverlay.exifInfo.iso)
                                return parts.join("  •  ")
                            }
                        }

                        CutieLabel {
                            visible: !!dialogOverlay.exifInfo.dateTaken
                            font.pixelSize: 11
                            opacity: 0.7
                            text: qsTr("Taken: %1").arg(dialogOverlay.exifInfo.dateTaken || "")
                        }
                    }
                }

                DetailRow { label: qsTr("Name"); value: dialogOverlay.photo.fileName || "" }
                DetailRow { label: qsTr("Folder"); value: dialogOverlay.photo.folder || "" }
                DetailRow { label: qsTr("Resolution"); value: dialogOverlay.exifInfo.resolution || "" }
                DetailRow { label: qsTr("Size"); value: dialogOverlay.photo.fileSize || "" }
                DetailRow { label: qsTr("Modified"); value: dialogOverlay.photo.lastModified || "" }
                DetailRow { label: qsTr("Path"); value: dialogOverlay.photo.filePath || "" }

                CutieButton {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    buttonText: qsTr("Close")
                    onClicked: dialogOverlay.closeRequested()
                }
            }
        }
    }

    component DetailRow: ColumnLayout {
        property string label: ""
        property string value: ""
        Layout.fillWidth: true
        spacing: 2

        CutieLabel { text: parent.label; font.pixelSize: 11; opacity: 0.65 }
        CutieLabel { Layout.fillWidth: true; text: parent.value; font.pixelSize: 13; wrapMode: Text.WrapAnywhere }
    }
}
