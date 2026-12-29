import QtQuick
import QtQuick.Controls
import skywalker

SkyListView {
    property string userDid
    property Skywalker skywalker: root.getSkywalker(userDid)
    required property int modelId
    readonly property string sideBarTitle: model.feedName
    readonly property SvgImage sideBarSvg: SvgFilled.edit

    signal closed

    id: postFeedView
    cacheBuffer: Screen.height * 3
    model: skywalker.getPostFeedModel(modelId)
    boundsBehavior: Flickable.StopAtBounds

    Accessible.name: sideBarTitle

    header: PostFeedHeader {
        userDid: postFeedView.userDid
        feedName: sideBarTitle
        defaultSvg: sideBarSvg

        visible: !root.showSideBar

        onClosed: postFeedView.closed()
    }
    headerPositioning: ListView.OverlayHeader

    delegate: PostFeedViewDelegate {
        required property bool postIsLanguageEdited

        width: postFeedView.width
        extraHeaderHeight: versionHeader.height
        showEditedIndication: false
        showLanguageLabels: model.hasPostWithEditedLanguage()

        Column {
            id: versionHeader
            width: parent.width
            leftPadding: 10
            rightPadding: 10

            AccessibleText {
                width: parent.width
                topPadding: 10
                font.bold: true
                text: index < count - 1 ? qsTr("Edited post") : qsTr("Original post")
            }
            AccessibleText {
                readonly property date postDate: index < count - 1 ? postEditedDateTime : postIndexedDateTime

                width: parent.width
                color: Material.color(Material.Grey)
                font.pointSize: guiSettings.scaledFont(7/8)
                text: postDate.toLocaleString(Qt.locale(), Locale.ShortFormat)
            }
            SkyLabel {
                text: qsTr("Language changed")
                visible: postIsLanguageEdited
            }
        }
    }

    onErrorChanged: {
        if (error)
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
    }

    EmptyListIndication {
        y: parent.headerItem ? parent.headerItem.height : 0
        svg: SvgOutline.noPosts
        text: qsTr("Feed is empty")
        list: postFeedView
    }

    BusyIndicator {
        id: busyIndicator
        anchors.centerIn: parent
        running: model.getFeedInProgress
    }

    Component.onDestruction: {
        if (modelId !== -1)
            skywalker.removePostFeedModel(modelId)
    }

    Component.onCompleted: {
        model.setRemovedColor(guiSettings.diffRemovedColor)
        model.setInsertedColor(guiSettings.diffInsertedColor)
        model.setAltRemovedColor(guiSettings.diffAltRemovedColor)
        model.setAltInsertedColor(guiSettings.diffAltInsertedColor)
    }
}
