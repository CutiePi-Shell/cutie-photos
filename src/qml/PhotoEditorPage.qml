import Cutie
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: editorRoot

    property bool isOpen: false
    property int activeTab: 0          // 0 = Adjust, 1 = Filters, 2 = Transform, 3 = Markup
    property bool comparing: false
    property bool exportDialogVisible: false
    property bool discardDialogVisible: false

    signal closed()
    signal saved(string savedPath, bool isCopy)
    signal saveFailed(string message)

    visible: opacity > 0.01
    opacity: isOpen ? 1.0 : 0.0
    focus: isOpen

    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

    function openForFile(filePath) {
        if (!photoEditor.loadImage(filePath))
            return false
        activeTab = 0
        adjustPanel.activeTool = "brightness"
        markupPanel.activeTool = "pen"
        comparing = false
        exportDialogVisible = false
        discardDialogVisible = false
        photoEditor.cropMode = false
        isOpen = true
        return true
    }

    function requestClose() {
        if (photoEditor.hasChanges)
            discardDialogVisible = true
        else
            finishClose()
    }

    function finishClose() {
        photoEditor.cropMode = false
        exportDialogVisible = false
        discardDialogVisible = false
        isOpen = false
        closed()
    }

    function applyAspectCrop(ratio) {
        if (ratio <= 0) {
            photoEditor.resetCrop()
            return
        }
        var pw = Math.max(1, photoEditor.previewWidth)
        var ph = Math.max(1, photoEditor.previewHeight)
        var imgAspect = pw / ph
        var w = 1.0
        var h = 1.0
        if (imgAspect > ratio)
            w = ratio / imgAspect
        else
            h = imgAspect / ratio
        photoEditor.setCropRect((1.0 - w) / 2.0, (1.0 - h) / 2.0, w, h)
    }

    onActiveTabChanged: {
        photoEditor.cropMode = (activeTab === 2)
    }

    Keys.onEscapePressed: {
        if (exportDialogVisible)
            exportDialogVisible = false
        else if (discardDialogVisible)
            discardDialogVisible = false
        else
            requestClose()
    }

    Rectangle {
        anchors.fill: parent
        color: "#0b0b0d"

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top editor bar: Back, Undo, Redo, Reset, Save
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            color: Qt.rgba(0, 0, 0, 0.58)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 10
                spacing: 6

                // Back / Cancel
                TopCircleBtn {
                    glyph: "←"
                    onClicked: editorRoot.requestClose()
                }

                // Undo & Redo
                TopCircleBtn {
                    glyph: "↶"
                    enabled: photoEditor.canUndo
                    onClicked: photoEditor.undo()
                }
                TopCircleBtn {
                    glyph: "↷"
                    enabled: photoEditor.canRedo
                    onClicked: photoEditor.redo()
                }

                Item { Layout.fillWidth: true }

                // Reset all
                Rectangle {
                    visible: photoEditor.hasChanges
                    Layout.preferredHeight: 32
                    Layout.preferredWidth: resetLbl.implicitWidth + 18
                    radius: 16
                    color: resetMouse.pressed ? Qt.rgba(1, 1, 1, 0.24) : Qt.rgba(1, 1, 1, 0.12)

                    Text {
                        id: resetLbl
                        anchors.centerIn: parent
                        text: qsTr("Reset")
                        font.family: "Lato"
                        font.pixelSize: 12
                        color: "#ffffff"
                    }
                    MouseArea {
                        id: resetMouse
                        anchors.fill: parent
                        onClicked: photoEditor.resetAll()
                    }
                }

                // Save / Export button
                Rectangle {
                    Layout.preferredHeight: 32
                    Layout.preferredWidth: saveLbl.implicitWidth + 24
                    radius: 16
                    opacity: photoEditor.hasChanges ? 1.0 : 0.45
                    color: saveMouse.pressed ? "#2563eb" : "#3a86ff"

                    Text {
                        id: saveLbl
                        anchors.centerIn: parent
                        text: qsTr("Save")
                        font.family: "Lato"
                        font.pixelSize: 13
                        font.weight: Font.Bold
                        color: "#ffffff"
                    }
                    MouseArea {
                        id: saveMouse
                        anchors.fill: parent
                        enabled: photoEditor.hasChanges
                        onClicked: editorRoot.exportDialogVisible = true
                    }
                }
            }
        }

        // Live preview canvas
        Item {
            id: previewArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 10

            Image {
                id: previewImage
                anchors.centerIn: parent
                width: parent.width
                height: parent.height
                source: editorRoot.isOpen
                    ? ("image://editor/" + (editorRoot.comparing ? "original" : "preview")
                       + "?r=" + photoEditor.revision)
                    : ""
                fillMode: Image.PreserveAspectFit
                cache: false
                smooth: true
            }

            // Interactive Crop & Straighten alignment grid (Transform tab)
            Item {
                id: cropOverlay
                visible: editorRoot.activeTab === 2 && previewImage.paintedWidth > 0 && previewImage.paintedHeight > 0
                x: (previewArea.width - previewImage.paintedWidth) / 2
                y: (previewArea.height - previewImage.paintedHeight) / 2
                width: previewImage.paintedWidth
                height: previewImage.paintedHeight

                readonly property real rx: photoEditor.cropX * width
                readonly property real ry: photoEditor.cropY * height
                readonly property real rw: photoEditor.cropWidth * width
                readonly property real rh: photoEditor.cropHeight * height

                // Dimmed mask outside crop box
                Rectangle { x: 0; y: 0; width: parent.width; height: cropOverlay.ry; color: Qt.rgba(0, 0, 0, 0.55) }
                Rectangle { x: 0; y: cropOverlay.ry + cropOverlay.rh; width: parent.width; height: Math.max(0, parent.height - (cropOverlay.ry + cropOverlay.rh)); color: Qt.rgba(0, 0, 0, 0.55) }
                Rectangle { x: 0; y: cropOverlay.ry; width: cropOverlay.rx; height: cropOverlay.rh; color: Qt.rgba(0, 0, 0, 0.55) }
                Rectangle { x: cropOverlay.rx + cropOverlay.rw; y: cropOverlay.ry; width: Math.max(0, parent.width - (cropOverlay.rx + cropOverlay.rw)); height: cropOverlay.rh; color: Qt.rgba(0, 0, 0, 0.55) }

                // Crop frame + rule-of-thirds / straighten alignment grid
                Rectangle {
                    x: cropOverlay.rx
                    y: cropOverlay.ry
                    width: cropOverlay.rw
                    height: cropOverlay.rh
                    color: "transparent"
                    border.color: "#ffffff"
                    border.width: 2

                    Rectangle { x: parent.width / 3; y: 0; width: 1; height: parent.height; color: Qt.rgba(1, 1, 1, 0.35) }
                    Rectangle { x: parent.width * 2 / 3; y: 0; width: 1; height: parent.height; color: Qt.rgba(1, 1, 1, 0.35) }
                    Rectangle { x: 0; y: parent.height / 3; width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.35) }
                    Rectangle { x: 0; y: parent.height * 2 / 3; width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.35) }

                    // Drag inside crop box to reposition it
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: 18
                        property real startX: 0
                        property real startY: 0
                        property real origX: 0
                        property real origY: 0

                        onPressed: function(mouse) {
                            photoEditor.beginBatchEdit()
                            var pt = mapToItem(cropOverlay, mouse.x, mouse.y)
                            startX = pt.x
                            startY = pt.y
                            origX = photoEditor.cropX
                            origY = photoEditor.cropY
                        }
                        onPositionChanged: function(mouse) {
                            var pt = mapToItem(cropOverlay, mouse.x, mouse.y)
                            var dx = (pt.x - startX) / Math.max(1, cropOverlay.width)
                            var dy = (pt.y - startY) / Math.max(1, cropOverlay.height)
                            photoEditor.setCropRect(origX + dx, origY + dy, photoEditor.cropWidth, photoEditor.cropHeight)
                        }
                        onReleased: photoEditor.endBatchEdit()
                    }
                }

                CropHandle { corner: "tl"; cx: cropOverlay.rx; cy: cropOverlay.ry; overlayWidth: cropOverlay.width; overlayHeight: cropOverlay.height }
                CropHandle { corner: "tr"; cx: cropOverlay.rx + cropOverlay.rw; cy: cropOverlay.ry; overlayWidth: cropOverlay.width; overlayHeight: cropOverlay.height }
                CropHandle { corner: "bl"; cx: cropOverlay.rx; cy: cropOverlay.ry + cropOverlay.rh; overlayWidth: cropOverlay.width; overlayHeight: cropOverlay.height }
                CropHandle { corner: "br"; cx: cropOverlay.rx + cropOverlay.rw; cy: cropOverlay.ry + cropOverlay.rh; overlayWidth: cropOverlay.width; overlayHeight: cropOverlay.height }
            }

            // Touch drawing & mosaic brush overlay (Markup tab)
            MouseArea {
                id: drawOverlay
                visible: editorRoot.activeTab === 3 && markupPanel.activeTool !== "text"
                         && previewImage.paintedWidth > 0 && previewImage.paintedHeight > 0
                x: (previewArea.width - previewImage.paintedWidth) / 2
                y: (previewArea.height - previewImage.paintedHeight) / 2
                width: previewImage.paintedWidth
                height: previewImage.paintedHeight

                onPressed: function(mouse) {
                    photoEditor.beginStroke(
                        markupPanel.activeTool,
                        markupPanel.activeColor,
                        markupPanel.brushWidth,
                        mouse.x / Math.max(1, width),
                        mouse.y / Math.max(1, height)
                    )
                }
                onPositionChanged: function(mouse) {
                    if (pressed) {
                        photoEditor.extendStroke(
                            mouse.x / Math.max(1, width),
                            mouse.y / Math.max(1, height)
                        )
                    }
                }
                onReleased: photoEditor.endStroke()
                onCanceled: photoEditor.endStroke()
            }

            // Hold-to-compare pill (Before / After)
            Rectangle {
                visible: photoEditor.hasChanges && editorRoot.activeTab < 2
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 30
                width: compareLbl.implicitWidth + 20
                radius: 15
                color: editorRoot.comparing ? "#ffffff" : Qt.rgba(0, 0, 0, 0.58)
                border.color: Qt.rgba(1, 1, 1, 0.3)
                border.width: 1

                Text {
                    id: compareLbl
                    anchors.centerIn: parent
                    text: editorRoot.comparing ? qsTr("Original") : qsTr("Compare")
                    font.family: "Lato"
                    font.pixelSize: 12
                    font.weight: Font.Bold
                    color: editorRoot.comparing ? "#111111" : "#ffffff"
                }

                MouseArea {
                    anchors.fill: parent
                    onPressed: editorRoot.comparing = true
                    onReleased: editorRoot.comparing = false
                    onCanceled: editorRoot.comparing = false
                }
            }
        }

        // Bottom edit controls container
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 245
            color: Atmosphere.primaryColor

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Atmosphere.secondaryAlphaColor
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.topMargin: 8
                anchors.bottomMargin: 8
                spacing: 6

                EditorAdjustPanel {
                    id: adjustPanel
                    visible: editorRoot.activeTab === 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }

                EditorFilterPanel {
                    id: filterPanel
                    visible: editorRoot.activeTab === 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }

                EditorTransformPanel {
                    id: transformPanel
                    visible: editorRoot.activeTab === 2
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    onAspectCropSelected: function(ratio) { editorRoot.applyAspectCrop(ratio) }
                }

                EditorMarkupPanel {
                    id: markupPanel
                    visible: editorRoot.activeTab === 3
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    onTextSubmitted: function(txt, col) {
                        photoEditor.addTextAnnotation(txt, col, 0.5, 0.5, 0.06)
                    }
                }

                // Bottom 4-tab bar: Adjust / Filters / Transform / Markup
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    spacing: 6

                    Repeater {
                        model: [
                            { idx: 0, label: qsTr("Adjust") },
                            { idx: 1, label: qsTr("Filters") },
                            { idx: 2, label: qsTr("Transform") },
                            { idx: 3, label: qsTr("Markup") }
                        ]

                        delegate: Rectangle {
                            id: tabBtn
                            required property var modelData
                            readonly property bool active: editorRoot.activeTab === modelData.idx

                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            radius: 17
                            color: active ? Atmosphere.textColor : "transparent"

                            Text {
                                anchors.centerIn: parent
                                text: tabBtn.modelData.label
                                font.family: "Lato"
                                font.pixelSize: 12
                                font.weight: tabBtn.active ? Font.Bold : Font.Medium
                                color: tabBtn.active ? Atmosphere.primaryColor : Atmosphere.textColor
                                opacity: tabBtn.active ? 1.0 : 0.75
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: editorRoot.activeTab = tabBtn.modelData.idx
                            }
                        }
                    }
                }
            }
        }
    }

    // Export / Save dialog (Format, Resize, Quality, Save Copy vs Overwrite)
    EditorExportDialog {
        z: 40
        visible: editorRoot.exportDialogVisible
        onCancelRequested: editorRoot.exportDialogVisible = false
        onSaveCopyRequested: function(fmt, resizeMode, quality) {
            var savedPath = photoEditor.saveCopyWithOptions(fmt, resizeMode, quality)
            if (savedPath !== "") {
                editorRoot.exportDialogVisible = false
                photoModel.notifyFileModified(savedPath)
                editorRoot.saved(savedPath, true)
                editorRoot.finishClose()
            } else {
                editorRoot.saveFailed(qsTr("Could not save edited copy"))
            }
        }
        onOverwriteRequested: function(resizeMode, quality) {
            var path = photoEditor.sourcePath
            if (photoEditor.saveOverwriteWithOptions(resizeMode, quality)) {
                editorRoot.exportDialogVisible = false
                photoModel.notifyFileModified(path)
                editorRoot.saved(path, false)
                editorRoot.finishClose()
            } else {
                editorRoot.saveFailed(qsTr("Could not overwrite original photo"))
            }
        }
    }

    // Discard confirmation dialog
    Rectangle {
        anchors.fill: parent
        z: 40
        visible: editorRoot.discardDialogVisible
        color: Qt.rgba(0, 0, 0, 0.65)
        MouseArea { anchors.fill: parent; onClicked: editorRoot.discardDialogVisible = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 310)
            height: discardCol.implicitHeight + 36
            radius: 16
            color: Atmosphere.primaryColor
            border.color: Atmosphere.secondaryAlphaColor
            border.width: 1
            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: discardCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 12

                CutieLabel { text: qsTr("Discard Changes?"); font.pixelSize: 18; font.weight: Font.Bold }
                CutieLabel { Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: 0.8; font.pixelSize: 13; text: qsTr("Your unsaved edits will be lost.") }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    CutieButton { Layout.fillWidth: true; buttonText: qsTr("Keep Editing"); onClicked: editorRoot.discardDialogVisible = false }
                    CutieButton { Layout.fillWidth: true; color: "#c0392b"; buttonText: qsTr("Discard"); onClicked: editorRoot.finishClose() }
                }
            }
        }
    }

    component TopCircleBtn: Rectangle {
        property string glyph: ""
        signal clicked()

        Layout.preferredWidth: 38
        Layout.preferredHeight: 38
        radius: 19
        opacity: enabled ? 1.0 : 0.35
        color: tcMouse.pressed ? Qt.rgba(1, 1, 1, 0.22) : "transparent"

        Text {
            anchors.centerIn: parent
            text: parent.glyph
            font.pixelSize: 20
            font.weight: Font.Bold
            color: "#ffffff"
        }

        MouseArea {
            id: tcMouse
            anchors.fill: parent
            enabled: parent.enabled
            onClicked: parent.clicked()
        }
    }

    component CropHandle: Item {
        id: handle
        property string corner: "tl"
        property real cx: 0
        property real cy: 0
        property real overlayWidth: 1
        property real overlayHeight: 1

        x: cx - width / 2
        y: cy - height / 2
        width: 32
        height: 32

        Rectangle {
            anchors.centerIn: parent
            width: 14
            height: 14
            radius: 7
            color: "#ffffff"
            border.color: "#111111"
            border.width: 2
        }

        MouseArea {
            anchors.fill: parent
            property real startX: 0
            property real startY: 0
            property real oX: 0
            property real oY: 0
            property real oW: 1
            property real oH: 1

            onPressed: function(mouse) {
                photoEditor.beginBatchEdit()
                var pt = mapToItem(handle.parent, mouse.x, mouse.y)
                startX = pt.x
                startY = pt.y
                oX = photoEditor.cropX
                oY = photoEditor.cropY
                oW = photoEditor.cropWidth
                oH = photoEditor.cropHeight
            }
            onPositionChanged: function(mouse) {
                var pt = mapToItem(handle.parent, mouse.x, mouse.y)
                var dx = (pt.x - startX) / Math.max(1, handle.overlayWidth)
                var dy = (pt.y - startY) / Math.max(1, handle.overlayHeight)
                var minSize = 0.12

                var nx = oX, ny = oY, nw = oW, nh = oH
                if (handle.corner === "tl") {
                    nx = Math.max(0.0, Math.min(oX + oW - minSize, oX + dx))
                    ny = Math.max(0.0, Math.min(oY + oH - minSize, oY + dy))
                    nw = oW - (nx - oX); nh = oH - (ny - oY)
                } else if (handle.corner === "tr") {
                    ny = Math.max(0.0, Math.min(oY + oH - minSize, oY + dy))
                    nw = Math.max(minSize, Math.min(1.0 - oX, oW + dx))
                    nh = oH - (ny - oY)
                } else if (handle.corner === "bl") {
                    nx = Math.max(0.0, Math.min(oX + oW - minSize, oX + dx))
                    nw = oW - (nx - oX)
                    nh = Math.max(minSize, Math.min(1.0 - oY, oH + dy))
                } else if (handle.corner === "br") {
                    nw = Math.max(minSize, Math.min(1.0 - oX, oW + dx))
                    nh = Math.max(minSize, Math.min(1.0 - oY, oH + dy))
                }
                photoEditor.setCropRect(nx, ny, nw, nh)
            }
            onReleased: photoEditor.endBatchEdit()
        }
    }
}
