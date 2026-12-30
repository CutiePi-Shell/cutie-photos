import Cutie
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: markupPanel
    spacing: 8

    // Active tool: "pen", "highlighter", "arrow", "rect", "mosaic", "text"
    property string activeTool: "pen"
    property color activeColor: "#ff3b30"
    property real brushWidth: 0.014

    signal textSubmitted(string text, color textColor)

    readonly property var tools: [
        { key: "pen",         label: qsTr("Pen"),    icon: "✎" },
        { key: "highlighter", label: qsTr("Mark"),   icon: "🖍" },
        { key: "arrow",       label: qsTr("Arrow"),  icon: "↗" },
        { key: "rect",        label: qsTr("Box"),    icon: "▭" },
        { key: "mosaic",      label: qsTr("Blur"),   icon: "▦" },
        { key: "text",        label: qsTr("Text"),   icon: "T" }
    ]

    readonly property var palette: [
        "#ff3b30", "#ff9500", "#ffd60a", "#34c759", "#0a84ff", "#bf5af2", "#ffffff", "#111111"
    ]

    // Text input bar (visible when Text tool is selected)
    RowLayout {
        visible: markupPanel.activeTool === "text"
        Layout.fillWidth: true
        Layout.leftMargin: 14
        Layout.rightMargin: 14
        spacing: 8

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            radius: 10
            color: Atmosphere.secondaryAlphaColor

            TextField {
                id: labelInput
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                placeholderText: qsTr("Type text to place on photo...")
                color: Atmosphere.textColor
                font.family: "Lato"
                font.pixelSize: 13
                background: null
                onAccepted: addTextBtn.trigger()
            }
        }

        Rectangle {
            id: addTextBtn
            Layout.preferredHeight: 36
            Layout.preferredWidth: addLbl.implicitWidth + 20
            radius: 10
            color: "#3a86ff"

            function trigger() {
                if (labelInput.text.trim() !== "") {
                    markupPanel.textSubmitted(labelInput.text, markupPanel.activeColor)
                    labelInput.text = ""
                }
            }

            Text {
                id: addLbl
                anchors.centerIn: parent
                text: qsTr("Add")
                font.family: "Lato"
                font.pixelSize: 13
                font.weight: Font.Bold
                color: "#ffffff"
            }

            MouseArea {
                anchors.fill: parent
                onClicked: addTextBtn.trigger()
            }
        }
    }

    // Color swatches + Brush size + Clear (when not in Text entry, or colors for Text too)
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 14
        Layout.rightMargin: 14
        spacing: 6

        // Color dots (hidden for Mosaic blur brush)
        Repeater {
            model: markupPanel.activeTool === "mosaic" ? [] : markupPanel.palette

            delegate: Rectangle {
                required property string modelData
                readonly property bool selected: Qt.colorEqual(markupPanel.activeColor, modelData)
                width: 24
                height: 24
                radius: 12
                color: modelData
                border.color: selected ? "#3a86ff" : Qt.rgba(1, 1, 1, 0.45)
                border.width: selected ? 3 : 1

                MouseArea {
                    anchors.fill: parent
                    onClicked: markupPanel.activeColor = modelData
                }
            }
        }

        // Size selector for Mosaic / Draw tools
        CutieLabel {
            visible: markupPanel.activeTool === "mosaic"
            text: qsTr("Mosaic Blur Size:")
            font.pixelSize: 12
            opacity: 0.85
        }

        Item { Layout.fillWidth: true }

        // Small / Medium / Large size pills
        Repeater {
            model: [
                { label: "S", size: 0.008 },
                { label: "M", size: 0.014 },
                { label: "L", size: 0.026 }
            ]

            delegate: Rectangle {
                required property var modelData
                readonly property bool selected: Math.abs(markupPanel.brushWidth - modelData.size) < 0.002
                visible: markupPanel.activeTool !== "text"
                width: 26
                height: 26
                radius: 13
                color: selected ? Atmosphere.textColor : Atmosphere.secondaryAlphaColor

                Text {
                    anchors.centerIn: parent
                    text: modelData.label
                    font.family: "Lato"
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    color: selected ? Atmosphere.primaryColor : Atmosphere.textColor
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: markupPanel.brushWidth = modelData.size
                }
            }
        }

        // Clear all markup button
        Rectangle {
            visible: photoEditor.hasMarkup
            height: 26
            width: clearLbl.implicitWidth + 14
            radius: 13
            color: Qt.rgba(0.9, 0.25, 0.25, 0.25)

            Text {
                id: clearLbl
                anchors.centerIn: parent
                text: qsTr("Clear")
                font.family: "Lato"
                font.pixelSize: 11
                font.weight: Font.Bold
                color: "#ff6b6b"
            }

            MouseArea {
                anchors.fill: parent
                onClicked: photoEditor.clearMarkup()
            }
        }
    }

    // Tool selector strip
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        spacing: 6

        Repeater {
            model: markupPanel.tools

            delegate: Rectangle {
                id: mTool
                required property var modelData
                readonly property bool selected: markupPanel.activeTool === modelData.key

                Layout.fillWidth: true
                Layout.preferredHeight: 54
                radius: 10
                color: selected ? Atmosphere.secondaryColor : Atmosphere.secondaryAlphaColor
                border.color: selected ? Atmosphere.textColor : "transparent"
                border.width: selected ? 1.5 : 0

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 2

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: mTool.modelData.icon
                        font.pixelSize: 16
                        color: Atmosphere.textColor
                    }
                    CutieLabel {
                        Layout.alignment: Qt.AlignHCenter
                        text: mTool.modelData.label
                        font.pixelSize: 10
                        font.weight: mTool.selected ? Font.Bold : Font.Normal
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: markupPanel.activeTool = mTool.modelData.key
                }
            }
        }
    }
}
