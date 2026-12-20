import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import skywalker

SkyDialog {
    property string userDid
    property Skywalker skywalker: root.getSkywalker(userDid)
    required property string contentAuthorDid
    required property contentlabel label
    readonly property contentgroup contentGroup: skywalker.getContentGroup(label.did, label.labelId)
    property string labelerHandle: ""
    property basicprofile labeler

    id: contentLabelInfo
    width: parent.width - 40
    contentHeight: grid.height
    standardButtons: Dialog.Ok
    anchors.centerIn: parent

    signal appeal(contentgroup group, string labelerHandle)

    Flickable {
        anchors.fill: parent
        clip: true
        contentWidth: parent.width
        contentHeight: grid.height
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: SkyScrollBarVertical {}

        ColumnLayout {
            id: grid
            width: parent.width

            RowLayout {
                Layout.fillWidth: true

                Avatar {
                    Layout.preferredWidth: 20
                    userDid: contentLabelInfo.userDid
                    author: labeler
                }

                AccessibleText {
                    id: titleText
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.bold: true
                    font.pointSize: guiSettings.scaledFont(10/8)
                    text: contentGroup.title
                }

                SkyButton {
                    text: qsTr("Appeal")
                    visible: canAppeal()
                    onClicked: appeal(contentGroup, labelerHandle)
                }
            }

            AccessibleText {
                Layout.fillWidth: true
                Layout.topMargin: 10
                wrapMode: Text.Wrap
                maximumLineCount: 1000
                textFormat: Text.RichText
                text: contentGroup.formattedDescription
            }

            AccessibleText {
                id: creatorHandle
                Layout.fillWidth: true
                font.pointSize: guiSettings.scaledFont(7/8)
                textFormat: Text.RichText
                text: `Set by ${labelerHandle}`
                onLinkActivated: (link) => {
                    skywalker.getDetailedProfile(link)
                    accept()
                }
            }

            RowLayout {
                Layout.fillWidth: true

                AccessibleText {
                    Layout.fillWidth: true
                    color: Material.color(Material.Grey)
                    font.pointSize: guiSettings.scaledFont(7/8)
                    text: label.createdAt.toLocaleString(Qt.locale(), Locale.ShortFormat)
                }

                AccessibleText {
                    color: Material.color(Material.Grey)
                    font.pointSize: guiSettings.scaledFont(7/8)
                    text: TimeUtils.isValidDateTime(label.expiresAt) ?
                              qsTr(`till ${label.expiresAt.toLocaleString(Qt.locale(), Locale.ShortFormat)}`) :
                              ""
                    visible: TimeUtils.isValidDateTime(label.expiresAt)
                }
            }

            AccessibleText {
                Layout.fillWidth: true
                Layout.topMargin: 10
                wrapMode: Text.Wrap
                font.italic: true
                text: qsTr("You may appeal this label if you feel it was placed in error.")
                visible: canAppeal()
            }
        }
    }

    ProfileUtils {
        id: profileUtils
        skywalker: contentLabelInfo.skywalker

        onBasicProfileOk: (profile) => { // qmllint disable signal-handler-parameters
            labeler = profile
            labelerHandle = `<a href="${profile.did}" style="color: ${guiSettings.linkColor}; text-decoration: none">@${profile.handle}</a>`
        }
    }


    function canAppeal() {
        // You can appeal to labels on your own content placed by a moderator
        return contentAuthorDid === skywalker.getUserDid() && label.did !== contentAuthorDid &&
                !label.isSystemLabel() && label.uri
    }

    Component.onCompleted: {
        profileUtils.getBasicProfile(label.did)
    }
}
