import Cutie
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: viewerRoot

    property int currentIndex: 0
    property bool isOpen: false
    property bool chromeVisible: true
    property bool animatingOpen: false
    property bool animatingClose: false
    property rect originRect: Qt.rect(0, 0, 100, 100)
    property url heroSource: ""
    property real dismissDragY: 0.0

    property bool menuOpen: false
    property bool detailsVisible: false
    property bool deleteConfirmVisible: false

    // Slideshow state
    property bool slideshowActive: false
    property int slideshowIntervalSec: 3

    property int refreshTick: 0
    readonly property var currentPhoto: (refreshTick >= 0 && photoModel.count > 0)
        ? photoModel.get(currentIndex)
        : ({})
    readonly property bool currentZoomed: photoPager.currentItem ? photoPager.currentItem.isZoomed : false
    readonly property bool currentPinching: photoPager.currentItem ? photoPager.currentItem.isPinching : false
    readonly property bool inTrash: !!currentPhoto.isTrashed

    signal closed()
    signal editRequested(string filePath, int photoIndex)
    signal toastRequested(string message)

    visible: isOpen || animatingOpen || animatingClose
    focus: visible

    function openAt(index, fileUrl, rect) {
        currentIndex = index
        heroSource = fileUrl
        originRect = rect
        chromeVisible = true
        menuOpen = false
        detailsVisible = false
        deleteConfirmVisible = false
        slideshowActive = false
        dismissDragY = 0

        isOpen = true
        animatingClose = false
        animatingOpen = true

        photoPager.positionViewAtIndex(index, ListView.Center)
        photoPager.currentIndex = index
        if (photoPager.currentItem)
            photoPager.currentItem.resetZoom(false)

        heroImage.x = rect.x
        heroImage.y = rect.y
        heroImage.width = rect.width
        heroImage.height = rect.height
        heroImage.radius = 10
        backdrop.opacity = 0.0
        contentContainer.opacity = 0.0
        contentContainer.scale = 1.0
        refreshTick++

        openAnim.restart()
    }

    function closeViewer() {
        if (animatingClose)
            return
        slideshowActive = false
        menuOpen = false
        detailsVisible = false
        deleteConfirmVisible = false
        animatingOpen = false
        animatingClose = true
        closeAnim.restart()
    }

    function jumpToPath(filePath) {
        refreshTick++
        var idx = photoModel.indexOfPath(filePath)
        if (idx >= 0) {
            currentIndex = idx
            photoPager.positionViewAtIndex(idx, ListView.Center)
            photoPager.currentIndex = idx
        }
    }

    function cycleSlideshowSpeed() {
        var speeds = [2, 3, 5, 8]
        var idx = speeds.indexOf(slideshowIntervalSec)
        slideshowIntervalSec = speeds[(idx + 1) % speeds.length]
    }

    Connections {
        target: photoModel
        function syncAfterModelChange() {
            viewerRoot.refreshTick++
            if (!viewerRoot.isOpen)
                return
            if (photoModel.count === 0) {
                viewerRoot.closeViewer()
            } else if (viewerRoot.currentIndex >= photoModel.count) {
                viewerRoot.currentIndex = photoModel.count - 1
                photoPager.positionViewAtIndex(viewerRoot.currentIndex, ListView.Center)
                photoPager.currentIndex = viewerRoot.currentIndex
            }
        }
        function onModelReset() { syncAfterModelChange() }
        function onRowsRemoved() { syncAfterModelChange() }
        function onRowsInserted() { viewerRoot.refreshTick++ }
        function onDataChanged() { viewerRoot.refreshTick++ }
    }

    Timer {
        id: slideshowTimer
        running: viewerRoot.isOpen && viewerRoot.slideshowActive && photoModel.count > 1
        repeat: true
        interval: viewerRoot.slideshowIntervalSec * 1000
        onTriggered: {
            var nextIdx = (viewerRoot.currentIndex + 1) % photoModel.count
            viewerRoot.currentIndex = nextIdx
            photoPager.currentIndex = nextIdx
        }
    }

    Keys.onEscapePressed: {
        if (menuOpen)
            menuOpen = false
        else if (detailsVisible)
            detailsVisible = false
        else if (deleteConfirmVisible)
            deleteConfirmVisible = false
        else if (slideshowActive)
            slideshowActive = false
        else
            closeViewer()
    }

    // Zoom-in open animation from tapped thumbnail
    ParallelAnimation {
        id: openAnim
        NumberAnimation { target: backdrop; property: "opacity"; to: 1.0; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: heroImage; property: "x"; to: 0; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: heroImage; property: "y"; to: 0; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: heroImage; property: "width"; to: viewerRoot.width; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: heroImage; property: "height"; to: viewerRoot.height; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: heroImage; property: "radius"; to: 0; duration: 220; easing.type: Easing.OutCubic }
        onFinished: {
            contentContainer.opacity = 1.0
            viewerRoot.animatingOpen = false
        }
    }

    // Zoom-out close animation
    ParallelAnimation {
        id: closeAnim
        NumberAnimation { target: contentContainer; property: "scale"; to: 0.86; duration: 200; easing.type: Easing.InCubic }
        NumberAnimation { target: contentContainer; property: "opacity"; to: 0.0; duration: 200; easing.type: Easing.InCubic }
        NumberAnimation { target: backdrop; property: "opacity"; to: 0.0; duration: 200; easing.type: Easing.InCubic }
        onFinished: {
            viewerRoot.animatingClose = false
            viewerRoot.isOpen = false
            viewerRoot.dismissDragY = 0
            viewerRoot.closed()
        }
    }

    // Background scrim (fades as user swipes downward to dismiss)
    Rectangle {
        id: backdrop
        anchors.fill: parent
        color: "#0b0b0d"
        readonly property real dragFade: Math.max(0.15, 1.0 - viewerRoot.dismissDragY / 360.0)
        opacity: 1.0

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }
    }

    // Hero image shown only during zoom-in animation
    Rectangle {
        id: heroImage
        visible: viewerRoot.animatingOpen
        clip: true
        color: "transparent"

        Image {
            anchors.fill: parent
            source: viewerRoot.heroSource
            fillMode: Image.PreserveAspectFit
            autoTransform: true
            cache: false
        }
    }

    // Swipeable photo pager
    Item {
        id: contentContainer
        anchors.fill: parent
        visible: !viewerRoot.animatingOpen

        ListView {
            id: photoPager
            anchors.fill: parent
            orientation: ListView.Horizontal
            snapMode: ListView.SnapOneItem
            highlightRangeMode: ListView.StrictlyEnforceRange
            highlightMoveDuration: 240
            boundsBehavior: Flickable.DragAndOvershootBounds
            cacheBuffer: width * 2
            interactive: !viewerRoot.currentZoomed && !viewerRoot.currentPinching
                         && !viewerRoot.menuOpen && !viewerRoot.detailsVisible
                         && !viewerRoot.deleteConfirmVisible

            model: photoModel

            onCurrentIndexChanged: {
                if (currentIndex >= 0 && currentIndex !== viewerRoot.currentIndex) {
                    viewerRoot.currentIndex = currentIndex
                    filmstrip.positionViewAtIndex(currentIndex, ListView.Center)
                }
            }

            delegate: ZoomablePhoto {
                required property int index
                required property url fileUrl
                required property int revision

                width: photoPager.width
                height: photoPager.height
                imageSource: fileUrl
                fileRevision: revision
                isCurrent: ListView.isCurrentItem

                onSingleTapped: {
                    if (viewerRoot.menuOpen)
                        viewerRoot.menuOpen = false
                    else if (viewerRoot.slideshowActive)
                        viewerRoot.slideshowActive = false
                    else
                        viewerRoot.chromeVisible = !viewerRoot.chromeVisible
                }

                onDismissOffsetChanged: function(offsetY) {
                    viewerRoot.dismissDragY = offsetY
                    if (!viewerRoot.animatingOpen && !viewerRoot.animatingClose)
                        backdrop.opacity = Math.max(0.15, 1.0 - offsetY / 360.0)
                }

                onDismissRequested: viewerRoot.closeViewer()
            }
        }
    }

    // Top bar: Back button on left, title in center, 3-dots menu button on right
    Item {
        id: topBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 68
        visible: opacity > 0.01
        enabled: viewerRoot.chromeVisible && !viewerRoot.slideshowActive
        opacity: (viewerRoot.chromeVisible && !viewerRoot.slideshowActive && viewerRoot.dismissDragY < 20)
            ? backdrop.opacity : 0.0

        Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.InOutQuad } }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.72) }
                GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.0) }
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            anchors.topMargin: 8
            spacing: 10

            // Back button
            Rectangle {
                Layout.preferredWidth: 44
                Layout.preferredHeight: 44
                radius: 22
                color: backMouse.pressed ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(0, 0, 0, 0.35)

                Text {
                    anchors.centerIn: parent
                    text: "←"
                    font.pixelSize: 22
                    font.weight: Font.Bold
                    color: "#ffffff"
                }

                MouseArea {
                    id: backMouse
                    anchors.fill: parent
                    onClicked: viewerRoot.closeViewer()
                }
            }

            // Title & counter
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    text: viewerRoot.currentPhoto.fileName || ""
                    font.family: "Lato"
                    font.pixelSize: 15
                    font.weight: Font.Bold
                    color: "#ffffff"
                    elide: Text.ElideMiddle
                }

                Text {
                    Layout.fillWidth: true
                    text: photoModel.count > 0
                        ? "%1 / %2  •  %3%4"
                            .arg(viewerRoot.currentIndex + 1)
                            .arg(photoModel.count)
                            .arg(viewerRoot.currentPhoto.folder || "")
                            .arg(viewerRoot.currentPhoto.isFavorite ? "  ★" : "")
                        : ""
                    font.family: "Lato"
                    font.pixelSize: 12
                    color: "#cccccc"
                    elide: Text.ElideRight
                }
            }

            // 3-dots menu button
            Rectangle {
                Layout.preferredWidth: 44
                Layout.preferredHeight: 44
                radius: 22
                color: (dotsMouse.pressed || viewerRoot.menuOpen)
                    ? Qt.rgba(1, 1, 1, 0.24)
                    : Qt.rgba(0, 0, 0, 0.35)

                Column {
                    anchors.centerIn: parent
                    spacing: 4
                    Repeater {
                        model: 3
                        Rectangle { width: 4; height: 4; radius: 2; color: "#ffffff" }
                    }
                }

                MouseArea {
                    id: dotsMouse
                    anchors.fill: parent
                    onClicked: viewerRoot.menuOpen = !viewerRoot.menuOpen
                }
            }
        }
    }

    // Bottom filmstrip scrubber (visible when chrome is visible and multiple photos exist)
    Rectangle {
        id: filmstripBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 68
        visible: opacity > 0.01 && photoModel.count > 1
        enabled: viewerRoot.chromeVisible && !viewerRoot.slideshowActive
        opacity: (viewerRoot.chromeVisible && !viewerRoot.slideshowActive && viewerRoot.dismissDragY < 20)
            ? backdrop.opacity : 0.0
        color: Qt.rgba(0, 0, 0, 0.58)

        Behavior on opacity { NumberAnimation { duration: 160 } }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        ListView {
            id: filmstrip
            anchors.fill: parent
            anchors.topMargin: 8
            anchors.bottomMargin: 8
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            orientation: ListView.Horizontal
            spacing: 6
            clip: true
            model: photoModel

            delegate: Rectangle {
                required property int index
                required property url fileUrl
                readonly property bool isActive: index === viewerRoot.currentIndex

                width: isActive ? 54 : 44
                height: 52
                radius: 6
                clip: true
                color: "#222222"
                border.color: isActive ? "#ffffff" : "transparent"
                border.width: isActive ? 2 : 0
                opacity: isActive ? 1.0 : 0.65

                Behavior on width { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

                Image {
                    anchors.fill: parent
                    source: fileUrl
                    sourceSize: Qt.size(96, 96)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    autoTransform: true
                    cache: false
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        viewerRoot.currentIndex = index
                        photoPager.positionViewAtIndex(index, ListView.Center)
                        photoPager.currentIndex = index
                    }
                }
            }
        }
    }

    // Floating slideshow controls pill
    Rectangle {
        visible: viewerRoot.slideshowActive
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        height: 40
        width: slideRow.implicitWidth + 28
        radius: 20
        color: Qt.rgba(0, 0, 0, 0.72)
        border.color: Qt.rgba(1, 1, 1, 0.25)
        border.width: 1

        Row {
            id: slideRow
            anchors.centerIn: parent
            spacing: 16

            Text {
                text: "⏸ " + qsTr("Stop Slideshow")
                font.family: "Lato"
                font.pixelSize: 13
                font.weight: Font.Bold
                color: "#ffffff"
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -6
                    onClicked: viewerRoot.slideshowActive = false
                }
            }

            Rectangle { width: 1; height: 18; color: Qt.rgba(1, 1, 1, 0.3) }

            Text {
                text: viewerRoot.slideshowIntervalSec + "s"
                font.family: "Lato"
                font.pixelSize: 13
                font.weight: Font.Bold
                color: "#7dd3fc"
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -6
                    onClicked: viewerRoot.cycleSlideshowSpeed()
                }
            }
        }
    }

    // Dismiss backdrop for 3-dots submenu
    MouseArea {
        anchors.fill: parent
        visible: viewerRoot.menuOpen
        z: 19
        onClicked: viewerRoot.menuOpen = false
    }

    // 3-dots submenu popup
    Rectangle {
        id: overflowMenu
        z: 20
        anchors.top: topBar.bottom
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.topMargin: 2
        width: 210
        height: menuColumn.implicitHeight + 12
        radius: 12
        color: Atmosphere.primaryColor
        border.color: Atmosphere.secondaryAlphaColor
        border.width: 1
        visible: opacity > 0.01
        opacity: viewerRoot.menuOpen ? 1.0 : 0.0
        scale: viewerRoot.menuOpen ? 1.0 : 0.92
        transformOrigin: Item.TopRight

        Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

        ColumnLayout {
            id: menuColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 2

            // Edit button
            SubMenuItem {
                visible: !viewerRoot.inTrash
                glyph: "✎"
                label: qsTr("Edit")
                bold: true
                onClicked: {
                    viewerRoot.menuOpen = false
                    if (viewerRoot.currentPhoto.filePath)
                        viewerRoot.editRequested(viewerRoot.currentPhoto.filePath, viewerRoot.currentIndex)
                }
            }

            // Favorite / Unfavorite
            SubMenuItem {
                visible: !viewerRoot.inTrash
                glyph: viewerRoot.currentPhoto.isFavorite ? "★" : "☆"
                label: viewerRoot.currentPhoto.isFavorite ? qsTr("Unfavorite") : qsTr("Favorite")
                onClicked: {
                    viewerRoot.menuOpen = false
                    var isFav = photoModel.toggleFavorite(viewerRoot.currentIndex)
                    viewerRoot.refreshTick++
                    viewerRoot.toastRequested(isFav ? qsTr("Added to Favorites") : qsTr("Removed from Favorites"))
                }
            }

            // Slideshow
            SubMenuItem {
                visible: photoModel.count > 1
                glyph: "▶"
                label: qsTr("Slideshow")
                onClicked: {
                    viewerRoot.menuOpen = false
                    viewerRoot.slideshowActive = true
                }
            }

            // Details & EXIF Histogram
            SubMenuItem {
                glyph: "ⓘ"
                label: qsTr("Details & EXIF")
                onClicked: {
                    viewerRoot.menuOpen = false
                    detailsDialog.loadForPhoto(viewerRoot.currentPhoto)
                    viewerRoot.detailsVisible = true
                }
            }

            // Restore (only in Trash view)
            SubMenuItem {
                visible: viewerRoot.inTrash
                glyph: "↩"
                label: qsTr("Restore Photo")
                onClicked: {
                    viewerRoot.menuOpen = false
                    var idx = viewerRoot.currentIndex
                    if (photoModel.restoreFromTrash(idx)) {
                        viewerRoot.toastRequested(qsTr("Photo restored"))
                        if (photoModel.count === 0) {
                            viewerRoot.closeViewer()
                        } else {
                            var nextIdx = Math.min(idx, photoModel.count - 1)
                            viewerRoot.currentIndex = nextIdx
                            photoPager.positionViewAtIndex(nextIdx, ListView.Center)
                            photoPager.currentIndex = nextIdx
                        }
                    }
                }
            }

            // Move to Trash / Delete Forever
            SubMenuItem {
                glyph: "🗑"
                label: viewerRoot.inTrash ? qsTr("Delete Forever") : qsTr("Move to Trash")
                destructive: true
                onClicked: {
                    viewerRoot.menuOpen = false
                    viewerRoot.deleteConfirmVisible = true
                }
            }
        }
    }

    // EXIF & RGB Histogram Details dialog
    PhotoDetailsDialog {
        id: detailsDialog
        z: 30
        visible: viewerRoot.detailsVisible
        onCloseRequested: viewerRoot.detailsVisible = false
    }

    // Trash / Delete confirmation overlay
    Rectangle {
        anchors.fill: parent
        z: 30
        visible: viewerRoot.deleteConfirmVisible
        color: Qt.rgba(0, 0, 0, 0.65)
        MouseArea { anchors.fill: parent; onClicked: viewerRoot.deleteConfirmVisible = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 320)
            height: deleteCol.implicitHeight + 36
            radius: 16
            color: Atmosphere.primaryColor
            border.color: Atmosphere.secondaryAlphaColor
            border.width: 1
            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: deleteCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 14

                CutieLabel {
                    text: viewerRoot.inTrash ? qsTr("Delete Forever?") : qsTr("Move to Trash?")
                    font.pixelSize: 18
                    font.weight: Font.Bold
                }

                CutieLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    opacity: 0.85
                    font.pixelSize: 14
                    text: viewerRoot.inTrash
                        ? qsTr("This will permanently delete \"%1\".").arg(viewerRoot.currentPhoto.fileName || "")
                        : qsTr("\"%1\" will be moved to Trash and can be restored later.").arg(viewerRoot.currentPhoto.fileName || "")
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    CutieButton {
                        Layout.fillWidth: true
                        buttonText: qsTr("Cancel")
                        onClicked: viewerRoot.deleteConfirmVisible = false
                    }

                    CutieButton {
                        Layout.fillWidth: true
                        color: "#c0392b"
                        buttonText: viewerRoot.inTrash ? qsTr("Delete") : qsTr("Trash")
                        onClicked: {
                            var idx = viewerRoot.currentIndex
                            viewerRoot.deleteConfirmVisible = false
                            var ok = viewerRoot.inTrash
                                ? photoModel.deletePhoto(idx)
                                : photoModel.moveToTrash(idx)
                            if (ok) {
                                viewerRoot.toastRequested(viewerRoot.inTrash ? qsTr("Photo deleted") : qsTr("Moved to Trash"))
                                if (photoModel.count === 0) {
                                    viewerRoot.closeViewer()
                                } else {
                                    var nextIdx = Math.min(idx, photoModel.count - 1)
                                    viewerRoot.currentIndex = nextIdx
                                    photoPager.positionViewAtIndex(nextIdx, ListView.Center)
                                    photoPager.currentIndex = nextIdx
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    component SubMenuItem: Rectangle {
        id: smItem
        property string glyph: ""
        property string label: ""
        property bool bold: false
        property bool destructive: false
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 44
        radius: 8
        color: smMouse.pressed
            ? (smItem.destructive ? Qt.rgba(0.9, 0.2, 0.2, 0.2) : Atmosphere.secondaryAlphaColor)
            : "transparent"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 12

            Text {
                text: smItem.glyph
                font.pixelSize: 16
                color: smItem.destructive ? "#ff6b6b" : Atmosphere.textColor
            }
            Text {
                Layout.fillWidth: true
                text: smItem.label
                font.family: "Lato"
                font.pixelSize: 15
                font.weight: smItem.bold ? Font.Bold : Font.Normal
                color: smItem.destructive ? "#ff6b6b" : Atmosphere.textColor
            }
        }

        MouseArea {
            id: smMouse
            anchors.fill: parent
            onClicked: smItem.clicked()
        }
    }
}
