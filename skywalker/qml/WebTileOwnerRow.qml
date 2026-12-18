import QtQuick
import sky_web_tiles
import skywalker

Row {
    required property string userDid
    required property basicprofile owner
    required property string tileUri
    property string tileCid
    property Skywalker skywalker: root.getSkywalker()

    id: row

    Item {
        width: 5
        height: ownerItem.height + 5
    }
    PostHeaderWithAvatar {
        id: ownerItem
        width: parent.width - 34 - 15
        userDid: row.userDid
        author: owner
    }
    Item {
        width: 5
        height: ownerItem.height + 5
    }
    Image {
        width: 34
        height: 34
        source: "/images/webtiles-logo.png"

        SkyMouseArea {
            anchors.fill: parent
            onClicked: moreMenuLoader.open()
        }

        Loader {
            id: moreMenuLoader
            active: false

            function open() {
                webTileUtilsLoader.active = true
                active = true
            }

            onStatusChanged: {
                if (status == Loader.Ready)
                    item.open() // qmllint disable missing-property
            }

            sourceComponent: SkyMenu {
                property bool installed: webTileUtilsLoader.item?.isWebTileInstalled(tileUri)
                property bool installingEnabled: webTileUtilsLoader.item?.installedWebTilesLoaded

                id: moreMenu
                onClosed: parent.active = false

                SkyMenuButton {
                    text: installed ? qsTr("Uninstall") : qsTr("Install")
                    svg: installed ? SvgOutline.webTilesOff : SvgOutline.webTiles
                    popup: moreMenu
                    enabled: installingEnabled
                    onClicked: {
                        if (installed)
                            webTileUtilsLoader.item.uninstallWebTile(tileUri)
                        else
                            webTileUtilsLoader.item.installWebTile(tileUri, tileCid)
                    }
                }
                SkyMenuButton {
                    text: qsTr("Copy mini link")
                    svg: SvgOutline.link
                    popup: moreMenu
                    onClicked: skywalker.getShareUtils().copyWebTileLinkToClipboard(webTileManifest.uri)
                }
                SkyMenuButton {
                    text: qsTr("Share")
                    svg: SvgOutline.share
                    popup: moreMenu
                    onClicked: skywalker.getShareUtils().shareWebTileUri(webTileManifest.uri)
                }
                SkyMenuButton {
                    text: qsTr("Open in browser")
                    svg: SvgOutline.www
                    popup: moreMenu
                    onClicked: {
                        const lu = root.getLinkUtils(userDid)
                        const link = lu.toHttpsLink(webTileManifest.uri)
                        lu.openInBrowser(link, true)
                    }
                }
            }
        }
    }
    Item {
        width: 5
        height: ownerItem.height + 5
    }
    Loader {
        id: webTileUtilsLoader
        active: false

        sourceComponent: WebTileUtils {
            id: webTileUtils
            // NOTE: row.userDid may be empty
            userDid: skywalker.getUserDid()
            bskyClient: skywalker.getBskyClientHolder()

            onInstalledWebTilesLoadedChanged: {
                if (moreMenuLoader.item) {
                    moreMenuLoader.item.installed = isWebTileInstalled(tileUri)
                }
            }

            onWebTileInstalled: (tileUri) => {
                if (tileUri === row.tileUri) {
                    if (moreMenuLoader.item)
                        moreMenuLoader.item.installed = true

                    skywalker.showStatusMessage(qsTr("Mini installed"), QEnums.STATUS_LEVEL_INFO)
                }
            }

            onWebTileUninstalled: (tileUri) => {
                if (tileUri === row.tileUri) {
                    if (moreMenuLoader.item)
                        moreMenuLoader.item.installed = false

                    skywalker.showStatusMessage(qsTr("Mini uninstalled"), QEnums.STATUS_LEVEL_INFO)
                }
            }

            onFailure: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

            Component.onCompleted: {
                loadInstalledWebTiles()
            }
        }
    }
}
