import QtQuick
import QtQuick.VectorImage
import sky_web_tiles
import skywalker

Rectangle {
    property string userDid
    property Skywalker skywalker: root.getSkywalker(userDid)
    required property int index
    required property webtilemanifest webTileManifest
    required property bool endOfList
    property basicprofile webTileOwner

    signal searchCategory(string category)

    id: view
    height: tileColumn.y + tileColumn.height
    color: guiSettings.backgroundColor

    Column {
        id: tileColumn
        x: 10
        y: index > 0 ? 0 : 10
        width: parent.width - 20
        spacing: 3

        RoundCornerMask {
            readonly property real aspectRatio: 630.0 / 1200.0
            width: calcWidth()
            height: aspectRatio * width

            ThumbImageFixedSizeView {
                anchors.fill: parent
                dynamicCanvasColor: false
                fillMode: Image.PreserveAspectCrop
                image: imageUtils.createImageView(webTileManifest.thumb, "")
                visible: webTileManifest.thumb

                VectorImage {
                    anchors.centerIn: parent
                    height: parent.height / 3
                    width: height
                    fillMode: Image.PreserveAspectFit
                    preferredRendererType: VectorImage.CurveRenderer
                    source: "/images/play_circle_semi_transparent.svg"
                }
            }

            function calcWidth() {
                if (!webTileManifest.thumb)
                    return 0

                let w = tileColumn.width
                const h = aspectRatio * w

                if (h > guiSettings.maxImageHeight)
                    w *= (guiSettings.maxImageHeight / h)

                return w
            }
        }

        AccessibleText {
            width: parent.width
            leftPadding: 5
            rightPadding: 5
            text: webTileManifest.tile.name
            font.bold: true
        }

        AccessibleText {
            width: parent.width
            leftPadding: 5
            rightPadding: 5
            text: webTileManifest.tile.description
            wrapMode: Text.Wrap
            maximumLineCount: 3
        }

        Loader {
            width: parent.width
            active: webTileManifest.tile.categories.length > 0

            sourceComponent: StringLabelFlow {
                leftPadding: 5
                rightPadding: 5
                labels: webTileManifest.tile.categories
                maxLabels: 10

                onClicked: (category) => view.searchCategory(category)
            }
        }

        WebTileOwnerRow {
            width: parent.width
            userDid: view.userDid
            owner: webTileOwner

            onCopyLink: skywalker.getShareUtils().copyWebTileLinkToClipboard(webTileManifest.uri)
            onShare: skywalker.getShareUtils().shareWebTileUri(webTileManifest.uri)
            onOpenInBrowser: {
                const lu = root.getLinkUtils(userDid)
                const link = lu.toHttpsLink(webTileManifest.uri)
                lu.openInBrowser(link, true)
            }
        }

        Rectangle {
            width: parent.width
            height: 1
            color: guiSettings.separatorColor
        }

        Rectangle {
            width: parent.width
            height: 10
            color: "transparent"
        }

        AccessibleText {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            bottomPadding: 50
            text: qsTr("End of list")
            font.italic: true
            visible: endOfList
        }
    }

    SkyMouseArea {
        anchors.fill: parent
        z: -1
        onClicked: root.viewFullWebTile(webTileManifest.uri)
    }

    ImageUtils {
        id: imageUtils
    }

    ProfileUtils {
        id: profileUtils
        skywalker: view.skywalker
        onBasicProfileOk: (profile) => webTileOwner = profile
    }

    Component.onCompleted: {
        const owner = webTileManifest.owner

        if (owner.isNull()) {
            profileUtils.getBasicProfile(webTileManifest.ownerDid)
        } else {
            console.debug("Tile author available:", owner.handle)
            webTileOwner = profileUtils.makeBasicProfile(owner.did, owner.handle, owner.displayName, owner.avatar)
        }
    }
}
