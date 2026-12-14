import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import skycommunity.lib
import skywalker

Item {
    required property string userDid
    required property string eventUri
    required property string eventCid
    property string borderColor: guiSettings.borderColor
    property atmorsvprsvp rsvp
    property bool gotRsvp: false
    property string rsvpError

    id: rsvpRow
    height: row.height + 1 + 10

    Rectangle {
        id: separator
        width: parent.width
        height: 1
        color: borderColor
    }

    Row{
        id: row
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: separator.bottom
        anchors.topMargin: 5
        spacing: 0
        visible: !rsvpError

        SkyButton {
            height: 40
            flat: rsvp.rsvp.status === CommunityEnums.RSVP_STATUS_GOING
            text: qsTr("Going") + (flat ? " ✓" : "")
            enabled: gotRsvp

            onClicked: {
                if (flat)
                    deleteStatus()
                else
                    changeStatus(CommunityEnums.RSVP_STATUS_GOING)
            }
        }

        SkyButton {
            height: 40
            flat: rsvp.rsvp.status === CommunityEnums.RSVP_STATUS_INTERESTED
            text: qsTr("Interested") + (flat ? " ✓" : "")
            enabled: gotRsvp

            onClicked: {
                if (flat)
                    deleteStatus()
                else
                    changeStatus(CommunityEnums.RSVP_STATUS_INTERESTED)
            }
        }
    }

    BusyIndicator {
        anchors.centerIn: row
        height: 40
        running: atmoRsvpUtils.statusUpdateInProgress
    }

    AccessibleText {
        x: 5
        anchors.top: separator.bottom
        anchors.topMargin: 5
        width: parent.width - 10
        wrapMode: Text.Wrap
        maximumLineCount: 2
        color: guiSettings.errorColor
        font.pointSize: guiSettings.scaledFont(7/8)
        text: qsTr(`Failed to retrieve your RSVP records: ${rsvpError}`)
        visible: rsvpError
    }

    AtmoRsvpUtils {
        id: atmoRsvpUtils
        skywalker: root.getSkywalker(userDid)

        onUpdatedRsvpForEventUri: (eventUri) => {
            if (eventUri === rsvpRow.eventUri)
                getRsvp(eventUri)
        }

        onRsvpOk: (rsvp) => {
            rsvpRow.rsvp = rsvp
            rsvpRow.gotRsvp = true
            rsvpRow.rsvpError = ""
        }

        onRsvpFailed: (error) => {
            rsvpRow.rsvpError = error
        }

        onRsvpStatusOk: (rsvp) => rsvpRow.rsvp = rsvp
        onRsvpStatusFailed: (error) => atmoRsvpUtils.skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
    }

    function changeStatus(status) {
        if (rsvp.rsvp.isNull())
            atmoRsvpUtils.createRsvpStatus(eventUri, eventCid, status)
        else
            atmoRsvpUtils.updateRsvpStatus(status, rsvp)
    }

    function deleteStatus() {
        atmoRsvpUtils.deleteRsvpStatus(rsvp)
    }

    Component.onCompleted: {
        atmoRsvpUtils.getRsvp(eventUri)
    }
}
