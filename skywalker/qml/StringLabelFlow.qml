import QtQuick

Flow {
    required property list<string> labels
    property int maxLabels: labels.length

    signal clicked(string label)

    id: flow
    topPadding: guiSettings.labelRowPadding
    bottomPadding: guiSettings.labelRowPadding
    spacing: 5

    Repeater {
        model: labels.slice(0, maxLabels)

        SkyLabel {
            width: Math.min(implicitWidth, guiSettings.maxLabelWidth)
            text: modelData

            SkyMouseArea {
                anchors.fill: parent
                onClicked: flow.clicked(modelData)
            }
        }
    }
}
