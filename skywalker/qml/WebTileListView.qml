import QtQuick
import QtQuick.Controls
import skywebtiles.lib
import skywalker

SkyListView {
    required property string userDid
    property Skywalker skywalker: root.getSkywalker(userDid)
    required property int webTileType // WebTileEnums::WebTileType
    property int modelId: -1
    readonly property string sideBarTitle: qsTr("Installed minis")
    readonly property SvgImage sideBarSvg: SvgOutline.webTiles

    signal closed

    id: view
    spacing: 0
    model: webTileUtils.getWebTileListModel(modelId)
    clip: true

    header: SimpleHeader {
        text: sideBarTitle
        userDid: userDid
        onBack: view.closed()
    }
    headerPositioning: ListView.OverlayHeader

    delegate: WebTileViewDelegate {
        width: view.width
    }

    FlickableRefresher {
        inProgress: Boolean(view.model?.getFeedInProgress)
        topOvershootFun: () => refresh()
        bottomOvershootFun: () => webTileUtils.getWebTileListNextPage(modelId)
        topText: qsTr("Refresh minis")
    }

    EmptyListIndication {
        y: parent.headerItem ? parent.headerItem.height : 0
        svg: SvgOutline.webTilesOff
        text: qsTr("No minis")
        list: view
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: Boolean(view.model?.getFeedInProgress)
    }

    WebTileUtils {
        id: webTileUtils
        userDid: view.userDid
        bskyClient: skywalker.getBskyClientHolder()

        onFailure: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
    }

    function refresh() {
        webTileUtils.getWebTileList(modelId)
    }

    Component.onCompleted: {
        modelId = webTileUtils.createWebTileListModel(webTileType, userDid)
        refresh()
    }
}
