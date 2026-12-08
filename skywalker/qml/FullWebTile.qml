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
    readonly property bool portrait: width < height
    readonly property int reservedWidth: portrait ? 0 : pageHeader.width
    readonly property int usableWidth: width - reservedWidth - guiSettings.horizontalMargin
    readonly property int reservedHeight: (portrait ? pageHeader.height : 0) + ((tileView.description && portrait) ? guiSettings.appFontHeight * 3 + 10 : 0)
    readonly property int usableHeight: height - reservedHeight - guiSettings.verticalMargin

    signal closed

    id: page
    width: parent.width
    height: parent.height
    background: Rectangle { color: guiSettings.fullScreenColor }

    Row {
        id: pageHeader
        x: guiSettings.leftMargin
        width: portrait ? (parent.width - guiSettings.horizontalMargin) : Math.min((parent.width - guiSettings.horizontalMargin) / 3, 300)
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
            width: parent.width - backButton.width
            font.bold: true
            font.pointSize: guiSettings.scaledFont(10/8)
            color: "white"
            text: tileView.name
        }
    }

    WebView {
        property bool show: false
        readonly property size viewSize: getViewSize()

        id: webView
        x: portrait ? (parent.width - width) / 2 : pageHeader.x + pageHeader.width
        y: portrait ? pageHeader.y + pageHeader.height : guiSettings.headerMargin
        width: viewSize.width
        height: viewSize.height
        visible: show

        onLoadingChanged: (req) => {
            if (req.url !== tileServer.hostUrl(page.tileId)) {
                const expectedUrl = tileServer.hostUrl(page.tileId)
                console.warn("Unexpected url:", req.url, "expected:", expectedUrl)
                skywalker.showStatusMessage(`Unexpected url: ${req.url}`, QEnums.STATUS_LEVEL_ERROR)
                page.closed()
                return
            }

            if (!loading)
                show = true
        }
    }

    BusyIndicator {
        anchors.centerIn: webView
        running: webView.loading
    }

    Flickable {
        id: altFlick
        x: guiSettings.leftMargin
        y: portrait ? webView.y + webView.height + 10 : pageHeader.y + pageHeader.height + 10
        width: pageHeader.width
        height: portrait ? usableHeight + reservedHeight - webView.height - 10 : usableHeight - pageHeader.height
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
            altScrollBar.width = 4
        }

        // Option to expand by clicking removed as it was very annoying when playing a game.
        // You misclick and the text got expanded.
        AccessibleText {
            id: descriptionText
            width: parent.width
            leftPadding: 10
            rightPadding: 10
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
        console.debug("Tile size start:", Qt.size(w, h), "Usable size:", Qt.size(usableWidth, usableHeight), "portrait:", portrait)

        if (w <= 0 || h <= 0) {
            return Qt.size(usableWidth, usableHeight)
        }

        const ratio = h / w
        const maxWidth = tileView.sizing.maxWidth > 0 ? tileView.sizing.maxWidth : usableWidth
        const maxHeight = tileView.sizing.maxHeight > 0 ? tileView.sizing.maxHeight : usableHeight

        if (usableWidth <= usableHeight) {
            w = Math.min(maxWidth, usableWidth)
            h = Math.ceil(w * ratio)
        } else {
            h = Math.min(maxHeight, usableHeight)
            w = Math.ceil(h / ratio)
        }

        if (h > usableHeight) {
            const hfactor = usableHeight / h
            h = usableHeight
            w = w * hfactor
        }

        if (w > usableWidth) {
            const wfactor = usableWidth / w
            w = usableWidth
            h = h * wfactor
        }

        console.debug("Tile size end:", Qt.size(w, h), "Usable size:", Qt.size(usableWidth, usableHeight), "portrait:", portrait)
        return Qt.size(w, h)
    }

    // Catch the Android back button to propery close
    function cancel() {
        closed()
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

        if (tileServer.start()) {
            tileServer.addTile(tileRef)
        } else {
            skywalker.showStatusMessage(qsTr("Could not start web tile server"), QEnums.STATUS_LEVEL_ERROR)
            page.closed()
        }
    }
}
