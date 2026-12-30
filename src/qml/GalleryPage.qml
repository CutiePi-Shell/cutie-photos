import Cutie
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

CutiePage {
    id: galleryPage
    swipeNavigationEnabled: false

    signal photoSelected(int index, url fileUrl, rect originRect)
    signal toastRequested(string message)

    // Multi-select state (stores selected photoModel indices as keys in a JS object)
    property bool selectionMode: false
    property var selectedMap: ({})
    property int selectedCount: 0

    // UI toggles
    property bool searchVisible: false
    property bool sortMenuOpen: false
    property bool albumDialogVisible: false
    property bool newAlbumDialogVisible: false
    property string pendingConfirmAction: "" // "", "emptyTrash", "batchDelete", "deleteAlbum"

    readonly property bool inTrashView: photoModel.folderFilter === "trash"
    readonly property bool inAlbumView: photoModel.folderFilter.indexOf("album:") === 0
    readonly property string currentAlbumName: inAlbumView ? photoModel.folderFilter.slice(6) : ""
    property int gridColumns: 3
    readonly property bool compactGrid: gridColumns === 6

    // Grouped sections for timeline headers (rebuilt whenever photoModel changes)
    property var dateSections: []

    function rebuildSections() {
        var list = []
        var useDateHeaders = (photoModel.sortBy === "date")
        var currentSection = null

        for (var i = 0; i < photoModel.count; ++i) {
            var item = photoModel.get(i)
            var title = useDateHeaders ? (item.dateSection || "") : ""
            if (!currentSection || currentSection.title !== title) {
                currentSection = { title: title, items: [] }
                list.push(currentSection)
            }
            item.modelIndex = i
            currentSection.items.push(item)
        }
        dateSections = list
    }

    function clearSelection() {
        selectionMode = false
        selectedMap = ({})
        selectedCount = 0
    }

    function toggleSelect(idx) {
        var next = Object.assign({}, selectedMap)
        if (next[idx])
            delete next[idx]
        else
            next[idx] = true
        selectedMap = next
        selectedCount = Object.keys(next).length
        if (selectedCount === 0)
            selectionMode = false
    }

    function selectedIndicesList() {
        return Object.keys(selectedMap).map(function(k) { return Number(k) })
    }

    function rebuildSectionsPreservingScroll() {
        var savedY = sectionList.contentY
        rebuildSections()
        sectionList.contentY = Math.min(savedY, Math.max(0, sectionList.contentHeight - sectionList.height))
    }

    Component.onCompleted: rebuildSections()

    Connections {
        target: photoModel
        function onModelReset() {
            galleryPage.clearSelection()
            galleryPage.rebuildSections()
        }
        function onRowsInserted() {
            galleryPage.clearSelection()
            galleryPage.rebuildSectionsPreservingScroll()
        }
        function onRowsRemoved() {
            galleryPage.clearSelection()
            galleryPage.rebuildSectionsPreservingScroll()
        }
        function onDataChanged() {
            galleryPage.rebuildSectionsPreservingScroll()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top header row: Title + Search / Sort / Refresh buttons
        RowLayout {
            Layout.fillWidth: true
            Layout.rightMargin: 12
            Layout.bottomMargin: 12
            spacing: 6

            CutiePageHeader {
                Layout.fillWidth: true
                title: galleryPage.selectionMode
                    ? qsTr("%1 Selected").arg(galleryPage.selectedCount)
                    : qsTr("Photos")
            }

            // Search toggle
            HeaderIconBtn {
                glyph: "🔍"
                active: galleryPage.searchVisible || photoModel.searchQuery !== ""
                onClicked: {
                    galleryPage.searchVisible = !galleryPage.searchVisible
                    if (!galleryPage.searchVisible) {
                        photoModel.searchQuery = ""
                        searchField.text = ""
                    }
                }
            }

            // Sort toggle
            HeaderIconBtn {
                glyph: "⇅"
                active: galleryPage.sortMenuOpen
                onClicked: galleryPage.sortMenuOpen = !galleryPage.sortMenuOpen
            }

            // Refresh
            HeaderIconBtn {
                glyph: "↻"
                onClicked: photoModel.refresh()
            }
        }

        // Expandable search bar
        Rectangle {
            visible: galleryPage.searchVisible
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 8
            Layout.preferredHeight: 40
            radius: 12
            color: Atmosphere.secondaryAlphaColor

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                spacing: 6

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search by filename or folder...")
                    color: Atmosphere.textColor
                    placeholderTextColor: Qt.rgba(Atmosphere.textColor.r, Atmosphere.textColor.g, Atmosphere.textColor.b, 0.5)
                    font.family: "Lato"
                    font.pixelSize: 14
                    background: null
                    onTextChanged: photoModel.searchQuery = text
                }

                Text {
                    visible: searchField.text !== ""
                    text: "✕"
                    font.pixelSize: 14
                    color: Atmosphere.textColor
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -6
                        onClicked: {
                            searchField.text = ""
                            photoModel.searchQuery = ""
                        }
                    }
                }
            }
        }

        // Horizontally scrollable filter chips: All, Pictures, Downloads, Favorites, Custom Albums, + Album, Trash
        Flickable {
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 10
            Layout.preferredHeight: 36
            contentWidth: filterRow.implicitWidth
            contentHeight: height
            clip: true

            Row {
                id: filterRow
                spacing: 8

                FilterChip {
                    label: qsTr("All")
                    badge: photoModel.totalCount
                    active: photoModel.folderFilter === "all"
                    onClicked: photoModel.folderFilter = "all"
                }
                FilterChip {
                    label: qsTr("Pictures")
                    badge: photoModel.picturesCount
                    active: photoModel.folderFilter === "pictures"
                    onClicked: photoModel.folderFilter = "pictures"
                }
                FilterChip {
                    label: qsTr("Downloads")
                    badge: photoModel.downloadsCount
                    active: photoModel.folderFilter === "downloads"
                    onClicked: photoModel.folderFilter = "downloads"
                }
                FilterChip {
                    label: "★ " + qsTr("Favorites")
                    badge: photoModel.favoritesCount
                    active: photoModel.folderFilter === "favorites"
                    onClicked: photoModel.folderFilter = "favorites"
                }

                // Custom albums
                Repeater {
                    model: photoModel.albumNames
                    delegate: FilterChip {
                        required property string modelData
                        label: "📁 " + modelData
                        badge: -1
                        active: photoModel.folderFilter === ("album:" + modelData)
                        onClicked: photoModel.folderFilter = "album:" + modelData
                    }
                }

                // Create new album chip
                FilterChip {
                    label: "+ " + qsTr("Album")
                    badge: -1
                    active: false
                    onClicked: galleryPage.newAlbumDialogVisible = true
                }

                FilterChip {
                    label: "🗑 " + qsTr("Trash")
                    badge: photoModel.trashCount
                    active: photoModel.folderFilter === "trash"
                    onClicked: photoModel.folderFilter = "trash"
                }
            }
        }

        // Trash banner with Empty Trash action
        Rectangle {
            visible: galleryPage.inTrashView && photoModel.count > 0
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 8
            Layout.preferredHeight: 40
            radius: 10
            color: Qt.rgba(0.85, 0.25, 0.25, 0.18)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 10

                CutieLabel {
                    Layout.fillWidth: true
                    text: qsTr("Long-press to restore or delete")
                    font.pixelSize: 12
                    opacity: 0.9
                }

                Rectangle {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: emptyLbl.implicitWidth + 18
                    radius: 14
                    color: "#c0392b"

                    Text {
                        id: emptyLbl
                        anchors.centerIn: parent
                        text: qsTr("Empty Trash")
                        font.family: "Lato"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        color: "#ffffff"
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: galleryPage.pendingConfirmAction = "emptyTrash"
                    }
                }
            }
        }

        // Custom album banner with Delete Album action
        Rectangle {
            visible: galleryPage.inAlbumView
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 8
            Layout.preferredHeight: 40
            radius: 10
            color: Atmosphere.secondaryAlphaColor

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 10

                CutieLabel {
                    Layout.fillWidth: true
                    text: "📁 " + galleryPage.currentAlbumName
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                Rectangle {
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: delAlbumLbl.implicitWidth + 18
                    radius: 14
                    color: Qt.rgba(0.85, 0.25, 0.25, 0.22)

                    Text {
                        id: delAlbumLbl
                        anchors.centerIn: parent
                        text: qsTr("Delete Album")
                        font.family: "Lato"
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        color: "#ff6b6b"
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: galleryPage.pendingConfirmAction = "deleteAlbum"
                    }
                }
            }
        }

        // Main timeline + photo grid
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Pinch in -> 6 columns, pinch out -> 3 columns
            PinchHandler {
                id: gridPinch
                target: null
                minimumRotation: 0
                maximumRotation: 0
                grabPermissions: PointerHandler.CanTakeOverFromAnything

                property bool triggered: false

                onActiveChanged: {
                    if (active)
                        triggered = false
                }

                onActiveScaleChanged: {
                    if (!active || triggered)
                        return
                    if (activeScale < 0.8 && galleryPage.gridColumns !== 6) {
                        galleryPage.gridColumns = 6
                        triggered = true
                    } else if (activeScale > 1.25 && galleryPage.gridColumns !== 3) {
                        galleryPage.gridColumns = 3
                        triggered = true
                    }
                }
            }

            // Ctrl + MouseWheel fallback for desktop testing
            WheelHandler {
                acceptedModifiers: Qt.ControlModifier
                onWheel: function(event) {
                    if (event.angleDelta.y < 0)
                        galleryPage.gridColumns = 6
                    else if (event.angleDelta.y > 0)
                        galleryPage.gridColumns = 3
                }
            }

            ListView {
                id: sectionList
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                clip: true
                spacing: 10
                interactive: !gridPinch.active
                boundsBehavior: Flickable.DragAndOvershootBounds
                model: galleryPage.dateSections

                delegate: Column {
                    id: sectionBlock
                    required property var modelData
                    width: sectionList.width
                    spacing: 6

                    // Date timeline header with photo count on the right (shown when sorted by date)
                    RowLayout {
                        visible: sectionBlock.modelData.title !== ""
                        width: parent.width
                        spacing: 8

                        CutieLabel {
                            Layout.fillWidth: true
                            Layout.leftMargin: 6
                            Layout.topMargin: 4
                            text: sectionBlock.modelData.title
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            opacity: 0.85
                            elide: Text.ElideRight
                        }

                        CutieLabel {
                            Layout.rightMargin: 6
                            Layout.topMargin: 4
                            text: sectionBlock.modelData.items.length === 1
                                ? qsTr("1 photo")
                                : qsTr("%1 photos").arg(sectionBlock.modelData.items.length)
                            font.pixelSize: 12
                            opacity: 0.6
                        }
                    }

                    Grid {
                        id: thumbGrid
                        width: parent.width
                        columns: galleryPage.gridColumns
                        readonly property real tileSize: width / columns

                        move: Transition {
                            NumberAnimation { properties: "x,y"; duration: 160; easing.type: Easing.OutCubic }
                        }

                        Repeater {
                            model: sectionBlock.modelData.items

                            delegate: Item {
                                id: tileRoot
                                required property var modelData
                                readonly property int photoIdx: modelData.modelIndex
                                readonly property bool isSelected: !!galleryPage.selectedMap[photoIdx]

                                width: thumbGrid.tileSize
                                height: thumbGrid.tileSize

                                Rectangle {
                                    id: card
                                    anchors.fill: parent
                                    anchors.margins: galleryPage.compactGrid ? 2 : 3
                                    radius: galleryPage.compactGrid ? 6 : 10
                                    clip: true
                                    color: Atmosphere.secondaryAlphaColor
                                    scale: tileMouse.pressed ? 0.94 : (tileRoot.isSelected ? 0.92 : 1.0)
                                    border.color: tileRoot.isSelected ? "#3a86ff" : "transparent"
                                    border.width: tileRoot.isSelected ? (galleryPage.compactGrid ? 2 : 3) : 0

                                    Behavior on scale {
                                        NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                                    }

                                    Image {
                                        id: thumbImg
                                        anchors.fill: parent
                                        source: tileRoot.modelData.fileUrl
                                        sourceSize: Qt.size(256, 256)
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        autoTransform: true
                                        cache: tileRoot.modelData.revision === 0
                                        opacity: status === Image.Ready ? 1.0 : 0.0

                                        Behavior on opacity {
                                            NumberAnimation { duration: 180 }
                                        }
                                    }

                                    // Favorite star badge
                                    Text {
                                        visible: !!tileRoot.modelData.isFavorite && !galleryPage.selectionMode
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.margins: galleryPage.compactGrid ? 3 : 6
                                        text: "★"
                                        font.pixelSize: galleryPage.compactGrid ? 11 : 14
                                        color: "#ffd166"
                                        style: Text.Outline
                                        styleColor: Qt.rgba(0, 0, 0, 0.7)
                                    }

                                    // Multi-select checkmark
                                    Rectangle {
                                        visible: galleryPage.selectionMode
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.margins: galleryPage.compactGrid ? 3 : 6
                                        width: galleryPage.compactGrid ? 16 : 22
                                        height: galleryPage.compactGrid ? 16 : 22
                                        radius: galleryPage.compactGrid ? 8 : 11
                                        color: tileRoot.isSelected ? "#3a86ff" : Qt.rgba(0, 0, 0, 0.5)
                                        border.color: "#ffffff"
                                        border.width: 1.5

                                        Text {
                                            anchors.centerIn: parent
                                            visible: tileRoot.isSelected
                                            text: "✓"
                                            font.pixelSize: galleryPage.compactGrid ? 10 : 12
                                            font.weight: Font.Bold
                                            color: "#ffffff"
                                        }
                                    }

                                    // Subtle folder tag in All view
                                    Rectangle {
                                        visible: photoModel.folderFilter === "all" && !galleryPage.selectionMode && !galleryPage.compactGrid
                                        anchors.left: parent.left
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 6
                                        height: 18
                                        width: folderBadgeText.implicitWidth + 10
                                        radius: 9
                                        color: Qt.rgba(0, 0, 0, 0.55)

                                        Text {
                                            id: folderBadgeText
                                            anchors.centerIn: parent
                                            text: tileRoot.modelData.folder === "Downloads" ? qsTr("DL") : qsTr("Pic")
                                            font.family: "Lato"
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                            color: "#ffffff"
                                        }
                                    }
                                }

                                MouseArea {
                                    id: tileMouse
                                    anchors.fill: parent
                                    enabled: !gridPinch.active
                                    onClicked: {
                                        if (galleryPage.selectionMode) {
                                            galleryPage.toggleSelect(tileRoot.photoIdx)
                                        } else {
                                            var pt = card.mapToItem(galleryPage, 0, 0)
                                            galleryPage.photoSelected(
                                                tileRoot.photoIdx,
                                                tileRoot.modelData.fileUrl,
                                                Qt.rect(pt.x, pt.y, card.width, card.height)
                                            )
                                        }
                                    }
                                    onPressAndHold: {
                                        galleryPage.selectionMode = true
                                        galleryPage.toggleSelect(tileRoot.photoIdx)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Empty state
            ColumnLayout {
                anchors.centerIn: parent
                visible: photoModel.count === 0
                spacing: 10
                width: Math.min(parent.width - 48, 300)

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: galleryPage.inTrashView ? "🗑" : "🖼"
                    font.pixelSize: 42
                    opacity: 0.7
                }

                CutieLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: galleryPage.inTrashView ? qsTr("Trash is empty") : qsTr("No images found")
                    font.pixelSize: 18
                    font.weight: Font.Bold
                }

                CutieLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    opacity: 0.75
                    font.pixelSize: 13
                    text: galleryPage.inTrashView
                        ? qsTr("Deleted photos appear here so you can restore them.")
                        : qsTr("Add photos to your Pictures or Downloads folder or adjust your filter.")
                }
            }
        }

        // Bottom multi-select batch action bar
        Rectangle {
            visible: galleryPage.selectionMode
            Layout.fillWidth: true
            Layout.preferredHeight: 62
            color: Atmosphere.primaryColor

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Atmosphere.secondaryAlphaColor
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 6

                // Normal view actions: Favorite, Album, Trash
                BatchActionBtn {
                    visible: !galleryPage.inTrashView
                    label: qsTr("Favorite")
                    glyph: "★"
                    onClicked: {
                        photoModel.setBatchFavorite(galleryPage.selectedIndicesList(), true)
                        galleryPage.toastRequested(qsTr("Added to Favorites"))
                    }
                }
                BatchActionBtn {
                    visible: !galleryPage.inTrashView
                    label: qsTr("Album")
                    glyph: "📁"
                    onClicked: galleryPage.albumDialogVisible = true
                }
                BatchActionBtn {
                    visible: galleryPage.inAlbumView
                    label: qsTr("Remove")
                    glyph: "−"
                    onClicked: {
                        photoModel.removeBatchFromAlbum(galleryPage.selectedIndicesList(), galleryPage.currentAlbumName)
                        galleryPage.clearSelection()
                        galleryPage.toastRequested(qsTr("Removed from album"))
                    }
                }
                BatchActionBtn {
                    visible: !galleryPage.inTrashView
                    label: qsTr("Trash")
                    glyph: "🗑"
                    destructive: true
                    onClicked: {
                        var n = photoModel.moveBatchToTrash(galleryPage.selectedIndicesList())
                        if (n > 0)
                            galleryPage.toastRequested(qsTr("Moved %1 to Trash").arg(n))
                    }
                }

                // Trash view actions: Restore, Delete Forever
                BatchActionBtn {
                    visible: galleryPage.inTrashView
                    label: qsTr("Restore")
                    glyph: "↩"
                    onClicked: {
                        var n = photoModel.restoreBatchFromTrash(galleryPage.selectedIndicesList())
                        if (n > 0)
                            galleryPage.toastRequested(qsTr("Restored %1 photo(s)").arg(n))
                    }
                }
                BatchActionBtn {
                    visible: galleryPage.inTrashView
                    label: qsTr("Delete")
                    glyph: "✕"
                    destructive: true
                    onClicked: galleryPage.pendingConfirmAction = "batchDelete"
                }

                BatchActionBtn {
                    label: qsTr("Cancel")
                    glyph: "✕"
                    onClicked: galleryPage.clearSelection()
                }
            }
        }
    }

    // Sort popup menu
    MouseArea {
        anchors.fill: parent
        visible: galleryPage.sortMenuOpen
        z: 19
        onClicked: galleryPage.sortMenuOpen = false
    }

    Rectangle {
        z: 20
        visible: galleryPage.sortMenuOpen
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 64
        anchors.rightMargin: 14
        width: 190
        height: sortCol.implicitHeight + 12
        radius: 12
        color: Atmosphere.primaryColor
        border.color: Atmosphere.secondaryAlphaColor
        border.width: 1

        ColumnLayout {
            id: sortCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 6
            spacing: 2

            SortMenuOption {
                label: qsTr("Sort by Date")
                active: photoModel.sortBy === "date"
                onClicked: { photoModel.sortBy = "date"; galleryPage.sortMenuOpen = false }
            }
            SortMenuOption {
                label: qsTr("Sort by Name")
                active: photoModel.sortBy === "name"
                onClicked: { photoModel.sortBy = "name"; galleryPage.sortMenuOpen = false }
            }
            SortMenuOption {
                label: qsTr("Sort by Size")
                active: photoModel.sortBy === "size"
                onClicked: { photoModel.sortBy = "size"; galleryPage.sortMenuOpen = false }
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Atmosphere.secondaryAlphaColor }
            SortMenuOption {
                label: photoModel.sortDescending ? qsTr("Order: Descending ↓") : qsTr("Order: Ascending ↑")
                active: false
                onClicked: { photoModel.sortDescending = !photoModel.sortDescending; galleryPage.sortMenuOpen = false }
            }
        }
    }

    // Create new album dialog
    Rectangle {
        anchors.fill: parent
        z: 30
        visible: galleryPage.newAlbumDialogVisible
        color: Qt.rgba(0, 0, 0, 0.65)
        MouseArea { anchors.fill: parent; onClicked: galleryPage.newAlbumDialogVisible = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 320)
            height: newAlbumCol.implicitHeight + 36
            radius: 16
            color: Atmosphere.primaryColor
            border.color: Atmosphere.secondaryAlphaColor
            border.width: 1
            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: newAlbumCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 12

                CutieLabel { text: qsTr("New Album"); font.pixelSize: 18; font.weight: Font.Bold }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    radius: 10
                    color: Atmosphere.secondaryAlphaColor

                    TextField {
                        id: newAlbumInput
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        placeholderText: qsTr("Album name")
                        color: Atmosphere.textColor
                        font.family: "Lato"
                        font.pixelSize: 14
                        background: null
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    CutieButton {
                        Layout.fillWidth: true
                        buttonText: qsTr("Cancel")
                        onClicked: { newAlbumInput.text = ""; galleryPage.newAlbumDialogVisible = false }
                    }
                    CutieButton {
                        Layout.fillWidth: true
                        color: "#3a86ff"
                        buttonText: qsTr("Create")
                        onClicked: {
                            if (photoModel.createAlbum(newAlbumInput.text)) {
                                galleryPage.toastRequested(qsTr("Album created"))
                                newAlbumInput.text = ""
                                galleryPage.newAlbumDialogVisible = false
                            }
                        }
                    }
                }
            }
        }
    }

    // Add selected photos to album dialog
    Rectangle {
        anchors.fill: parent
        z: 30
        visible: galleryPage.albumDialogVisible
        color: Qt.rgba(0, 0, 0, 0.65)
        MouseArea { anchors.fill: parent; onClicked: galleryPage.albumDialogVisible = false }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 320)
            height: Math.min(parent.height - 80, addAlbumCol.implicitHeight + 36)
            radius: 16
            color: Atmosphere.primaryColor
            border.color: Atmosphere.secondaryAlphaColor
            border.width: 1
            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: addAlbumCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 10

                CutieLabel { text: qsTr("Add to Album"); font.pixelSize: 18; font.weight: Font.Bold }

                CutieLabel {
                    visible: photoModel.albumNames.length === 0
                    text: qsTr("No albums yet. Create one first.")
                    font.pixelSize: 13
                    opacity: 0.75
                }

                Repeater {
                    model: photoModel.albumNames
                    delegate: CutieButton {
                        required property string modelData
                        Layout.fillWidth: true
                        buttonText: "📁 " + modelData
                        onClicked: {
                            photoModel.addBatchToAlbum(galleryPage.selectedIndicesList(), modelData)
                            galleryPage.albumDialogVisible = false
                            galleryPage.toastRequested(qsTr("Added to %1").arg(modelData))
                        }
                    }
                }

                CutieButton {
                    Layout.fillWidth: true
                    color: "#3a86ff"
                    buttonText: "+ " + qsTr("New Album")
                    onClicked: {
                        galleryPage.albumDialogVisible = false
                        galleryPage.newAlbumDialogVisible = true
                    }
                }

                CutieButton {
                    Layout.fillWidth: true
                    buttonText: qsTr("Close")
                    onClicked: galleryPage.albumDialogVisible = false
                }
            }
        }
    }

    // Destructive action confirmation dialog (Empty Trash, Permanent Batch Delete, Delete Album)
    Rectangle {
        anchors.fill: parent
        z: 35
        visible: galleryPage.pendingConfirmAction !== ""
        color: Qt.rgba(0, 0, 0, 0.65)
        MouseArea { anchors.fill: parent; onClicked: galleryPage.pendingConfirmAction = "" }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 40, 320)
            height: confirmCol.implicitHeight + 36
            radius: 16
            color: Atmosphere.primaryColor
            border.color: Atmosphere.secondaryAlphaColor
            border.width: 1
            MouseArea { anchors.fill: parent }

            ColumnLayout {
                id: confirmCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 14

                CutieLabel {
                    font.pixelSize: 18
                    font.weight: Font.Bold
                    text: galleryPage.pendingConfirmAction === "emptyTrash"
                        ? qsTr("Empty Trash?")
                        : (galleryPage.pendingConfirmAction === "deleteAlbum"
                            ? qsTr("Delete Album?")
                            : qsTr("Delete Forever?"))
                }

                CutieLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    opacity: 0.85
                    font.pixelSize: 14
                    text: galleryPage.pendingConfirmAction === "emptyTrash"
                        ? qsTr("Permanently delete %1 item(s) from Trash? This cannot be undone.").arg(photoModel.count)
                        : (galleryPage.pendingConfirmAction === "deleteAlbum"
                            ? qsTr("Delete album \"%1\"? Photos in it will remain in your library.").arg(galleryPage.currentAlbumName)
                            : qsTr("Permanently delete %1 selected photo(s)? This cannot be undone.").arg(galleryPage.selectedCount))
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    CutieButton {
                        Layout.fillWidth: true
                        buttonText: qsTr("Cancel")
                        onClicked: galleryPage.pendingConfirmAction = ""
                    }

                    CutieButton {
                        Layout.fillWidth: true
                        color: "#c0392b"
                        buttonText: qsTr("Delete")
                        onClicked: {
                            var act = galleryPage.pendingConfirmAction
                            galleryPage.pendingConfirmAction = ""
                            if (act === "emptyTrash") {
                                photoModel.emptyTrash()
                                galleryPage.toastRequested(qsTr("Trash emptied"))
                            } else if (act === "deleteAlbum") {
                                var name = galleryPage.currentAlbumName
                                if (photoModel.deleteAlbum(name))
                                    galleryPage.toastRequested(qsTr("Album deleted"))
                            } else if (act === "batchDelete") {
                                var n = photoModel.deleteBatchPermanently(galleryPage.selectedIndicesList())
                                if (n > 0)
                                    galleryPage.toastRequested(qsTr("Permanently deleted %1").arg(n))
                            }
                        }
                    }
                }
            }
        }
    }

    // Reusable small components
    component HeaderIconBtn: Rectangle {
        property string glyph: ""
        property bool active: false
        signal clicked()

        Layout.preferredWidth: 36
        Layout.preferredHeight: 36
        Layout.alignment: Qt.AlignBottom
        Layout.bottomMargin: 2
        radius: 18
        color: (btnMouse.pressed || active) ? Atmosphere.secondaryColor : Atmosphere.secondaryAlphaColor

        Text {
            anchors.centerIn: parent
            text: parent.glyph
            font.pixelSize: 15
            color: Atmosphere.textColor
        }
        MouseArea {
            id: btnMouse
            anchors.fill: parent
            onClicked: parent.clicked()
        }
    }

    component FilterChip: Rectangle {
        property string label: ""
        property int badge: -1
        property bool active: false
        signal clicked()

        height: 34
        width: chipRow.implicitWidth + 24
        radius: 17
        color: active ? Atmosphere.textColor : Atmosphere.secondaryAlphaColor

        Behavior on color { ColorAnimation { duration: 140 } }

        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: 6

            Text {
                text: parent.parent.label
                font.family: "Lato"
                font.pixelSize: 13
                font.weight: parent.parent.active ? Font.Bold : Font.Medium
                color: parent.parent.active ? Atmosphere.primaryColor : Atmosphere.textColor
            }
            Text {
                visible: parent.parent.badge >= 0
                text: parent.parent.badge
                font.family: "Lato"
                font.pixelSize: 12
                color: parent.parent.active ? Atmosphere.primaryColor : Atmosphere.textColor
                opacity: parent.parent.active ? 0.8 : 0.65
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: parent.clicked()
        }
    }

    component BatchActionBtn: Rectangle {
        property string label: ""
        property string glyph: ""
        property bool destructive: false
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 46
        radius: 10
        color: bMouse.pressed ? Atmosphere.secondaryAlphaColor : "transparent"

        Column {
            anchors.centerIn: parent
            spacing: 2
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: parent.parent.glyph
                font.pixelSize: 16
                color: parent.parent.destructive ? "#ff6b6b" : Atmosphere.textColor
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: parent.parent.label
                font.family: "Lato"
                font.pixelSize: 11
                color: parent.parent.destructive ? "#ff6b6b" : Atmosphere.textColor
            }
        }

        MouseArea {
            id: bMouse
            anchors.fill: parent
            onClicked: parent.clicked()
        }
    }

    component SortMenuOption: Rectangle {
        property string label: ""
        property bool active: false
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 40
        radius: 8
        color: (sMouse.pressed || active) ? Atmosphere.secondaryAlphaColor : "transparent"

        CutieLabel {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 12
            text: (parent.active ? "✓ " : "") + parent.label
            font.pixelSize: 14
            font.weight: parent.active ? Font.Bold : Font.Normal
        }

        MouseArea {
            id: sMouse
            anchors.fill: parent
            onClicked: parent.clicked()
        }
    }
}
