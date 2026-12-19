import QtQuick
import QtQuick.Controls.Material
import skywalker

SkyLabel {
    required property real durationSeconds
    property bool isEdited: false
    readonly property real minOldSeconds: 5 * 24 * 3600
    readonly property bool isOld: durationSeconds >= minOldSeconds
    readonly property real oldDays: (durationSeconds - minOldSeconds) / (24 * 3600)

    signal editedClicked

    labelFontHeight: guiSettings.appFontHeight * 7/8
    labelHeight: labelFontHeight + 2
    text: (isEdited ? "✏️ " : "") + guiSettings.durationToString(durationSeconds)
    font.pointSize: guiSettings.scaledFont(7/8)
    color: isOld ? guiSettings.textColor : Material.color(Material.Grey)
    backgroundColor: getBackgroundColor()

    SkyMouseArea {
        anchors.fill: parent
        enabled: parent.isOld || parent.isEdited
        onClicked: {
            if (isOld)
                root.getSkywalker().showStatusMessage(qsTr("Post is more than 5 days old"), QEnums.STATUS_LEVEL_INFO)

            if (isEdited)
                editedClicked()
        }
    }

    function getBackgroundColor() {
        if (!isOld)
            return "transparent"

        const factor = Math.min(oldDays * 0.04, 1)

        if (guiSettings.isLightMode)
            return Qt.darker(guiSettings.backgroundColor, 1.01 + factor)
        else
            return Qt.lighter(guiSettings.backgroundColor, 1.6 + factor * 4)
    }
}
