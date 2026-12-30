import Cutie
import QtQuick
import QtQuick.Layouts

Item {
    id: filterPanel

    readonly property var presets: [
        { key: "original", label: qsTr("Original") },
        { key: "vivid",    label: qsTr("Vivid") },
        { key: "warm",     label: qsTr("Warm") },
        { key: "cool",     label: qsTr("Cool") },
        { key: "bw",       label: qsTr("B&W") },
        { key: "sepia",    label: qsTr("Sepia") },
        { key: "fade",     label: qsTr("Fade") },
        { key: "dramatic", label: qsTr("Dramatic") }
    ]

    ListView {
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        height: 114
        orientation: ListView.Horizontal
        spacing: 10
        clip: true
        model: filterPanel.presets

        delegate: Rectangle {
            id: filterCard
            required property var modelData
            readonly property bool selected: photoEditor.filterName === modelData.key

            width: 82
            height: 108
            radius: 12
            color: selected ? Atmosphere.secondaryColor : Atmosphere.secondaryAlphaColor
            border.color: selected ? Atmosphere.textColor : "transparent"
            border.width: selected ? 2 : 0

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 6

                // Live thumbnail rendered from the actual loaded photo
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 8
                    clip: true
                    color: "#222222"

                    Image {
                        anchors.fill: parent
                        source: photoEditor.imageId > 0
                            ? ("image://editor/filter/" + filterCard.modelData.key + "?id=" + photoEditor.imageId)
                            : ""
                        fillMode: Image.PreserveAspectCrop
                        cache: false
                        asynchronous: true
                    }
                }

                CutieLabel {
                    Layout.alignment: Qt.AlignHCenter
                    text: filterCard.modelData.label
                    font.pixelSize: 12
                    font.weight: filterCard.selected ? Font.Bold : Font.Normal
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: photoEditor.filterName = filterCard.modelData.key
            }
        }
    }
}
