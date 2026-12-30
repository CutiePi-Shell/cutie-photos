import Cutie
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: exportOverlay

    property string selectedFormat: "jpg"
    property string selectedResize: "original"
    property int selectedQuality: 92

    readonly property var availableFormats: {
        var all = [
            { key: "jpg",  label: "JPG" },
            { key: "png",  label: "PNG" },
            { key: "webp", label: "WebP" }
        ]
        var writable = photoEditor.writableFormats
        var filtered = []
        for (var i = 0; i < all.length; ++i) {
            if (writable.indexOf(all[i].key) !== -1)
                filtered.push(all[i])
        }
        return filtered.length > 0 ? filtered : [{ key: "jpg", label: "JPG" }]
    }

    onAvailableFormatsChanged: {
        var ok = false
        for (var i = 0; i < availableFormats.length; ++i) {
            if (availableFormats[i].key === selectedFormat)
                ok = true
        }
        if (!ok && availableFormats.length > 0)
            selectedFormat = availableFormats[0].key
    }

    signal cancelRequested()
    signal saveCopyRequested(string format, string resizeMode, int quality)
    signal overwriteRequested(string resizeMode, int quality)

    anchors.fill: parent
    color: Qt.rgba(0, 0, 0, 0.68)

    MouseArea {
        anchors.fill: parent
        onClicked: exportOverlay.cancelRequested()
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 36, 340)
        height: exportCol.implicitHeight + 36
        radius: 16
        color: Atmosphere.primaryColor
        border.color: Atmosphere.secondaryAlphaColor
        border.width: 1

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            id: exportCol
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            CutieLabel {
                text: qsTr("Save & Export")
                font.pixelSize: 18
                font.weight: Font.Bold
            }

            // Format picker (for Save as Copy)
            CutieLabel { text: qsTr("Copy Format"); font.pixelSize: 12; opacity: 0.75 }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: exportOverlay.availableFormats
                    delegate: OptionPill {
                        required property var modelData
                        label: modelData.label
                        active: exportOverlay.selectedFormat === modelData.key
                        onClicked: exportOverlay.selectedFormat = modelData.key
                    }
                }
            }

            // Resize picker
            CutieLabel { text: qsTr("Resolution"); font.pixelSize: 12; opacity: 0.75 }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: [
                        { key: "original", label: qsTr("Original") },
                        { key: "1080p",    label: "1080p" },
                        { key: "50%",      label: "50%" }
                    ]
                    delegate: OptionPill {
                        required property var modelData
                        label: modelData.label
                        active: exportOverlay.selectedResize === modelData.key
                        onClicked: exportOverlay.selectedResize = modelData.key
                    }
                }
            }

            // Quality slider (for JPG and WebP)
            RowLayout {
                visible: exportOverlay.selectedFormat !== "png"
                Layout.fillWidth: true
                CutieLabel { text: qsTr("Quality"); font.pixelSize: 12; opacity: 0.75 }
                Item { Layout.fillWidth: true }
                CutieLabel { text: exportOverlay.selectedQuality + "%"; font.pixelSize: 12; font.weight: Font.Bold }
            }

            CutieSlider {
                visible: exportOverlay.selectedFormat !== "png"
                Layout.fillWidth: true
                from: 60
                to: 100
                stepSize: 2
                value: exportOverlay.selectedQuality
                onMoved: exportOverlay.selectedQuality = Math.round(value)
            }

            CutieButton {
                Layout.fillWidth: true
                Layout.topMargin: 4
                color: "#3a86ff"
                buttonText: qsTr("Save as Copy")
                onClicked: exportOverlay.saveCopyRequested(
                    exportOverlay.selectedFormat,
                    exportOverlay.selectedResize,
                    exportOverlay.selectedQuality
                )
            }

            CutieButton {
                Layout.fillWidth: true
                enabled: photoEditor.canOverwrite
                opacity: enabled ? 1.0 : 0.45
                buttonText: qsTr("Overwrite Original")
                onClicked: exportOverlay.overwriteRequested(
                    exportOverlay.selectedResize,
                    exportOverlay.selectedQuality
                )
            }

            CutieLabel {
                visible: !photoEditor.canOverwrite
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 11
                opacity: 0.7
                text: qsTr("Original format cannot be overwritten directly — use Save as Copy.")
            }

            CutieButton {
                Layout.fillWidth: true
                buttonText: qsTr("Cancel")
                onClicked: exportOverlay.cancelRequested()
            }
        }
    }

    component OptionPill: Rectangle {
        property string label: ""
        property bool active: false
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 34
        radius: 10
        color: active ? Atmosphere.textColor : Atmosphere.secondaryAlphaColor

        Text {
            anchors.centerIn: parent
            text: parent.label
            font.family: "Lato"
            font.pixelSize: 12
            font.weight: parent.active ? Font.Bold : Font.Medium
            color: parent.active ? Atmosphere.primaryColor : Atmosphere.textColor
        }

        MouseArea {
            anchors.fill: parent
            onClicked: parent.clicked()
        }
    }
}
