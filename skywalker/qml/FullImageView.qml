import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import skywalker

SkyPage {
    readonly property int closeTransition: StackView.Immediate
    required property var images // list<imageview>: var to allow regular javascript arrays
    required property int imageIndex
    property var previewImage
    property bool showControls: true
    readonly property bool noSideBar: true

    signal closed(int visibleImageIndex)
    signal saveImage(string sourceUrl)
    signal shareImage(string sourceUrl)

    id: page
    width: parent.width
    height: parent.height
    background: Rectangle { color: guiSettings.fullScreenColor }

    onShowControlsChanged: {
        if (showControls)
            displayUtils.showSystemBars()
        else
            displayUtils.hideSystemBars()
    }

    Loader {
        id: previewLoader
        active: Boolean(previewImage) && view.currentIndex === imageIndex

        // Do not disable cache or set sourceSize. That will cause a flicker
        // between AnimateToFullImage and this view.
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

    SwipeView {
        property bool zooming: currentItem ? currentItem.zooming : false // qmllint disable missing-property

        id: view
        anchors.fill: parent
        currentIndex: imageIndex
        interactive: !zooming

        Repeater {
            model: images.length

            Rectangle {
                required property int index
                property bool isCurrentItem: SwipeView.isCurrentItem
                property bool zooming: img.zooming

                id: imgRect
                color: guiSettings.fullScreenColor

                SkyMouseArea {
                    width: parent.width
                    height: parent.height
                    onClicked: showControls = !showControls
                    onDoubleClicked: (mouse) => {
                        showControls = !showControls
                        img.toggleFullScale(mouse.x, mouse.y)
                    }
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
                    height: minimized ? minHeight : maxHeight
                    clip: true
                    contentWidth: width
                    contentHeight: altText.contentHeight
                    flickableDirection: Flickable.VerticalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { id: altScrollBar }

                    onHeightChanged: setScrollBarPolicy()
                    onContentHeightChanged: setScrollBarPolicy()

                    function setScrollBarPolicy() {
                        altScrollBar.policy = contentHeight > height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                        altScrollBar.contentItem.color = "#1d3030"
                        altScrollBar.width = 4
                    }

                    ImageAltText {
                        id: altText
                        alt: images[index].alt
                        isHtml: images[index].hasHtmlAlt()
                        visible: alt
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: altFlick.minimized = !altFlick.minimized
                    }
                }
                ImageWithZoom {
                    property int altHeight: altText.visible ? altFlick.height + altText.bottomMargin : 0

                    id: img
                    y: (parent.height - altHeight - height) / 2
                    width: parent.width
                    height: parent.height - altHeight
                    fillMode: Image.PreserveAspectFit
                    source: images[index].fullSizeUrl
                    reloadIconColor: "white"

                    onStatusChanged: {
                        if (status == Image.Ready && isCurrentItem)
                            previewLoader.active = false
                    }
                }
            }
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
        visible: showControls
        onClicked: page.closed(view.currentIndex)
    }

    PageIndicator {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: backButton.verticalCenter
        Material.foreground: "white"
        currentIndex: view.currentIndex
        count: view.count
        visible: view.count > 1 && showControls
    }

    SvgButton {
        anchors.right: parent.right
        anchors.rightMargin: guiSettings.rightMargin
        y: guiSettings.headerMargin
        iconColor: "white"
        Material.background: guiSettings.fullScreenColor
        opacity: 0.7
        svg: SvgOutline.moreVert
        accessibleName: qsTr("more options")
        visible: showControls
        onClicked: moreMenu.open()

        SkyMenu {
            id: moreMenu

            SkyMenuButton {
                text: qsTr("Save picture")
                svg: SvgOutline.save
                popup: moreMenu
                onClicked: page.saveImage(images[view.currentIndex].fullSizeUrl)
            }

            SkyMenuButton {
                text: qsTr("Share picture")
                svg: SvgOutline.share
                popup: moreMenu
                onClicked: page.shareImage(images[view.currentIndex].fullSizeUrl)
            }

            TranslateMenuButton {
                popup: moreMenu
                enabled: images[view.currentIndex].alt
                onClicked: root.translateText(images[view.currentIndex].alt)
            }

            SkyMenuButton {
                text: qsTr("Copy ALT text")
                svg: SvgOutline.copy
                popup: moreMenu
                enabled: images[view.currentIndex].alt
                onClicked: root.getSkywalker().getShareUtils().copyToClipboard(images[view.currentIndex].alt)
            }
        }
    }

    function getAltHeight() {
        return img.altHeight
    }

    function setSystemBarsColor() {
        displayUtils.setNavigationBarColorAndMode("transparent", false)
        displayUtils.setStatusBarTransparentAndMode(true, guiSettings.fullScreenColor, false)
    }

    function resetSystemBarsColor() {
        displayUtils.setNavigationBarColor(guiSettings.backgroundColor)
        displayUtils.setStatusBarTransparent(false, guiSettings.headerColor)
    }

    function cancel() {
        closed(view.currentIndex)
    }

    Component.onDestruction: {
        resetSystemBarsColor()
        displayUtils.showSystemBars()
    }

    Component.onCompleted: {
        setSystemBarsColor()
    }
}
