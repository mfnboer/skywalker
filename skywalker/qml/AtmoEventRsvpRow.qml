import QtQuick
import QtQuick.Layouts
import skywalker

Item {
    required property string userDid
    required property atmorsvpevent atmoRsvpEvent
    property string borderColor: guiSettings.borderColor

    id: rsvpRow
    height: row.height + 1 + 10

    Rectangle {
        id: separator
        width: parent.width
        height: 1
        color: borderColor
    }

    RowLayout {
        id: row
        x: 5
        anchors.top: separator.bottom
        anchors.topMargin: 5
        width: parent.width - 5
        spacing: 0

        StackedAvatarRow {
            id: avas
            userDid: rsvpRow.userDid
            profilesToShow: atmoRsvpEvent.rsvpsGoingProfiles
            avatarSize: 28
            spacing: -10
        }

        AccessibleText {
            readonly property int extraCount: atmoRsvpEvent.rsvpsGoingCount - avas.profilesToShow.length

            leftPadding: 5
            font.pointSize: guiSettings.scaledFont(7/8)
            text: `+${extraCount}`
            visible: extraCount > 0
        }

        Item {
            Layout.fillWidth: true
        }

        SkyButton {
            Layout.preferredHeight: 40
            text: qsTr("Going")
        }

        SkyButton {
            Layout.preferredHeight: 40
            text: qsTr("Interested")
        }
    }
}
