import QtQuick
import QtQuick.Controls.Material
import QtWebView
import skywalker

SkyPage {
    property Skywalker skywalker: root.getSkywalker()
    required property strongref tileRef
    property webtileview tileView
    property string tileId
    readonly property bool noSideBar: true
    readonly property int closeTransition: StackView.Immediate

    signal closed

    id: page
    width: parent.width
    height: parent.height
    background: Rectangle { color: guiSettings.fullScreenColor }

    Row {
        id: pageHeader
        anchors.left: parent.left
        anchors.leftMargin: guiSettings.leftMargin
        anchors.right: parent.right
        anchors.rightMargin: guiSettings.rightMargin
        anchors.top: parent.top
        anchors.topMargin: guiSettings.headerMargin

        SvgButton {
            id: backButton
            iconColor: "white"
            Material.background: guiSettings.fullScreenColor
            svg: SvgOutline.arrowBack
            accessibleName: qsTr("go back")
            onClicked: page.closed()
        }

        AccessibleText {
            anchors.verticalCenter: backButton.verticalCenter
            font.bold: true
            font.pointSize: guiSettings.scaledFont(10/8)
            color: "white"
            text: tileView.name
        }
    }

    WebView {
        readonly property size viewSize: getViewSize()

        id: webView
        anchors.top: pageHeader.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: viewSize.width
        height: viewSize.height
        visible: !tileView.isNull()
    }

    Flickable {
        anchors.left: parent.left
        anchors.leftMargin: guiSettings.leftMargin
        anchors.right: parent.right
        anchors.rightMargin: guiSettings.rightMargin
        anchors.top: webView.bottom
        anchors.topMargin: 10
        anchors.bottom: parent.bottom
        anchors.bottomMargin: guiSettings.footerMargin
        clip: true
        contentHeight: descriptionText.height
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { id: altScrollBar }

        onHeightChanged: setScrollBarPolicy()
        onContentHeightChanged: setScrollBarPolicy()

        function setScrollBarPolicy() {
            altScrollBar.policy = contentHeight > height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            altScrollBar.contentItem.color = "#1d3030"
        }

        AccessibleText {
            id: descriptionText
            width: parent.width
            wrapMode: Text.Wrap
            color: "white"
            text: tileView.description
        }
    }

    WebTileServer {
        id: tileServer
        skywalker: page.skywalker

        onAddTileOk: (tileRef, tileId) => {
            if (tileRef.uri === page.tileRef.uri && tileRef.cid === page.tileRef.cid) {
                page.tileView = getWebTileView(tileId)
                page.tileId = tileId
                webView.url = hostUrl(tileId)
            }
        }

        onAddTileFailed: (tileRef, error) => {
            if (tileRef.uri === page.tileRef.uri && tileRef.cid === page.tileRef.cid) {
                skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
                page.closed()
            }
        }
    }

    function getViewSize() {
        if (tileView.isNull())
            return Qt.size(0, 0)

        let w = tileView.sizing.width
        let h = tileView.sizing.height

        if (w <= 0 || h <= 0)
            return Qt.size(parent.width, parent.height)

        const ratio = h / w

        if (parent.width <= parent.height) {
            w = Math.min(w, parent.width)
            h = w * ratio
        } else {
            h = Math.min(h, parent.height)
            w = h / ratio
        }

        return Qt.size(w, h)
    }

    function setSystemBarsColor() {
        displayUtils.setNavigationBarColorAndMode("transparent", false)
        displayUtils.setStatusBarTransparentAndMode(true, guiSettings.fullScreenColor, false)
    }

    function resetSystemBarsColor() {
        displayUtils.setNavigationBarColor(guiSettings.backgroundColor)
        displayUtils.setStatusBarTransparent(false, guiSettings.headerColor)
    }

    Component.onDestruction: {
        resetSystemBarsColor()
        displayUtils.showSystemBars()
    }

    Component.onCompleted: {
        setSystemBarsColor()

        if (tileServer.start())
            tileServer.addTile(tileRef)
        else
            skywalker.showStatusMessage(qsTr("Could not start web tile server"), QEnums.STATUS_LEVEL_ERROR)
    }
}
