import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import skywalker

SkyPage {
    property Skywalker skywalker: root.getSkywalker()
    readonly property var userSettings: skywalker ? skywalker.getUserSettings() : null
    required property var videoView // videoview
    property var previewImage
    readonly property bool noSideBar: true

    signal closed

    id: page
    width: parent.width
    height: parent.height
    background: Rectangle { color: guiSettings.fullScreenColor }

    onCover: view.pause()

    Loader {
        id: previewLoader
        active: Boolean(previewImage)

        sourceComponent: Image {
            parent: Overlay.overlay
            x: previewImage.relX
            y: previewImage.relY
            width: previewImage.width
            height: previewImage.height
            fillMode: previewImage.fillMode
            source: previewImage.source
        }
    }

    VideoView {
        property basicprofile nullProfile

        id: view
        y: (parent.height - height) / 2
        width: parent.width
        height: parent.height
        maxHeight: parent.height
        videoView: page.videoView
        contentVisibility: QEnums.CONTENT_VISIBILITY_SHOW
        contentWarning: ""
        contentLabeler: nullProfile
        controlColor: "white"
        disabledColor: "darkslategrey"
        backgroundColor: guiSettings.fullScreenColor
        isFullViewMode: true

        onThumbImageLoaded: previewLoader.active = false

        onShowPlayControlsChanged: {
            if (showPlayControls)
                displayUtils.showSystemBars()
            else
                displayUtils.hideSystemBars()
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.leftMargin: guiSettings.leftMargin
        anchors.right: parent.right
        anchors.rightMargin: guiSettings.rightMargin
        anchors.top: altFlick.top
        anchors.bottom: parent.bottom
        color: "black"
        opacity: 0.7
        visible: altFlick.visible
    }

    Flickable {
        readonly property int minHeight: Math.min(contentHeight, altText.maxHeight)
        readonly property int maxHeight: Math.min(contentHeight, page.height - guiSettings.headerMargin - altText.bottomMargin - backButton.height)
        property bool minimized: true

        id: altFlick
        anchors.left: parent.left
        anchors.leftMargin: altText.leftMargin
        anchors.right: parent.right
        anchors.rightMargin: altText.rightMargin
        anchors.bottom: parent.bottom
        anchors.bottomMargin: altText.bottomMargin
        width: parent.width
        height: minimized ? minHeight : maxHeight
        clip: true
        contentWidth: parent.width
        contentHeight: altText.contentHeight
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { id: altScrollBar }
        visible: (!view.videoPlayingOrPaused || view.isGif) && Boolean(videoView.alt)

        onHeightChanged: setScrollBarPolicy()
        onContentHeightChanged: setScrollBarPolicy()

        function setScrollBarPolicy() {
            altScrollBar.policy = contentHeight > height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            altScrollBar.contentItem.color = "#1d3030"
            altScrollBar.width = 4
        }

        ImageAltText {
            id: altText
            alt: videoView.alt
            isHtml: videoView.hasHtmlAlt()
        }

        MouseArea {
            anchors.fill: parent
            onClicked: altFlick.minimized = !altFlick.minimized
        }
    }

    SvgButton {
        id: backButton
        x: guiSettings.leftMargin
        y: guiSettings.headerMargin
        iconColor: "white"
        Material.background: guiSettings.fullScreenColor
        opacity: 0.7
        svg: SvgOutline.arrowBack
        accessibleName: qsTr("go back")
        visible: !view.isPlaying || view.isGif
        onClicked: page.closed()
    }

    SvgButton {
        y: guiSettings.headerMargin
        anchors.right: parent.right
        anchors.rightMargin: guiSettings.rightMargin
        iconColor: "white"
        Material.background: guiSettings.fullScreenColor
        opacity: 0.7
        svg: SvgOutline.moreVert
        accessibleName: qsTr("more options")
        visible: !view.isPlaying || view.isGif
        onClicked: moreMenu.open()

        SkyMenu {
            id: moreMenu

            SkyMenuButton {
                text: qsTr("Save video")
                svg: SvgOutline.save
                popup: moreMenu
                visible: !gifUtils.isGifLink(videoView.playlistUrl)
                onClicked: root.saveVideo(view.videoSource, videoView.playlistUrl)
            }

            TranslateMenuButton {
                popup: moreMenu
                enabled: Boolean(videoView.alt)
                onClicked: root.translateText(videoView.alt)
            }

            SkyMenuButton {
                text: qsTr("Copy ALT text")
                svg: SvgOutline.copy
                popup: moreMenu
                enabled: Boolean(videoView.alt)
                onClicked: root.getSkywalker().getShareUtils().copyToClipboard(videoView.alt)
            }
        }
    }

    GuiSettings {
        id: guiSettings
        isLightMode: false
        backgroundColor: guiSettings.fullScreenColor
        textColor: "white"
    }

    GifUtils {
        id: gifUtils
    }

    function setSystemBarsColor() {
        displayUtils.setNavigationBarColorAndMode("transparent", false)
        displayUtils.setStatusBarTransparentAndMode(true, guiSettings.fullScreenColor, false)
    }

    function resetSystemBarsColor() {
        // As GuiSettings are temporarily set to dark on this page, we determine
        // the normal background color here instead of taking it from guiSettings
        const backgroundColor = userSettings ? userSettings.backgroundColor : Material.background
        displayUtils.setNavigationBarColor(backgroundColor)
        displayUtils.setStatusBarTransparent(false, backgroundColor)
    }

    function cancel() {
        closed()
    }

    Component.onDestruction: {
        resetSystemBarsColor()
        displayUtils.showSystemBars()
    }

    Component.onCompleted: {
        setSystemBarsColor()
    }
}
