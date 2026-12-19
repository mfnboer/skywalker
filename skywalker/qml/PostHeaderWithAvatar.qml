import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts
import skywalker

Item {
    property string userDid
    required property basicprofile author
    property double postIndexedSecondsAgo: -1
    property bool isEdited: false
    property bool showPronouns: false
    property contentlabel filteredContentLabel
    readonly property list<contentlabel> labelsToShow: guiSettings.filterContentLabelsToShow(author, author.labels, userDid)
    property int avatarSize: 34

    signal editedClicked

    id: postHeader
    implicitHeight: labelLoader.y + (labelLoader.item ? labelLoader.item.height : 0)

    Avatar {
        id: avatar
        y: 3
        width: avatarSize
        userDid: postHeader.userDid
        author: postHeader.author

        onClicked: {
            if (!author.isNull())
                root.getSkywalker(userDid).getDetailedProfile(author.did)
        }
    }

    // Name eliding seems expensive. Background rendering helps to make the app
    // more responsive.
    Loader {
        id: nameLoader
        anchors.left: avatar.right
        anchors.leftMargin: 10
        active: true
        asynchronous: true

        sourceComponent: Row {
            width: postHeader.width - avatarSize - 10
            height: guiSettings.appFontHeight
            spacing: 10

            AuthorNameAndStatus {
                width: parent.width - (postIndexedSecondsAgo >= 0 ? durationText.width + 10 : 0)
                userDid: postHeader.userDid
                author: postHeader.author
            }
            DurationLabel {
                id: durationText
                Layout.alignment: Qt.AlignVCenter
                durationSeconds: postIndexedSecondsAgo
                isEdited: postHeader.isEdited
                Accessible.ignored: true
                visible: postIndexedSecondsAgo >= 0

                onEditedClicked: postHeader.editedClicked()
            }
        }
    }

    AccessibleText {
        readonly property bool displayPronouns: showPronouns && author.pronouns

        id: handleText
        anchors.left: avatar.right
        anchors.leftMargin: 10
        anchors.top: nameLoader.bottom
        width: parent.width - avatarSize - 10
        bottomPadding: labelsToShow.length > 0 ? 0 : 5
        elide: displayPronouns ? Text.ElideMiddle : Text.ElideRight
        text: "@" + (!author.isNull() ? author.handle : "unknown") + (displayPronouns ? ` (${author.pronouns})` : "")
        font.pointSize: guiSettings.scaledFont(7/8)
        color: guiSettings.handleColor
        Accessible.ignored: true
    }

    Loader {
        id: labelLoader
        y: Math.max(avatar.y + avatar.height + 3, handleText.y + handleText.height)
        active: labelsToShow.length > 0
        visible: active

        sourceComponent: Item {
            width: postHeader.width
            height: contentLabels.height + guiSettings.labelRowPadding

            ContentLabels {
                id: contentLabels
                anchors.left: parent.left
                anchors.right: undefined
                userDid: postHeader.userDid
                contentLabels: author.labels
                filteredContentLabel: postHeader.filteredContentLabel
                labelsToShow: postHeader.labelsToShow
                contentAuthor: author
            }
        }
    }
}
