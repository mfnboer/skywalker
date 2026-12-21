import QtQuick

AccessibleText {
    required property date endTime
    property date now: new Date()
    readonly property int remainingMs: Math.max(endTime - now, 0)

    signal expired

    color: remainingMs > 30000 ? guiSettings.textColor : guiSettings.alertColor
    text: "✏️" + guiSettings.durationMsToString(remainingMs)

    Timer {
        id: timer
        interval: 1000
        repeat: true

        onTriggered: {
            now = new Date()

            if (now >= endTime) {
                stop()
                expired()
            }
        }
    }

    Component.onCompleted: {
        timer.start()
    }
}
