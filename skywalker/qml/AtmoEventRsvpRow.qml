import QtQuick
import QtQuick.Layouts
import skywalker

Item {
    required property string userDid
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
