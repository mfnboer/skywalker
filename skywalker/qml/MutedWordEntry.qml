import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts
import skywalker

ColumnLayout {
    property int horizontalPadding: 10
    required property mutedwordentry entry
    readonly property string text: entryText.text

    id: column

    AccessibleText {
        id: entryText
        Layout.fillWidth: true
        leftPadding: column.horizontalPadding
        rightPadding: column.horizontalPadding
        wrapMode: Text.Wrap
        font.pointSize: guiSettings.scaledFont(9/8)
        text: entry.value + (entry.isDomain ? " 🔗" : "")
    }
    AccessibleText {
        Layout.fillWidth: true
        leftPadding: column.horizontalPadding
        rightPadding: column.horizontalPadding
        font.pointSize: guiSettings.scaledFont(7/8)
        color: Material.color(Material.Grey)
        text: getExpiresIndication(entry.expiresAt)
        visible: TimeUtils.isValidDateTime(entry.expiresAt)
    }

    AccessibleText {
        Layout.fillWidth: true
        leftPadding: column.horizontalPadding
        rightPadding: column.horizontalPadding
        font.pointSize: guiSettings.scaledFont(7/8)
        color: Material.color(Material.Grey)
        text: qsTr("Exclude users you follow")
        visible: entry.actorTarget === QEnums.ACTOR_TARGET_EXCLUDE_FOLLOWING
    }

    function getExpiresIndication(expiresAt) {
        if (!TimeUtils.isValidDateTime(expiresAt))
            return ""

        const today = new Date()

        if (expiresAt < today)
            return qsTr("Expired")

        return qsTr(`Expires ${guiSettings.expiresIndication(expiresAt)}`)
    }
}
