import QtQuick
import QtQuick.Controls
import sky_web_tiles
import skywalker

SkyListView {
    required property string userDid
    required property WebTileUtils webTileUtils
    property Skywalker skywalker: root.getSkywalker(userDid)
    property int modelId: -1

    signal searchCategory(string category)

    id: view
    spacing: 0
    model: webTileUtils.getWebTileListModel(modelId)
    preloadNextPageFunc: () => webTileUtils.getWebTileListNextPage(modelId)
    clip: true

    delegate: WebTileViewDelegate {
        width: view.width
        id: tileView

        onSearchCategory: (category) => view.searchCategory(category)
    }

    FlickableRefresher {
        inProgress: Boolean(view.model?.getFeedInProgress)
        topOvershootFun: () => refresh()
        bottomOvershootFun: () => webTileUtils.getWebTileListNextPage(modelId)
        topText: qsTr("Refresh minis")
    }

    EmptyListIndication {
        y: parent.headerItem ? parent.headerItem.height + 50 : 50
        svg: SvgOutline.webTilesOff
        text: qsTr("No minis")
        list: view
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: Boolean(view.model?.getFeedInProgress)
    }

    function refresh() {
        if (modelId >= 0)
            webTileUtils.getWebTileList(modelId)
    }

    Component.onDestruction: {
        if (modelId >= 0)
            webTileUtils.removeWebTileListModel(modelId)
    }
}
