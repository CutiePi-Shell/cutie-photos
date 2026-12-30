import Cutie
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: adjustPanel
    spacing: 8

    property string activeTool: "brightness"

    readonly property var tools: [
        { key: "brightness", label: qsTr("Brightness"), icon: "☀", min: -1.0, max: 1.0 },
        { key: "contrast",   label: qsTr("Contrast"),   icon: "◐", min: -1.0, max: 1.0 },
        { key: "saturation", label: qsTr("Saturation"), icon: "◈", min: -1.0, max: 1.0 },
        { key: "vibrance",   label: qsTr("Vibrance"),   icon: "✦", min: -1.0, max: 1.0 },
        { key: "exposure",   label: qsTr("Exposure"),   icon: "±", min: -1.0, max: 1.0 },
        { key: "warmth",     label: qsTr("Warmth"),     icon: "🌡", min: -1.0, max: 1.0 },
        { key: "tint",       label: qsTr("Tint"),       icon: "◑", min: -1.0, max: 1.0 },
        { key: "highlights", label: qsTr("Highlights"), icon: "☼", min: -1.0, max: 1.0 },
        { key: "shadows",    label: qsTr("Shadows"),    icon: "☾", min: -1.0, max: 1.0 },
        { key: "blackPoint", label: qsTr("Blacks"),     icon: "●", min: -1.0, max: 1.0 },
        { key: "clarity",    label: qsTr("Clarity"),    icon: "◇", min: 0.0,  max: 1.0 },
        { key: "sharpness",  label: qsTr("Sharpness"),  icon: "△", min: 0.0,  max: 1.0 },
        { key: "vignette",   label: qsTr("Vignette"),   icon: "◎", min: 0.0,  max: 1.0 }
    ]

    function getValue(key) {
        switch (key) {
        case "brightness": return photoEditor.brightness
        case "contrast":   return photoEditor.contrast
        case "saturation": return photoEditor.saturation
        case "vibrance":   return photoEditor.vibrance
        case "exposure":   return photoEditor.exposure
        case "warmth":     return photoEditor.warmth
        case "tint":       return photoEditor.tint
        case "highlights": return photoEditor.highlights
        case "shadows":    return photoEditor.shadows
        case "blackPoint": return photoEditor.blackPoint
        case "clarity":    return photoEditor.clarity
        case "sharpness":  return photoEditor.sharpness
        case "vignette":   return photoEditor.vignette
        default:           return 0.0
        }
    }

    function setValue(key, val) {
        switch (key) {
        case "brightness": photoEditor.brightness = val; break
        case "contrast":   photoEditor.contrast = val; break
        case "saturation": photoEditor.saturation = val; break
        case "vibrance":   photoEditor.vibrance = val; break
        case "exposure":   photoEditor.exposure = val; break
        case "warmth":     photoEditor.warmth = val; break
        case "tint":       photoEditor.tint = val; break
        case "highlights": photoEditor.highlights = val; break
        case "shadows":    photoEditor.shadows = val; break
        case "blackPoint": photoEditor.blackPoint = val; break
        case "clarity":    photoEditor.clarity = val; break
        case "sharpness":  photoEditor.sharpness = val; break
        case "vignette":   photoEditor.vignette = val; break
        }
    }

    function currentMeta() {
        for (var i = 0; i < tools.length; ++i) {
            if (tools[i].key === activeTool)
                return tools[i]
        }
        return tools[0]
    }

    // Active tool header + Auto Enhance + Value reset pill
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        spacing: 8

        CutieLabel {
            text: adjustPanel.currentMeta().label
            font.pixelSize: 14
            font.weight: Font.Bold
        }

        // Value badge (tap to reset this single slider)
        Rectangle {
            property real val: adjustSlider.pressed
                ? adjustSlider.value
                : ((photoEditor.revision >= 0) ? adjustPanel.getValue(adjustPanel.activeTool) : 0.0)
            property int pct: Math.round(val * 100)

            height: 24
            width: valText.implicitWidth + 14
            radius: 12
            color: pct !== 0 ? Atmosphere.secondaryAlphaColor : "transparent"

            CutieLabel {
                id: valText
                anchors.centerIn: parent
                text: parent.pct > 0 ? ("+" + parent.pct) : ("" + parent.pct)
                font.pixelSize: 12
                font.weight: Font.Bold
            }

            MouseArea {
                anchors.fill: parent
                onClicked: adjustPanel.setValue(adjustPanel.activeTool, 0.0)
            }
        }

        Item { Layout.fillWidth: true }

        // One-tap Auto Enhance button
        Rectangle {
            height: 26
            width: autoLbl.implicitWidth + 20
            radius: 13
            color: autoMouse.pressed ? "#2563eb" : Atmosphere.secondaryAlphaColor

            CutieLabel {
                id: autoLbl
                anchors.centerIn: parent
                text: "✨ " + qsTr("Auto")
                font.pixelSize: 12
                font.weight: Font.Bold
            }

            MouseArea {
                id: autoMouse
                anchors.fill: parent
                onClicked: photoEditor.autoEnhance()
            }
        }
    }

    // Slider wrapped in batch edit so dragging creates one Undo step
    CutieSlider {
        id: adjustSlider
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        from: adjustPanel.currentMeta().min
        to: adjustPanel.currentMeta().max
        stepSize: 0.01
        value: (photoEditor.revision >= 0) ? adjustPanel.getValue(adjustPanel.activeTool) : 0.0

        onPressedChanged: {
            if (pressed)
                photoEditor.beginBatchEdit()
            else
                photoEditor.endBatchEdit()
        }
        onMoved: adjustPanel.setValue(adjustPanel.activeTool, value)
    }

    // Scrollable tool picker
    ListView {
        Layout.fillWidth: true
        Layout.preferredHeight: 68
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        orientation: ListView.Horizontal
        spacing: 8
        clip: true
        model: adjustPanel.tools

        delegate: Rectangle {
            id: toolBtn
            required property var modelData
            readonly property bool selected: adjustPanel.activeTool === modelData.key
            readonly property bool modified: (photoEditor.revision >= 0)
                && Math.abs(adjustPanel.getValue(modelData.key)) > 0.005

            width: 72
            height: 64
            radius: 12
            color: selected ? Atmosphere.secondaryColor : Atmosphere.secondaryAlphaColor
            border.color: selected ? Atmosphere.textColor : "transparent"
            border.width: selected ? 1.5 : 0

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 3

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: toolBtn.modelData.icon
                    font.pixelSize: 18
                    color: Atmosphere.textColor
                }
                CutieLabel {
                    Layout.alignment: Qt.AlignHCenter
                    text: toolBtn.modelData.label
                    font.pixelSize: 11
                    font.weight: toolBtn.selected ? Font.Bold : Font.Normal
                }
            }

            Rectangle {
                visible: toolBtn.modified
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 6
                width: 6
                height: 6
                radius: 3
                color: "#3a86ff"
            }

            MouseArea {
                anchors.fill: parent
                onClicked: adjustPanel.activeTool = toolBtn.modelData.key
            }
        }
    }
}
