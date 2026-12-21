import QtQuick
import QtQuick.Controls.Material
import skywalker

Loader {
    required property date postDateTime
    property date postEditedDateTime
    required property bool detailedView
    property bool postVisible: true

    id: dateTimeLoader
    width: parent.width
    active: detailedView && postVisible

    sourceComponent: Column {
        width: dateTimeLoader.width
        topPadding: 10

        AccessibleText {
            width: parent.width
            color: Material.color(Material.Grey)
            text: qsTr(`${postEditedDateTime.toLocaleString(Qt.locale(), Locale.ShortFormat)} (edited)`)
            font.pointSize: guiSettings.scaledFont(7/8)
            visible: TimeUtils.isValidDateTime(postEditedDateTime)
        }
        AccessibleText {
            width: parent.width
            color: Material.color(Material.Grey)
            text: postDateTime.toLocaleString(Qt.locale(), Locale.ShortFormat)
            font.pointSize: guiSettings.scaledFont(7/8)
        }
    }
}
