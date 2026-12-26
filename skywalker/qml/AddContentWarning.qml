import QtQuick
import QtQuick.Controls
import skywalker

SkyDialog {
    required property bool suggestive
    required property bool nudity
    required property bool porn
    required property bool gore
    property bool onlyAdd: false

    id: contentWarningDialog
    width: parent.width
    contentHeight: warningColumn.height
    title: qsTr("Adult content warning")
    standardButtons: Dialog.Ok | Dialog.Cancel
    anchors.centerIn: parent

    Flickable {
        anchors.fill: parent
        clip: true
        contentWidth: parent.width
        contentHeight: warningColumn.height
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: warningColumn
            width: parent.width

            AccessibleCheckBox {
                id: suggestiveCheckBox
                checked: suggestive
                text: qsTr("Sexually suggestive")
                onCheckedChanged: suggestive = checked
            }
            AccessibleCheckBox {
                id: nudityCheckBox
                checked: nudity
                text: qsTr("Non-sexual Nudity")
                onCheckedChanged: nudity = checked
            }
            AccessibleCheckBox {
                id: pornCheckBox
                checked: porn
                text: qsTr("Adult Content, e.g. pornography")
                onCheckedChanged: porn = checked
            }
            AccessibleCheckBox {
                id: goreCheckBox
                checked: gore
                text: qsTr("Graphic Media, e.g. violent/bloody")
                onCheckedChanged: gore = checked
            }
        }
    }

    Component.onCompleted: {
        if (onlyAdd) {
            if (suggestive)
                suggestiveCheckBox.enabled = false

            if (nudity)
                nudityCheckBox.enabled = false

            if (porn)
                pornCheckBox.enabled = false

            if (gore)
                goreCheckBox.enabled = false
        }
    }
}
