import Cutie
import QtQuick

CutieWindow {
    id: mainWindow
    width: 400
    height: 800
    visible: true
    title: qsTr("Photos")
    allowSplitLayout: false

    initialPage: GalleryPage {
        id: galleryPage
        width: mainWindow.width
        height: mainWindow.height
        enabled: !viewerPage.visible && !editorPage.visible

        onPhotoSelected: function(index, fileUrl, originRect) {
            viewerPage.openAt(index, fileUrl, originRect)
        }

        onToastRequested: function(msg) {
            mainWindow.toastHandler.show(msg, 1800)
        }
    }

    PhotoViewerPage {
        id: viewerPage
        anchors.fill: parent
        z: 10
        enabled: !editorPage.visible

        onEditRequested: function(filePath, photoIndex) {
            if (!editorPage.openForFile(filePath)) {
                mainWindow.toastHandler.show(qsTr("Could not open image for editing"), 2000)
            }
        }

        onToastRequested: function(msg) {
            mainWindow.toastHandler.show(msg, 1800)
        }
    }

    PhotoEditorPage {
        id: editorPage
        anchors.fill: parent
        z: 20

        onSaved: function(savedPath, isCopy) {
            viewerPage.jumpToPath(savedPath)
            mainWindow.toastHandler.show(
                isCopy ? qsTr("Saved edited copy") : qsTr("Photo saved"),
                2000
            )
        }

        onSaveFailed: function(msg) {
            mainWindow.toastHandler.show(msg, 2200)
        }
    }
}
