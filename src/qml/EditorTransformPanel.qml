import Cutie
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: transformPanel
    spacing: 8

    signal aspectCropSelected(real ratio)

    // Fine Straighten (-45° to +45°)
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        spacing: 8

        CutieLabel {
            text: qsTr("Straighten")
            font.pixelSize: 13
            font.weight: Font.Bold
        }

        Rectangle {
            readonly property real deg: straightSlider.pressed ? straightSlider.value : photoEditor.straightenAngle
            height: 22
            width: degText.implicitWidth + 14
            radius: 11
            color: Math.abs(deg) > 0.1 ? Atmosphere.secondaryAlphaColor : "transparent"

            CutieLabel {
                id: degText
                anchors.centerIn: parent
                text: (parent.deg > 0 ? "+" : "") + parent.deg.toFixed(1) + "°"
                font.pixelSize: 12
                font.weight: Font.Bold
            }

            MouseArea {
                anchors.fill: parent
                onClicked: photoEditor.straightenAngle = 0.0
            }
        }

        Item { Layout.fillWidth: true }
    }

    CutieSlider {
        id: straightSlider
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        from: -45.0
        to: 45.0
        stepSize: 0.5
        value: photoEditor.straightenAngle

        onPressedChanged: {
            if (pressed)
                photoEditor.beginBatchEdit()
            else
                photoEditor.endBatchEdit()
        }
        onMoved: photoEditor.straightenAngle = value
    }

    // Rotate 90° & Flip row
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 14
        Layout.rightMargin: 14
        spacing: 8

        ActionBtn { label: qsTr("Rotate L"); glyph: "↺"; onTriggered: photoEditor.rotateLeft() }
        ActionBtn { label: qsTr("Rotate R"); glyph: "↻"; onTriggered: photoEditor.rotateRight() }
        ActionBtn { label: qsTr("Flip H"); glyph: "⇄"; active: photoEditor.flipHorizontal; onTriggered: photoEditor.toggleFlipHorizontal() }
        ActionBtn { label: qsTr("Flip V"); glyph: "⇅"; active: photoEditor.flipVertical; onTriggered: photoEditor.toggleFlipVertical() }
    }

    // Aspect ratio crop presets
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 14
        Layout.rightMargin: 14
        spacing: 6

        CutieLabel { text: qsTr("Crop:"); font.pixelSize: 12; opacity: 0.75 }

        Repeater {
            model: [
                { label: qsTr("Full"), ratio: 0 },
                { label: "1:1",  ratio: 1.0 },
                { label: "4:3",  ratio: 4.0 / 3.0 },
                { label: "16:9", ratio: 16.0 / 9.0 },
                { label: "3:4",  ratio: 3.0 / 4.0 }
            ]

            delegate: Rectangle {
                id: rBtn
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                radius: 9
                color: rMouse.pressed ? Atmosphere.secondaryColor : Atmosphere.secondaryAlphaColor

                CutieLabel {
                    anchors.centerIn: parent
                    text: rBtn.modelData.label
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: rMouse
                    anchors.fill: parent
                    onClicked: transformPanel.aspectCropSelected(rBtn.modelData.ratio)
                }
            }
        }
    }

    component ActionBtn: Rectangle {
        id: ab
        property string label: ""
        property string glyph: ""
        property bool active: false
        signal triggered()

        Layout.fillWidth: true
        Layout.preferredHeight: 46
        radius: 10
        color: (aMouse.pressed || active) ? Atmosphere.secondaryColor : Atmosphere.secondaryAlphaColor
        border.color: active ? Atmosphere.textColor : "transparent"
        border.width: active ? 1.5 : 0

        Row {
            anchors.centerIn: parent
            spacing: 4
            Text { text: ab.glyph; font.pixelSize: 15; color: Atmosphere.textColor }
            CutieLabel { text: ab.label; font.pixelSize: 11 }
        }

        MouseArea {
            id: aMouse
            anchors.fill: parent
            onClicked: ab.triggered()
        }
    }
}
