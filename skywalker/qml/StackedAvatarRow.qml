import QtQuick
import skywalker

Row {
    required property string userDid
    required property list<basicprofile> profilesToShow
    property int avatarSize: 34

    signal clicked

    id: avatarRow
    spacing: -20
    visible: profilesToShow.length > 0

    Repeater {
        model: profilesToShow

        Avatar {
            required property int index
            required property basicprofile modelData

            z: profilesToShow.length - index
            width: avatarSize
            userDid: avatarRow.userDid
            author: modelData
            showFollowingStatus: false
            onClicked: avatarRow.clicked()
        }
    }
}
