import QtQuick
import skywalker

Row {
    required property string userDid
    required property basicprofile owner

    signal copyLink
    signal share
    signal openInBrowser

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
                active = true
            }

            onStatusChanged: {
                if (status == Loader.Ready)
                    item.open() // qmllint disable missing-property
            }

            sourceComponent: SkyMenu {
                id: moreMenu
                onClosed: parent.active = false

                SkyMenuButton {
                    text: qsTr("Copy mini link")
                    svg: SvgOutline.link
                    popup: moreMenu
                    onClicked: copyLink()
                }
                SkyMenuButton {
                    text: qsTr("Share")
                    svg: SvgOutline.share
                    popup: moreMenu
                    onClicked: share()
                }
                SkyMenuButton {
                    text: qsTr("Open in browser")
                    svg: SvgOutline.www
                    popup: moreMenu
                    onClicked: openInBrowser()
                }
            }
        }
    }
    Item {
        width: 5
        height: ownerItem.height + 5
    }
}
