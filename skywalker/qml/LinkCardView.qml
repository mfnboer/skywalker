import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts
import skywalker

RoundCornerMask {
    property string userDid
    property string uri
    property string title
    property bool titleIsHtml: false
    property string description
    property bool descriptionIsHtml: false
    property string thumbUrl
    property date createdAt
    property date updatedAt
    readonly property date documentDate: isNaN(updatedAt.getTime()) ? createdAt : updatedAt
    property int readingTime: 0 // minutes
    property externalsource externalSource
    property list<basicprofile> associatedProfiles: []
    property atmorsvpevent atmoRsvpEvent
    property string webTileUri
    property basicprofile webTileOwner
    required property int contentVisibility // QEnums::ContentVisibility
    required property string contentWarning
    property basicprofile contentLabeler
    property string borderColor: guiSettings.isLightMode ? Qt.darker(cardBackground.color, 1.1) : Qt.lighter(cardBackground.color, 1.6)
    property int columnHeight: joinLinkLoader.item ? joinLinkLoader.item.height : externalColumn.height
    property bool showSonglinkWidget: false
    property bool isLiveExternal: false
    property date liveExpiresAt
    property bool moving: false
    property bool uriIsChatJoinLink: false

    id: card
    height: columnHeight
    cornerRadius: guiSettings.radius

    Rectangle {
        id: cardBackground
        anchors.fill: parent
        color: guiSettings.highLightColor(maskColor)
    }

    Column {
        id: externalColumn
        width: parent.width
        spacing: 3
        visible: !uriIsChatJoinLink

        Item {
            width: parent.width
            height: visible ? 30 : 0
            visible: isLiveExternal & !card.thumbUrl
        }
        Loader {
            readonly property real aspectRatio: imageUtils.getPreferredLinkCardAspectRatio(card.uri)
            id: imgLoader
            x: (externalColumn.width - width) / 2
            width: calcWidth()
            height: aspectRatio * width
            active: filter.imageVisible() && Boolean(card.thumbUrl) && !moving
            asynchronous: true

            sourceComponent: ThumbImageFixedSizeView {
                width: imgLoader.width
                height: imgLoader.height
                canvasColor: cardBackground.color
                dynamicCanvasColor: false
                fillMode: Image.PreserveAspectCrop
                image: imageUtils.createImageView(filter.imageVisible() ? card.thumbUrl : "", "")
            }

            onStatusChanged: {
                if (status == Loader.Ready)
                    active = true
            }

            LoaderCanvas {
                backgroundColor: cardBackground.color
            }

            function calcWidth() {
                if (!card.thumbUrl)
                    return 0

                let w = externalColumn.width
                const h = aspectRatio * w

                if (h > guiSettings.maxImageHeight)
                    w *= (guiSettings.maxImageHeight / h)

                return w
            }
        }
        SkyCleanedText {
            id: titleText
            width: parent.width - 10
            leftPadding: 5
            rightPadding: 5
            plainText: card.title
            wrapMode: Text.Wrap
            maximumLineCount: 3
            textFormat: titleIsHtml ? Text.RichText : Text.PlainText
            elide: titleIsHtml ? Text.ElideNone : Text.ElideRight
            font.bold: true
        }

        SkyCleanedText {
            id: descriptionText
            width: parent.width - 10
            leftPadding: 5
            rightPadding: 5
            bottomPadding: 5
            plainText: card.description ? card.description : card.uri
            wrapMode: Text.Wrap
            maximumLineCount: atmoRsvpEvent.isNull() && !webTileUri ? 8 : 3
            textFormat: descriptionIsHtml ? Text.RichText : Text.PlainText
            elide: descriptionIsHtml ? Text.ElideNone : Text.ElideRight
        }

        // atmo.rsvp date and location
        Loader {
            active: !atmoRsvpEvent.isNull()
            sourceComponent: AtmoRsvpEventDateLocation {
                x: 5
                width: externalColumn.width - 10
                topPadding: 5
                bottomPadding: 5
                userDid: card.userDid
                atmoRsvpEvent: card.atmoRsvpEvent
            }
        }

        Loader {
            active: !isNaN(card.documentDate.getTime()) || card.readingTime > 0
            sourceComponent: Row {
                x: 5
                width: externalColumn.width - 10
                spacing: 10

                AccessibleText {
                    color: guiSettings.messageTimeColor
                    font.pointSize: guiSettings.scaledFont(7/8)
                    text: !isNaN(card.documentDate.getTime()) ? card.documentDate.toLocaleDateString(Qt.locale(), Locale.ShortFormat) : ""
                    visible: !isNaN(card.documentDate.getTime())
                }

                AccessibleText {
                    color: guiSettings.messageTimeColor
                    font.pointSize: guiSettings.scaledFont(7/8)
                    text: `🕓${card.readingTime}` + qsTr("m", "minutes")
                    visible: card.readingTime > 0
                }
            }
        }
        Loader {
            active: associatedProfiles.length > 0
            sourceComponent: AccessibleText {
                x: 5
                width: externalColumn.width - 10
                font.italic: true
                wrapMode: Text.Wrap
                text: qsTr(`by ${guiSettings.toAuthorNameSequence(associatedProfiles)}`)
            }
        }
        Loader {
            active: !externalSource.isNull()
            sourceComponent: Column {
                width: externalColumn.width

                Item {
                    width: parent.width
                    height: 5
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: borderColor
                }

                LinkCardSource {
                    width: parent.width
                    userDid: card.userDid
                    externalSource: card.externalSource
                    isCardLink: root.getLinkUtils(userDid).equalLinks(card.uri, card.externalSource.uri)
                }
            }
        }

        Row {
            id: cardFooter
            width: parent.width

            AccessibleText {
                id: linkText
                width: visible ? (parent.width - (rsvpGoingLoader.item ? rsvpGoingLoader.item.width : 0)) : 0
                leftPadding: 5
                rightPadding: 5
                bottomPadding: 5
                text: card.uri ? new URL(card.uri).hostname : ""
                color: guiSettings.linkColor
                visible: externalSource.isNull() && !webTileUri
            }

            // Web tile owner
            Loader {
                id: webTileOwnerLoader
                active: webTileUri

                sourceComponent: Row {
                    width: cardFooter.width

                    Item {
                        width: 5
                        height: ownerItem.height + 5
                    }
                    PostHeaderWithAvatar {
                        id: ownerItem
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 34 - 15
                        userDid: card.userDid
                        author: webTileOwner
                    }
                    Item {
                        width: 5
                        height: ownerItem.height + 5
                    }
                    Image {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 34 * (sourceSize.width / sourceSize.height)
                        height: 34
                        source: "/images/webtiles-logo.svg"
                        asynchronous: true
                    }
                    Item {
                        width: 5
                        height: ownerItem.height + 5
                    }
                }
            }

            // atmo.rsvp going
            Loader {
                id: rsvpGoingLoader
                active: atmoRsvpEvent.rsvpsGoingDids.length > 0
                sourceComponent: Row {
                    StackedAvatarRow {
                        id: avas
                        userDid: card.userDid
                        profilesToShow: atmoRsvpEvent.rsvpsGoingProfiles
                        avatarSize: guiSettings.avatarSmallWidth
                        spacing: -10

                        onClicked: viewGoingAuthors()
                    }

                    AccessibleText {
                        readonly property int extraCount: atmoRsvpEvent.rsvpsGoingCount - avas.profilesToShow.length

                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: 5
                        font.pointSize: guiSettings.scaledFont(7/8)
                        text: `+${extraCount}`
                        visible: extraCount > 0

                        MouseArea {
                            anchors.fill: parent
                            onClicked: viewGoingAuthors()
                        }
                    }

                    Item {
                        height: 1
                        width: 5
                    }
                }
            }
        }

        // atmo.rsvp rsvp buttons
        Loader {
            active: !atmoRsvpEvent.isNull() &&
                    (isNaN(atmoRsvpEvent.event.startsAt.getTime()) || atmoRsvpEvent.event.startsAt > new Date())

            sourceComponent: AtmoEventRsvpRow {
                width: externalColumn.width
                userDid: card.userDid
                eventUri: atmoRsvpEvent.uri
                eventCid: atmoRsvpEvent.cid
                borderColor: card.borderColor
            }
        }

        SonglinkWidget {
            showWidget: showSonglinkWidget
            uri: card.uri
        }

        Loader {
            anchors.horizontalCenter: parent.horizontalCenter
            active: isLiveExternal && !isNaN(liveExpiresAt.getTime())

            sourceComponent: AccessibleText {
                font.italic: true
                text: qsTr(`Till ${guiSettings.expiresIndication(liveExpiresAt)}`)
            }
        }

        Loader {
            anchors.horizontalCenter: parent.horizontalCenter
            active: isLiveExternal

            sourceComponent: SkyButton {
                implicitHeight: 40
                text: qsTr("Watch now")
                onClicked: root.openLink(card.uri, "", userDid)
            }
        }
    }

    FilteredImageWarning {
        id: filter
        width: externalColumn.width - 10
        anchors.top: externalColumn.top
        anchors.topMargin: (imgLoader.height - height) / 2
        anchors.horizontalCenter: externalColumn.horizontalCenter
        contentVisibility: card.contentVisibility
        contentWarning: card.contentWarning
        contentLabeler: card.contentLabeler
        imageUrl: card.thumbUrl
    }

    Rectangle {
        anchors.fill: parent

        // HACK: without -1 the contents just peep out at the bottom ??
        anchors.bottomMargin: -1

        border.width: 1
        border.color: borderColor
        radius: cornerRadius
        color: "transparent"
        visible: !uriIsChatJoinLink
    }

    Loader {
        id: joinLinkLoader
        width: parent.width
        active: uriIsChatJoinLink

        sourceComponent: JoinLinkPreview {
            userDid: card.userDid
            uri: card.uri
            title: card.title
            maskColor: card.maskColor
            enabled: false
        }
    }

    ImageUtils {
        id: imageUtils
    }

    Loader {
        readonly property list<string> didsToResolve: atmoRsvpEvent.getGoingDidsToResolve()

        active: didsToResolve.length > 0

        sourceComponent: ProfileUtils {
            skywalker: root.getSkywalker(userDid)

            onBasicProfileListOk: (profiles) => {
                var updatedEvent = atmoRsvpEvent

                for (const profile of profiles)
                    updatedEvent.addGoingProfile(profile)

                atmoRsvpEvent = updatedEvent
            }
        }

        onStatusChanged: {
            if (status == Loader.Ready)
                item.getBasicProfileList(didsToResolve)
        }
    }

    Loader {
        active: webTileUri
        sourceComponent: ProfileUtils {
            skywalker: root.getSkywalker(userDid)
            onBasicProfileOk: (profile) => webTileOwner = profile
        }

        onStatusChanged: {
            if (status == Loader.Ready) {
                const lu = root.getLinkUtils(card.userDid)
                const didOrHandle = lu.getAuthorityFromUri(webTileUri)
                item.getBasicProfile(didOrHandle)
            }
        }
    }

    function viewGoingAuthors() {
        let modelId = skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_RSVP_GOING, atmoRsvpEvent.uri)
        root.viewAuthorListByUser(userDid, modelId, qsTr("Going"))
    }

    function getFilter() {
        return filter
    }
}
