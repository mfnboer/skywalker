import QtQuick
import QtQuick.Controls
import skywalker

VideoThumbnail {
    property bool requireAltText: false
    required property int videoEndMs
    required property bool editCorrectionMode

    signal edit

    id: videoAttachement

    SkyButton {
        height: 34
        flat: videoAttachement.hasAltText()
        text: videoAttachement.hasAltText() ? qsTr("ALT") : qsTr("+ALT", "add alternative text button")
        onClicked: videoAttachement.editAltText()
        Accessible.name: videoAttachement.hasAltText() ? qsTr("edit alt text for video") : qsTr("add alt text to video")
    }

    SvgButton {
        x: parent.width - width
        width: 34
        height: width
        svg: SvgOutline.close
        accessibleName: qsTr("remove video")
        enabled: !editCorrectionMode
        onClicked: videoAttachement.remove()
    }

    SkyLabel {
        y: parent.height - height
        width: parent.width
        backgroundColor: guiSettings.errorColor
        horizontalAlignment: Text.AlignHCenter
        color: "white"
        text: "ALT text missing"
        visible: requireAltText && !hasAltText()
    }

    SvgButton {
        x: parent.width - width
        y: parent.height - height
        width: 34
        height: 34
        svg: SvgOutline.edit
        accessibleName: qsTr("edit video")
        enabled: !editCorrectionMode
        onClicked: edit()
    }

    SkyLabel {
        x: 5
        y: parent.height - height - 5
        backgroundColor: "black"
        backgroundOpacity: 0.6
        color: "white"
        text: videoIsGif ? "GIF" : guiSettings.durationMsToString(videoEndMs - videoStartMs)
    }


    function remove() {
        postUtils.dropVideo(video)
        video = ""
        altText = ""
        videoIsGif = false
    }

    function hasAltText() {
        return Boolean(altText)
    }

    function editAltText() {
        let component = guiSettings.createComponent("AltTextEditor.qml")
        let altPage = component.createObject(page, {
            imgSource: video,
            sourceIsVideo: true,
            text: altText })
        altPage.onAltTextChanged.connect((text) => {
            altText = text
            root.popStack()
        })
        root.pushStack(altPage)
    }
}
