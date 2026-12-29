import QtQuick
import QtQuick.Controls
import skywalker

Item {
    property list<imageview> images
    property int startImageIndex: 0
    property bool swipeMode: false
    property string maskColor: guiSettings.backgroundColor
    readonly property list<var> imgList: [img.item]

    signal activateSwipe(int imgIndex, var previewImg)
    signal showFullImage(int imgIndex, bool swipeMode)

    id: preview

    // NOTE: these width/height can be overruled by the parent.
    width: parent.width
    height: frame.height

    RoundCornerMask {
        id: frame
        cornerRadius: swipeMode ? 0 : guiSettings.radius
        x: (parent.width - width) / 2
        width: img.item ? img.item.width : 0
        height: img.item ? img.item.height : 0
        maskColor: preview.maskColor

        Loader {
            id: img
            z: parent.z - 1
            active: true

            sourceComponent: fixedSizeComp
        }

        SkyMouseArea {
            anchors.fill: img
            onClicked: {
                if (img.item && img.item.failedCanReload)
                    img.item.reload()
                else
                    showFullImage(startImageIndex, swipeMode)
            }
        }
    }

    Component {
        id: fixedSizeComp

        ThumbImageFixedSizeView {
            width: preview.width
            height: preview.height
            image: images[startImageIndex]
            fillMode: Image.PreserveAspectCrop
        }
    }
}
