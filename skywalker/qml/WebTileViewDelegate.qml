import QtQuick
import QtQuick.VectorImage
import sky_web_tiles
import skywalker

Rectangle {
    property string userDid
    property Skywalker skywalker: root.getSkywalker(userDid)
    required property webtilerootview webTileRoot
    required property bool endOfList
    property basicprofile webTileOwner

    id: view
    height: tileColumn.height
    color: guiSettings.backgroundColor

    Column {
        id: tileColumn
        x: 10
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
                image: imageUtils.createImageView(webTileRoot.thumb, "")
                visible: webTileRoot.thumb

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
                if (!webTileRoot.thumb)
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
            text: webTileRoot.tile.name
            font.bold: true
        }

        AccessibleText {
            width: parent.width
            leftPadding: 5
            rightPadding: 5
            text: webTileRoot.tile.description
            wrapMode: Text.Wrap
            maximumLineCount: 3
        }

        WebTileOwnerRow {
            width: parent.width
            userDid: view.userDid
            owner: webTileOwner

            onCopyLink: skywalker.getShareUtils().copyWebTileLinkToClipboard(webTileRoot.uri)
            onShare: skywalker.getShareUtils().shareWebTileUri(webTileRoot.uri)
            onOpenInBrowser: {
                const lu = root.getLinkUtils(userDid)
                const link = lu.toHttpsLink(webTileRoot.uri)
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
        onClicked: root.viewFullWebTile(webTileRoot.uri)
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
        profileUtils.getBasicProfile(webTileRoot.ownerDid)
    }
}
