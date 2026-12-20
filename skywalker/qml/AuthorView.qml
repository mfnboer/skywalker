import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import skywalker
import atproto.lib

SkyPage {
    required property string userDid
    property Skywalker skywalker: root.getSkywalker(userDid)
    required property detailedprofile author
    required property int modelId
    property string showLabelPrefsForListUri
    readonly property string sideBarTitle: author.name
    readonly property alias sideBarAuthor: page.author

    // Initialize properties in onCompleted.
    // For some weird reason description and banner are not available here.
    // Must have something to do with those properties being in subclasses of BasicProfile.
    property string authorName
    property string authorPronouns
    property string authorDescription
    property string authorAvatar
    property string authorBanner
    property list<profilelinkview> authorLinks: author.links
    property actorstatusview authorStatus: author.actorStatus
    property bool authorVerified: author.verificationState.verifiedStatus === QEnums.VERIFIED_STATUS_VALID
    property string following: author.viewer.following
    property string blocking: author.viewer.blocking
    property activitysubscription activitySubscription: author.viewer.activitySubscription
    property bool authorMuted: author.viewer.muted
    property bool authorMutedReposts: author.viewer.mutedOnlyReposts
    property bool authorMutedQuotes: author.viewer.mutedOnlyQuotes
    property bool isVerifier: skywalker.getVerificationUtils().isVerifier(author.did)
    property bool authorHideFromTimeline: false
    property int contentVisibility: QEnums.CONTENT_VISIBILITY_HIDE_POST // QEnums::ContentVisibility
    property string contentWarning: ""
    property basicprofile contentLabeler
    property bool showWarnedMedia: false
    readonly property bool hasFeeds: author.associated.feeds > 0
    readonly property int feedListModelId: skywalker.createFeedListModel()
    readonly property bool hasLists: author.associated.lists > 0
    readonly property int listListModelId: skywalker.createListListModel(QEnums.LIST_TYPE_ALL, QEnums.LIST_PURPOSE_UNKNOWN, author.did)
    readonly property bool hasStarterPacks: author.associated.starterPacks > 0
    readonly property int starterPackListModelId: skywalker.createStarterPackListModel(QEnums.STARTER_PACK_TYPE_AUTHOR, author.did)
    readonly property int verificationModelId: skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_VERIFICATIONS, author.did)
    readonly property int blockedByModelId: isUser(author) ? skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_BLOCKED_BY, author.did) : -1
    readonly property int onUserListModelId: isUser(author) ? skywalker.createListListModel(QEnums.LIST_TYPE_MEMBER_OF_LIST, QEnums.LIST_PURPOSE_CURATE, author.did) : -1
    readonly property int onModListModelId: isUser(author) ? skywalker.createListListModel(QEnums.LIST_TYPE_MEMBER_OF_LIST, QEnums.LIST_PURPOSE_MOD, author.did) : -1
    readonly property int onStarterPackModelId: isUser(author) ? skywalker.createStarterPackListModel(QEnums.STARTER_PACK_TYPE_MEMBER_OF, author.did) : -1
    readonly property int verifiedByModelId: skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_VERIFIED_BY, author.did)
    readonly property bool isLabeler: author.associated.isLabeler
    property int contentGroupListModelId: -1
    property var contentGroupListModel: contentGroupListModelId > -1 ? skywalker.getContentGroupListModel(contentGroupListModelId) : null
    readonly property bool isSubscribed: contentGroupListModel ? contentGroupListModel.subscribed : false
    readonly property bool isFixedLabelerEnabled: contentGroupListModel ? contentGroupListModel.fixedLabelerEnabled : false
    property labelerviewdetailed labeler
    property string labelerLikeUri: ""
    property int labelerLikeCount: 0
    property bool labelerLikeTransient: false
    property string firstAppearanceDate: "unknown"
    property string pds: "unknown pds"
    property bool feedInitialized: false
    property bool showGermDmButton: germUtils.mustShowButton(author)
    property string germDmUrl: germUtils.getMessageUrl(author)

    signal closed

    id: page

    Accessible.role: Accessible.Pane
    Accessible.name: qsTr(`${author.name}\n\n@${author.handle}`)

    footer: Rectangle {
        width: parent.width
        height: 0
        z: guiSettings.footerZLevel

        PostButton {
            y: -height - 10
            svg: authorCanBeMentioned() ? SvgOutline.atSign : SvgOutline.chat
            overrideOnClicked: () => mentionPost()
            visible: !root.showSideBar

            Accessible.role: Accessible.Button
            Accessible.name: qsTr(`post and mention ${author.name}`)
            Accessible.onPressAction: clicked()
        }
    }

    onCover: {
        let feeds = authorFeedView.itemAtIndex(0)

        if (!(feeds instanceof SwipeView)) {
            qWarning() << "Wrong type:" << feeds
            return
        }

        let item = feeds.itemAt(feeds.currentIndex) // qmllint disable missing-property

        if (item instanceof AuthorPostsList) {
            item.cover()
        }
        else if (item instanceof Loader) {
            let loaderItem = item.item

            if (loaderItem && loaderItem instanceof AuthorPostsList)
                loaderItem.cover()
        }
    }

    ListView {
        id: authorFeedView
        width: parent.width
        height: parent.height - y
        contentHeight: parent.height * 2
        spacing: 0
        model: 1
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: guiSettings.flickDeceleration
        maximumFlickVelocity: guiSettings.maxFlickVelocity
        pixelAligned: guiSettings.flickPixelAligned

        Accessible.role: Accessible.List

        onContentYChanged: {
            if (contentY > -headerItem.getFeedMenuBarHeight()) { // qmllint disable missing-property
                contentY = -headerItem.getFeedMenuBarHeight()
                interactive = false
            }
            else if (!interactive) {
                // When a post thread is opened, Qt changes contentY??
                contentY = -headerItem.getFeedMenuBarHeight()
            }
        }

        header: Column {
            id: viewHeader
            width: parent.width
            leftPadding: 10
            rightPadding: 10

            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr(`${author.name}\n\n@${author.handle}\n\n${author.description}`)

            Rectangle {
                x: -viewHeader.leftPadding
                width: page.width
                height: bannerImg.visible ? bannerImg.height : noBanner.height

                ImageAutoRetry {
                    id: bannerImg
                    anchors.top: parent.top
                    width: parent.width
                    height: parent.width / 3
                    source: authorBanner
                    fillMode: Image.PreserveAspectCrop
                    cache: false
                    indicateLoading: false
                    visible: authorBanner && contentVisible() && status === Image.Ready

                    MouseArea {
                        anchors.fill: parent
                        onClicked: fullBannerLoader.show(0)
                    }

                    FullImageViewLoader {
                        id: fullBannerLoader
                        thumbImageViewList: [bannerImg]
                        images: [author.bannerView]
                        noHeader: true
                    }
                }

                Rectangle {
                    id: noBanner
                    anchors.top: parent.top
                    width: parent.width
                    height: width / 3
                    color: guiSettings.bannerDefaultColor
                    visible: !bannerImg.visible
                }

                SvgButton {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    iconColor: "white"
                    Material.background: "black"
                    opacity: 0.5
                    svg: SvgOutline.arrowBack
                    accessibleName: qsTr("go back")
                    visible: !root.showSideBar
                    onClicked: page.closed()
                }

                Loader {
                    anchors.top: parent.top
                    anchors.topMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    height: 40
                    width: height
                    active: !root.isActiveUser(userDid) && !root.showSideBar

                    sourceComponent: CurrentUserAvatar {
                        userDid: page.userDid
                    }
                }

                Rectangle {
                    id: avatar
                    x: 10
                    y: parent.height - height / 2
                    width: 104
                    height: width
                    radius: width / 2
                    color: guiSettings.backgroundColor

                    Avatar {
                        id: avatarImg
                        anchors.centerIn: parent
                        width: parent.width - 4
                        userDid: page.userDid
                        author: page.author
                        showWarnedMedia: page.showWarnedMedia
                        authorIsLive: authorStatus.isActive // To update immediately when status changes
                        onClicked:  {
                            if (authorAvatar)
                                fullImageLoader.show(0)
                        }
                    }
                }

                FullImageViewLoader {
                    id: fullImageLoader
                    thumbImageViewList: [avatarImg.getImage()]
                    images: [author.imageView]
                    noHeader: true
                    onStarted: avatarImg.visible = false
                    onFinished: avatarImg.visible = true
                }
            }

            RowLayout {
                anchors.right: parent.right
                anchors.rightMargin: 10
                height: 50
                spacing: 0

                SvgButton {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: width
                    svg: SvgOutline.edit
                    onClicked: editAuthor(author)
                    accessibleName: qsTr("edit your profile")
                    visible: page.isUser(author)
                }

                SkyButton {
                    id: followButton
                    Layout.preferredHeight: 40
                    text: qsTr("Follow")
                    visible: !following && !page.isUser(author) && contentVisible() && !isLabeler
                    onClicked: graphUtils.follow(author)

                    onPressAndHold: {
                        if (root.isActiveUser(userDid))
                            root.followByNonActiveUser(null, followButton, page, author.did)
                    }

                    Accessible.name: qsTr(`press to follow ${author.name}`)
                }
                SkyButton {
                    id: unfollowButton
                    Layout.preferredHeight: 40
                    flat: true
                    text: qsTr("Following")
                    visible: following && !page.isUser(author) && contentVisible() && !isLabeler
                    onClicked: graphUtils.unfollow(author.did, following)

                    onPressAndHold: {
                        if (root.isActiveUser(userDid))
                            root.followByNonActiveUser(null, unfollowButton, page, author.did)
                    }

                    Accessible.name: qsTr(`press to unfollow ${author.name}`)
                }

                SkyButton {
                    Layout.preferredHeight: 40
                    text: qsTr("Subscribe")
                    visible: !isSubscribed && isLabeler && !author.isFixedLabeler()
                    onClicked: contentGroupListModel.subscribed = true
                    Accessible.name: qsTr(`press to subscribe to labeler ${author.name}`)
                }
                SkyButton {
                    Layout.preferredHeight: 40
                    flat: true
                    text: qsTr("Unsubscribe")
                    visible: isSubscribed && isLabeler && !author.isFixedLabeler() && !showLabelPrefsForListUri
                    onClicked: contentGroupListModel.subscribed = false
                    Accessible.name: qsTr(`press to unsubscribe from labeler ${author.name}`)
                }

                SkyButton {
                    Layout.preferredHeight: 40
                    text: qsTr("Subscribe")
                    visible: !isFixedLabelerEnabled && isLabeler && author.isFixedLabeler()
                    onClicked: contentGroupListModel.fixedLabelerEnabled = true
                    Accessible.name: qsTr(`press to subscribe to labeler ${author.name}`)
                }
                SkyButton {
                    Layout.preferredHeight: 40
                    flat: true
                    text: qsTr("Unsubscribe")
                    visible: isFixedLabelerEnabled && isLabeler && author.isFixedLabeler()
                    onClicked: contentGroupListModel.fixedLabelerEnabled = false
                    Accessible.name: qsTr(`press to unsubscribe from labeler ${author.name}`)
                }

                SvgButton {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: width
                    svg: SvgOutline.notificationsAdd
                    visible: !page.isUser(author) && !activitySubscription.isSubscribed && author.allowsActivitySubscriptions()
                    onClicked: subscribeActivity()
                    Accessible.name: qsTr(`press to subscribe to posts from ${author.name}`)
                }
                SvgButton {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: width
                    svg: SvgFilled.notificationsActive
                    visible: !page.isUser(author) && activitySubscription.isSubscribed
                    onClicked: subscribeActivity()
                    Accessible.name: qsTr(`press to modify post subscription from ${author.name}`)
                }

                SvgButton {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: width
                    svg: SvgOutline.directMessage
                    accessibleName: qsTr(`direct message ${author.name}`)
                    onClicked: skywalker.chat.startConvoForMember(author.did)
                    visible: author.canSendDirectMessage() && !page.isUser(author) && skywalker.chat && !skywalker.chat.messageConvoOpen()
                }

                SvgButton {
                    id: moreButton
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: width
                    svg: SvgOutline.moreVert
                    accessibleName: qsTr("more options")
                    onClicked: moreMenuLoader.open()

                    Loader {
                        id: moreMenuLoader
                        active: false

                        function open() {
                            active = true
                        }

                        onStatusChanged: {
                            if (status == Loader.Ready)
                                item.open() // qmllint disable missing-property
                        }

                        sourceComponent: SkyMenu {
                            id: moreMenu
                            menuWidth: 250
                            onClosed: parent.active = false

                            TranslateMenuButton {
                                popup: moreMenu
                                visible: authorDescription || authorPronouns
                                onClicked: root.translateText(authorPronouns ? authorPronouns + "\n" + authorDescription : authorDescription)
                            }
                            SkyMenuButton {
                                text: qsTr("Share")
                                svg: SvgOutline.share
                                popup: moreMenu
                                onClicked: skywalker.getShareUtils().shareAuthor(author)
                            }
                            SkyMenuButton {
                                text: qsTr("Copy profile link")
                                svg: SvgOutline.link
                                popup: moreMenu
                                onClicked: skywalker.getShareUtils().copyAuthorLinkToClipboard(author)
                            }
                            SkyMenuButton {
                                text: qsTr("Copy username")
                                svg: SvgOutline.atSign
                                popup: moreMenu
                                onClicked: skywalker.getShareUtils().copyToClipboard(author.handle)
                            }
                            SkyMenuButton {
                                text: following ? qsTr("Unfollow") : qsTr("Follow")
                                svg: following ? SvgOutline.noUsers : SvgOutline.addUser
                                popup: moreMenu
                                visible: isLabeler && !page.isUser(author) && contentVisible()
                                onClicked: {
                                    if (following)
                                        graphUtils.unfollow(author.did, following)
                                    else
                                        graphUtils.follow(author)
                                }
                            }
                            SkyMenuButton {
                                text: qsTr("Search")
                                svg: SvgOutline.search
                                popup: moreMenu
                                onClicked: root.viewSearchView("", author.handle)
                            }
                            SkyMenuButton {
                                text: authorMuted ? qsTr("Unmute account") : qsTr("Mute account")
                                svg: authorMuted ? SvgOutline.unmute : SvgOutline.mute
                                popup: moreMenu
                                visible: !page.isUser(author) && author.viewer.mutedByList.isNull()
                                onClicked: {
                                    if (authorMuted) {
                                        graphUtils.unmute(author.did)
                                    }
                                    else {
                                        let gu = graphUtils
                                        const authorToMute = author
                                        root.showBlockMuteDialog(false, author, (expiresAt) => gu.mute(authorToMute, expiresAt), page.userDid)
                                    }
                                }
                            }
                            SkyMenuButton {
                                text: blocking ? qsTr("Unblock account") : qsTr("Block account")
                                svg: blocking ? SvgOutline.unblock : SvgOutline.block
                                popup: moreMenu
                                visible: !page.isUser(author) && author.viewer.blockingByList.isNull()
                                onClicked: {
                                    if (blocking) {
                                        graphUtils.unblock(author.did, blocking)
                                    }
                                    else {
                                        let gu = graphUtils
                                        let did = author.did
                                        root.showBlockMuteDialog(true, author, (expiresAt) => gu.block(did, expiresAt), page.userDid)
                                    }
                                }
                            }
                            SkyMenuButton {
                               text: authorMutedReposts ? qsTr("Unmute reposts") : qsTr("Mute reposts")
                               svg: authorMutedReposts ? SvgOutline.repost : SvgOutline.repostOff
                               popup: moreMenu
                               visible: !page.isUser(author) && !authorMuted
                               onClicked: {
                                   if (authorMutedReposts)
                                       graphUtils.unmute(author.did, true)
                                   else
                                       graphUtils.muteRepostsQuotes(author.did, true, authorMutedQuotes)
                               }
                            }

                            SkyMenuButton {
                                text: qsTr("Update lists")
                                svg: SvgOutline.list
                                popup: moreMenu
                                onClicked: updateLists()
                            }

                            SkyMenuButton {
                                text: qsTr("Update starter packs")
                                svg: SvgOutline.starterpack
                                popup: moreMenu
                                onClicked: updateStarterPacks()
                            }

                            SkyMenuButton {
                               text: isVerifier ? qsTr("Remove trusted verifier") : qsTr("Add trusted verifier")
                               svg: isVerifier ? SvgOutline.verifierOff : SvgOutline.verifier
                               popup: moreMenu
                               visible: author.verificationState.trustedVerifierStatus !== QEnums.VERIFIED_STATUS_VALID
                               onClicked: {
                                   if (isVerifier)
                                       graphUtils.removeTrustedVerifier(author.did)
                                   else
                                       graphUtils.addTrustedVerifier(author)
                               }
                            }

                            SkyMenuButton {
                                text: qsTr("Report account")
                                svg: SvgOutline.report
                                popup: moreMenu
                                visible: !page.isUser(author)
                                onClicked: root.reportAuthor(author, userDid)
                            }
                            SkyMenuButton {
                                text: qsTr("Report a link")
                                svg: SvgOutline.report
                                popup: moreMenu
                                visible: !page.isUser(author) && authorLinks.length > 0
                                onClicked: page.reportLink()
                            }
                            SkyMenuButton {
                                text: qsTr("Emoji names")
                                svg: SvgOutline.emojiLanguage
                                popup: moreMenu
                                visible: UnicodeFonts.hasEmoji(authorDescription)
                                onClicked: root.showEmojiNamesList(authorDescription)
                            }
                            SkyMenuButton {
                                text: qsTr("Go live")
                                svg: SvgOutline.wifi
                                popup: moreMenu
                                visible: page.isUser(author)
                                onClicked: profileUtils.retrieveStatus()
                            }
                        }
                    }
                }
            }

            AuthorNameAndStatus {
                id: authorNameHeader
                topPadding: authorStatus.isActive ? 10 : 0
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                userDid: page.userDid
                author: page.author
                authorName: page.authorName // pass name, so name changes will be shown immediately
                pointSize: guiSettings.scaledFont(12/8)
                maximumLineCount: 3
                wrapMode: Text.Wrap
            }

            AccessibleText {
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                topPadding: 5
                bottomPadding: 5
                font.italic: true
                wrapMode: Text.Wrap
                text: `${authorPronouns}`
                visible: Boolean(authorPronouns)
            }

            RowLayout {
                width: parent.width - (parent.leftPadding + parent.rightPadding)

                AccessibleText {
                    id: handleText
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    color: guiSettings.handleColor
                    text: `@${author.handle}`
                }
                SkyLabel {
                    text: qsTr("muted reposts")
                    visible: authorMutedReposts
                }
                SkyLabel {
                    text: qsTr("follows you")
                    visible: author.viewer.followedBy
                }
                SkyLabel {
                    text: qsTr("hide from timeline")
                    visible: authorHideFromTimeline
                }
            }

            Item {
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                height: blocking || author.viewer.blockedBy ? 3 : 0
            }

            RowLayout {
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                visible: blocking || author.viewer.blockedBy

                SkyLabel {
                    text: qsTr("blocks you")
                    visible: author.viewer.blockedBy
                }
                SkyLabel {
                    text: getBlockingText()
                    visible: blocking && author.viewer.blockingByList.isNull()
                }
                SkyLabel {
                    text: qsTr("list blocked")
                    visible: !author.viewer.blockingByList.isNull()
                }
                Item {
                    Layout.fillWidth: true
                }
            }

            Rectangle {
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                height: contentLabels.height
                color: "transparent"

                ContentLabels {
                    id: contentLabels
                    anchors.left: parent.left
                    anchors.right: undefined
                    userDid: page.userDid
                    contentLabels: author.labels
                    contentAuthor: author
                }
            }

            Item {
                width: viewHeader.width - (viewHeader.leftPadding + viewHeader.rightPadding)
                height: visible ? liveViewCol.y + liveViewCol.height : 0
                visible: authorStatus.isActive && !authorStatus.externalView.isNull() && contentVisible()

                Column {
                    id: liveViewCol
                    y: 10
                    width: parent.width
                    spacing: 5

                    LiveCardView {
                        id: liveView
                        width: parent.width
                        userDid: page.userDid
                        author: page.author
                        authorStatus: page.authorStatus
                        canEdit: isUser(page.author)

                        onClose: deleteLiveStatus()
                        onEdit: profileUtils.retrieveStatus()
                        onReport: root.reportLivestream(page.authorStatus, page.author, userDid)
                    }

                    Rectangle {
                        width: parent.width - (parent.leftPadding + parent.rightPadding)
                        height: liveStatusLabels.height
                        color: "transparent"

                        ContentLabels {
                            id: liveStatusLabels
                            alignRight: true
                            userDid: page.userDid
                            contentLabels: authorStatus.labels
                            contentAuthor: author
                        }
                    }
                }
            }

            Flow {
                id: statsRow
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                spacing: 15
                topPadding: 10
                visible: contentVisible()

                StatAuthors {
                    userDid: page.userDid
                    atUri: author.did
                    count: author.followersCount
                    nameSingular: qsTr("follower")
                    namePlural: qsTr("followers")
                    authorListType: QEnums.AUTHOR_LIST_FOLLOWERS
                    authorListHeader: qsTr("Followers")
                }
                StatAuthors {
                    userDid: page.userDid
                    atUri: author.did
                    count: author.followsCount
                    nameSingular: qsTr("following")
                    namePlural: qsTr("following")
                    authorListType: QEnums.AUTHOR_LIST_FOLLOWS
                    authorListHeader: qsTr("Following")
                }
                AccessibleText {
                    color: guiSettings.textColor
                    textFormat: Text.StyledText
                    text: qsTr(`<b>${author.postsCount}</b> posts`)

                    Accessible.role: Accessible.StaticText
                    Accessible.name: UnicodeFonts.toPlainText(text)
                }
            }

            SkyCleanedText {
                id: descriptionText
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                topPadding: 10
                wrapMode: Text.Wrap
                textFormat: Text.RichText
                color: guiSettings.textColor
                plainText: postUtils.linkiFy(authorDescription, guiSettings.linkColor)
                visible: contentVisible()

                LinkCatcher {
                    userDid: page.userDid
                    author: page.author
                }
            }

            Item {
                width: parent.width
                height: showGermDmButton ? 4 : 0
            }

            RoundButton {
                x: -6
                height: 40
                Material.background: "#7ee459"
                Material.foreground: "black"
                flat: true
                icon.source: "/images/germ_dm_logo.png"
                icon.height: 16
                icon.width: 16
                icon.color: "transparent"
                font.pointSize: guiSettings.scaledFont(7/8)
                font.weight: Font.Medium
                text: "Germ DM  "
                visible: showGermDmButton
                onClicked: root.openLink(germDmUrl, "", userDid)
            }

            ProfileLinks {
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                topPadding: 10
                userDid: page.userDid
                author: page.author
                links: page.authorLinks
                visible: contentVisible() && page.authorLinks.length > 0
            }

            AccessibleText {
                readonly property date lastActive: avatarImg.lastActive
                readonly property string statusIcon: avatarImg.isActive ? "🟢" : "🟡"

                width: parent.width - (parent.leftPadding + parent.rightPadding)
                topPadding: 10
                wrapMode: Text.Wrap
                text: qsTr(`${statusIcon} Last activity: ${guiSettings.dateTimeIndication(lastActive)}`)
                visible: TimeUtils.isValidDateTime(lastActive)
            }

            AccessibleText {
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                topPadding: 10
                wrapMode: Text.Wrap
                text: qsTr("🤖 Automated account")
                visible: contentVisible() && author.automatedAccount
            }

            AccessibleText {
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                topPadding: 10
                wrapMode: Text.Wrap
                text: `💻 ${pds}`
                visible: contentVisible()
            }

            AccessibleText {
                id: firstAppearanceText
                width: parent.width - (parent.leftPadding + parent.rightPadding)
                topPadding: 10
                wrapMode: Text.Wrap
                text: qsTr(`🗓 First appearance: ${firstAppearanceDate}`)
                visible: contentVisible()
            }

            Loader {
                active: author.viewer.knownFollowers.count > 0
                sourceComponent: KnownFollowers {
                    userDid: page.userDid
                    author: page.author
                    width: viewHeader.width - (viewHeader.leftPadding + viewHeader.rightPadding)
                }
            }

            Loader {
                active: isLabeler

                sourceComponent: Rectangle {
                    width: viewHeader.width - (viewHeader.leftPadding + viewHeader.rightPadding)
                    height: labelerContentLabels.height
                    color: "transparent"

                    ContentLabels {
                        id: labelerContentLabels
                        anchors.left: parent.left
                        anchors.right: undefined
                        userDid: page.userDid
                        contentLabels: labeler.contentLabels
                        contentAuthor: author
                    }
                }
            }

            Loader {
                active: isLabeler

                sourceComponent: Row {
                    width: viewHeader.width - (viewHeader.leftPadding + viewHeader.rightPadding)
                    topPadding: 10
                    spacing: 10

                    StatIcon {
                        id: likeIcon
                        iconColor: labelerLikeUri ? guiSettings.likeColor : guiSettings.statsColor
                        svg: labelerLikeUri ? SvgFilled.like : SvgOutline.like
                        onClicked: likeLabeler(labelerLikeUri, labeler.uri, labeler.cid)
                        Accessible.name: qsTr("like") + accessibilityUtils.statSpeech(labelerLikeCount, qsTr("like"), qsTr("likes"))

                        BlinkingOpacity {
                            target: likeIcon
                            running: labelerLikeTransient
                        }
                    }

                    StatAuthors {
                        userDid: page.userDid
                        atUri: labeler.uri
                        count: labelerLikeCount
                        nameSingular: qsTr("like")
                        namePlural: qsTr("likes")
                        authorListType: QEnums.AUTHOR_LIST_LIKES
                        authorListHeader: qsTr("Liked by")
                    }
                }
            }

            SkyTabBar {
                id: feedMenuBar
                width: parent.width
                currentIndex: 0

                AccessibleTabButton {
                    id: labelsTab
                    text: qsTr("Labels")
                }
                AccessibleTabButton {
                    text: qsTr("Posts")
                    width: implicitWidth
                }
                AccessibleTabButton {
                    text: qsTr("Replies")
                    width: implicitWidth
                }
                AccessibleTabButton {
                    text: qsTr("Reposts")
                    width: implicitWidth
                }
                AccessibleTabButton {
                    text: qsTr("Media")
                    width: implicitWidth
                }
                AccessibleTabButton {
                    text: qsTr("Media gallery")
                    width: implicitWidth
                }
                AccessibleTabButton {
                    text: qsTr("Video")
                    width: implicitWidth
                }
                AccessibleTabButton {
                    text: qsTr("Video gallery")
                    width: implicitWidth
                }
                AccessibleTabButton {
                    id: likesTab
                    text: qsTr("Likes")
                }
                AccessibleTabButton {
                    id: feedsTab
                    text: qsTr("Feeds")
                }
                AccessibleTabButton {
                    id: listsTab
                    text: qsTr("Lists")
                }
                AccessibleTabButton {
                    id: starterPacksTab
                    text: qsTr("Starter packs")
                }
                AccessibleTabButton {
                    id: onUserListsTab
                    text: qsTr("On user lists")
                }
                AccessibleTabButton {
                    id: onModListsTab
                    text: qsTr("On moderation lists")
                }
                AccessibleTabButton {
                    id: onStarterPacksTab
                    text: qsTr("On starter packs")
                }
                AccessibleTabButton {
                    id: blockedByTab
                    text: qsTr("Blocked by")
                }
                AccessibleTabButton {
                    id: verificationsTab
                    text: qsTr("Verifications")
                }
                AccessibleTabButton {
                    id: verifiedByTab
                    text: qsTr("Verified by")
                }

                Component.onCompleted: {
                    if (!isLabeler)
                        removeItem(labelsTab)

                    if (!page.isUser(author)) {
                        removeItem(likesTab)
                        removeItem(onUserListsTab)
                        removeItem(onModListsTab)
                        removeItem(onStarterPacksTab)
                        removeItem(blockedByTab)
                    }

                    if (!hasFeeds)
                        removeItem(feedsTab)

                    if (!hasStarterPacks)
                        removeItem(starterPacksTab)

                    if (!hasLists)
                        removeItem(listsTab)
                }
            }

            Rectangle {
                x: -parent.leftPadding
                width: parent.width
                height: 1
                color: guiSettings.separatorColor
            }

            function getFeedMenuBarHeight() {
                return feedMenuBar.height
            }

            function getFeedMenuBar() {
                return feedMenuBar
            }

            function setTrustedVerifier(trusted) {
                authorNameHeader.isTrustedVerifier = trusted
            }
        }

        delegate: SwipeView {
            id: feedStack
            width: parent.width

            // -1 to make the interactive enable/disable work
            height: page.height - (authorFeedView.headerItem ? authorFeedView.headerItem.getFeedMenuBarHeight() - 1 : 0)

            currentIndex: authorFeedView.headerItem ? authorFeedView.headerItem.getFeedMenuBar().currentIndex : 0

            onCurrentIndexChanged: {
                if (authorFeedView.headerItem) {
                    console.debug("CURRENT:", currentIndex)
                    authorFeedView.headerItem.getFeedMenuBar().setCurrentIndex(currentIndex)
                }
            }

            // Labels
            Loader {
                id: labelsView
                active: isLabeler
                asynchronous: true

                sourceComponent: ListView {
                    id: labelList
                    width: parent.width
                    height: parent.height
                    topMargin: 10
                    clip: true
                    spacing: 0
                    model: contentGroupListModel
                    flickDeceleration: guiSettings.flickDeceleration
                    maximumFlickVelocity: guiSettings.maxFlickVelocity
                    pixelAligned: guiSettings.flickPixelAligned
                    ScrollIndicator.vertical: ScrollIndicator {}
                    interactive: !authorFeedView.interactive

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }

                    header: ColumnLayout {
                        width: authorFeedView.width

                        AccessibleText {
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: qsTr("Labels are annotations on users and content. They can be used to warn, hide and categorize content.")
                        }

                        AccessibleText {
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            Layout.fillWidth: true
                            Layout.preferredHeight: visible ? implicitHeight : 0
                            wrapMode: Text.Wrap
                            text: qsTr(`Subscribe to ${author.handle} to use these labels`)
                            visible: !page.isSubscribed
                        }

                        AccessibleText {
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            Layout.fillWidth: true
                            Layout.preferredHeight: visible ? implicitHeight : 0
                            wrapMode: Text.Wrap
                            font.italic: true
                            font.bold: true
                            text: utils.isFollowingListUri(page.showLabelPrefsForListUri) ?
                                qsTr("Set your label preferences for users you follow.") :
                                qsTr(`Set your label preferences for users in list "${skywalker.getContentFilter().getListName(showLabelPrefsForListUri)}"`)
                            visible: Boolean(page.showLabelPrefsForListUri)
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 10
                            Layout.preferredHeight: 1
                            color: guiSettings.separatorColor
                        }

                        EmptyListIndication {
                            svg: SvgOutline.noLabels
                            text: qsTr("No labels")
                            list: labelList
                        }
                    }

                    delegate: ContentGroupDelegate {
                        required property int index

                        width: authorFeedView.width
                        isLast: index === (labelList.count - 1)
                        userDid: page.userDid
                        isSubscribed: page.isSubscribed
                        adultContent: labelList.model.adultContent
                        isListPref: labelList.model.hasListPrefs
                    }

                    FlickableRefresher {}

                    function refresh() {}
                    function clear() {}
                }
            }

            // Posts
            AuthorPostsList {
                id: authorPostsList
                userDid: page.userDid
                author: page.author
                enclosingView: authorFeedView
                getFeed: (id) => page.getFeed(id)
                getFeedNextPage: (id) => page.getFeedNextPage(id)
                getEmptyListIndicationSvg: () => page.getEmptyListIndicationSvg()
                getEmptyListIndicationText: () => page.getEmptyListIndicationText()
                getEmptyListIndicationLabeler: () => page.getEmptyListIndicationLabeler()
                visibilityShowProfileLink: (list) => page.visibilityShowProfileLink(list)
                disableWarning: () => page.disableWarning()
                modelId: page.modelId
            }

            // Replies
            Loader {
                active: true
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item)
                        item.changeCurrentItem(SwipeView.isCurrentItem) // qmllint disable missing-property
                }

                sourceComponent: AuthorPostsList {
                    id: authorRepliesList
                    width: parent.width
                    height: parent.height
                    userDid: page.userDid
                    author: page.author
                    enclosingView: authorFeedView
                    getFeed: (id) => page.getFeed(id)
                    getFeedNextPage: (id) => page.getFeedNextPage(id)
                    getEmptyListIndicationSvg: () => page.getEmptyListIndicationSvg()
                    getEmptyListIndicationText: () => page.getEmptyListIndicationText()
                    getEmptyListIndicationLabeler: () => page.getEmptyListIndicationLabeler()
                    visibilityShowProfileLink: (list) => page.visibilityShowProfileLink(list)
                    disableWarning: () => page.disableWarning()
                    feedFilter: QEnums.AUTHOR_FEED_FILTER_REPLIES
                }
            }

            // Reposts
            Loader {
                active: true
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item)
                        item.changeCurrentItem(SwipeView.isCurrentItem) // qmllint disable missing-property
                }

                sourceComponent: AuthorPostsList {
                    id: authorRepostsList
                    width: parent.width
                    height: parent.height
                    userDid: page.userDid
                    author: page.author
                    enclosingView: authorFeedView
                    getFeed: (id) => page.getFeed(id)
                    getFeedNextPage: (id) => page.getFeedNextPage(id)
                    getEmptyListIndicationSvg: () => page.getEmptyListIndicationSvg()
                    getEmptyListIndicationText: () => page.getEmptyListIndicationText()
                    getEmptyListIndicationLabeler: () => page.getEmptyListIndicationLabeler()
                    visibilityShowProfileLink: (list) => page.visibilityShowProfileLink(list)
                    disableWarning: () => page.disableWarning()
                    feedFilter: QEnums.AUTHOR_FEED_FILTER_REPOSTS
                }
            }

            // Media
            Loader {
                active: true
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item)
                        item.changeCurrentItem(SwipeView.isCurrentItem) // qmllint disable missing-property
                }

                sourceComponent: AuthorPostsList {
                    id: authorMediaList
                    width: parent.width
                    height: parent.height
                    userDid: page.userDid
                    author: page.author
                    enclosingView: authorFeedView
                    getFeed: (id) => page.getFeed(id)
                    getFeedNextPage: (id) => page.getFeedNextPage(id)
                    getEmptyListIndicationSvg: () => page.getEmptyListIndicationSvg()
                    getEmptyListIndicationText: () => page.getEmptyListIndicationText()
                    getEmptyListIndicationLabeler: () => page.getEmptyListIndicationLabeler()
                    visibilityShowProfileLink: (list) => page.visibilityShowProfileLink(list)
                    disableWarning: () => page.disableWarning()
                    feedFilter: QEnums.AUTHOR_FEED_FILTER_MEDIA
                }
            }

            // Media gallery
            Loader {
                active: true
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item)
                        item.changeCurrentItem(SwipeView.isCurrentItem) // qmllint disable missing-property
                }

                sourceComponent: AuthorPostsList {
                    id: authorMediaGallery
                    width: parent.width
                    height: parent.height
                    userDid: page.userDid
                    author: page.author
                    enclosingView: authorFeedView
                    getFeed: (id) => page.getFeed(id)
                    getFeedNextPage: (id) => page.getFeedNextPage(id)
                    getEmptyListIndicationSvg: () => page.getEmptyListIndicationSvg()
                    getEmptyListIndicationText: () => page.getEmptyListIndicationText()
                    getEmptyListIndicationLabeler: () => page.getEmptyListIndicationLabeler()
                    visibilityShowProfileLink: (list) => page.visibilityShowProfileLink(list)
                    disableWarning: () => page.disableWarning()
                    feedFilter: QEnums.AUTHOR_FEED_FILTER_MEDIA
                    galleryMode: true
                }
            }

            // Video
            Loader {
                active: true
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item)
                        item.changeCurrentItem(SwipeView.isCurrentItem) // qmllint disable missing-property
                }

                sourceComponent: AuthorPostsList {
                    id: authorVideoList
                    width: parent.width
                    height: parent.height
                    userDid: page.userDid
                    author: page.author
                    enclosingView: authorFeedView
                    getFeed: (id) => page.getFeed(id)
                    getFeedNextPage: (id) => page.getFeedNextPage(id)
                    getEmptyListIndicationSvg: () => page.getEmptyListIndicationSvg()
                    getEmptyListIndicationText: () => page.getEmptyListIndicationText()
                    getEmptyListIndicationLabeler: () => page.getEmptyListIndicationLabeler()
                    visibilityShowProfileLink: (list) => page.visibilityShowProfileLink(list)
                    disableWarning: () => page.disableWarning()
                    feedFilter: QEnums.AUTHOR_FEED_FILTER_VIDEO
                }
            }

            // Video gallery
            Loader {
                active: true
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item)
                        item.changeCurrentItem(SwipeView.isCurrentItem) // qmllint disable missing-property
                }

                sourceComponent: AuthorPostsList {
                    id: authorVideoGallery
                    width: parent.width
                    height: parent.height
                    userDid: page.userDid
                    author: page.author
                    enclosingView: authorFeedView
                    getFeed: (id) => page.getFeed(id)
                    getFeedNextPage: (id) => page.getFeedNextPage(id)
                    getEmptyListIndicationSvg: () => page.getEmptyListIndicationSvg()
                    getEmptyListIndicationText: () => page.getEmptyListIndicationText()
                    getEmptyListIndicationLabeler: () => page.getEmptyListIndicationLabeler()
                    visibilityShowProfileLink: (list) => page.visibilityShowProfileLink(list)
                    disableWarning: () => page.disableWarning()
                    feedFilter: QEnums.AUTHOR_FEED_FILTER_VIDEO
                    galleryMode: true
                }
            }

            // Likes
            Loader {
                id: likesView
                active: page.isUser(author)
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item)
                        item.changeCurrentItem(SwipeView.isCurrentItem) // qmllint disable missing-property
                }

                sourceComponent: AuthorPostsList {
                    id: authorLikesList
                    width: parent.width
                    height: parent.height
                    userDid: page.userDid
                    author: page.author
                    enclosingView: authorFeedView
                    getFeed: (id) => skywalker.getAuthorLikes(id)
                    getFeedNextPage: (id) => skywalker.getAuthorLikesNextPage(id)
                    getEmptyListIndicationSvg: () => page.getEmptyListIndicationSvg()
                    getEmptyListIndicationText: () => page.getEmptyListIndicationText()
                    getEmptyListIndicationLabeler: () => page.getEmptyListIndicationLabeler()
                    visibilityShowProfileLink: (list) => page.visibilityShowProfileLink(list)
                    disableWarning: () => page.disableWarning()
                    feedFilter: QEnums.AUTHOR_FEED_FILTER_NONE
                }
            }

            // Feeds
            Loader {
                id: feedsView
                active: hasFeeds
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && !item.model) {
                        getFeedList(feedListModelId)
                        item.model = skywalker.getFeedListModel(feedListModelId)
                    }
                }

                sourceComponent: ListView {
                    id: authorFeedList
                    width: parent.width
                    height: parent.height
                    clip: true
                    spacing: 0
                    flickDeceleration: guiSettings.flickDeceleration
                    maximumFlickVelocity: guiSettings.maxFlickVelocity
                    pixelAligned: guiSettings.flickPixelAligned
                    ScrollIndicator.vertical: ScrollIndicator {}
                    interactive: !authorFeedView.interactive

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }

                    delegate: GeneratorViewDelegate {
                        width: authorFeedView.width
                        userDid: page.userDid

                        onHideFollowing: (feed, hide) => feedUtils.hideFollowing(feed.uri, hide)
                        onSyncFeed: (feed, sync) => feedUtils.syncFeed(feed.uri, sync)
                    }

                    FlickableRefresher {
                        inProgress: Boolean(model?.getFeedInProgress)
                        bottomOvershootFun: () => getFeedListNextPage(feedListModelId)
                    }

                    BusyIndicator {
                        anchors.centerIn: parent
                        running: Boolean(model?.getFeedInProgress)
                    }

                    EmptyListIndication {
                        svg: SvgOutline.noPosts
                        text: qsTr("No feeds")
                        list: authorFeedList
                    }

                    function refresh() {
                        getFeedList(feedListModelId)
                    }

                    function clear() {
                        model.clear()
                    }
                }
            }

            // Lists
            Loader {
                id: listsView
                active: hasLists
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && !item.model) {
                        getListList(listListModelId)
                        item.modelId = listListModelId
                    }
                }

                sourceComponent: ListList {
                    userDid: page.userDid
                    interactive: !authorFeedView.interactive
                    getListListFunc: (id) => getListList(id)
                    getListListNextPageFunc: (id) => getListListNextPage(id)
                    graphUtils: page.getGraphUtils()

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }
                }
            }

            // Starter packs
            Loader {
                id: starterPacksView
                active: hasStarterPacks
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && !item.model) {
                        getStarterPackList(starterPackListModelId)
                        item.modelId = starterPackListModelId
                    }
                }

                sourceComponent: StarterPackList {
                    userDid: page.userDid
                    interactive: !authorFeedView.interactive
                    getStarterPackListFunc: (id) => getStarterPackList(id)
                    getStarterPackListNextPageFunc: (id) => getStarterPackListNextPage(id)

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }
                }
            }

            // On user lists
            Loader {
                id: onUserListsView
                active: page.isUser(author)
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && !item.model) {
                        getListList(onUserListModelId)
                        item.modelId = onUserListModelId
                    }
                }

                sourceComponent: ListList {
                    userDid: page.userDid
                    interactive: !authorFeedView.interactive
                    getListListFunc: (id) => getListList(id)
                    getListListNextPageFunc: (id) => getListListNextPage(id)
                    graphUtils: page.getGraphUtils()

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }
                }
            }

            // On moderation lists
            Loader {
                id: onModListsView
                active: page.isUser(author)
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && !item.model) {
                        getListList(onModListModelId)
                        item.modelId = onModListModelId
                    }
                }

                sourceComponent: ListList {
                    userDid: page.userDid
                    interactive: !authorFeedView.interactive
                    getListListFunc: (id) => getListList(id)
                    getListListNextPageFunc: (id) => getListListNextPage(id)
                    graphUtils: page.getGraphUtils()

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }
                }
            }

            // On starter packs
            Loader {
                id: onStarterPacksView
                active: page.isUser(author)
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && !item.model) {
                        getStarterPackList(onStarterPackModelId)
                        item.modelId = onStarterPackModelId
                    }
                }

                sourceComponent: StarterPackList {
                    userDid: page.userDid
                    interactive: !authorFeedView.interactive
                    getStarterPackListFunc: (id) => getStarterPackList(id)
                    getStarterPackListNextPageFunc: (id) => getStarterPackListNextPage(id)

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }
                }
            }

            // Blocked by
            Loader {
                id: blockedByView
                active: page.isUser(author)
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && item.modelId < 0) {
                        getAuthorList(blockedByModelId)
                        item.modelId = blockedByModelId
                    }
                }

                sourceComponent: AuthorList {
                    userDid: page.userDid
                    interactive: !authorFeedView.interactive
                    getAuthorListFunc: (id) => getAuthorList(id)
                    getAuthorListNextPageFunc: (id) => getAuthorListNextPage(id)
                    showFollow: false

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }
                }
            }

            // Verifications
            Loader {
                id: verificationsView
                active: true
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && item.modelId < 0) {
                        getAuthorList(verificationModelId)
                        item.modelId = verificationModelId
                    }
                }

                sourceComponent: AuthorList {
                    userDid: page.userDid
                    interactive: !authorFeedView.interactive
                    getAuthorListFunc: (id) => getAuthorList(id)
                    getAuthorListNextPageFunc: (id) => getAuthorListNextPage(id)
                    showFollow: false
                    showshowVerificationDate: true

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }
                }
            }

            // Verified by
            Loader {
                id: verifiedByView
                active: true
                asynchronous: true

                SwipeView.onIsCurrentItemChanged: {
                    if (item && item.modelId < 0) {
                        getAuthorList(verifiedByModelId)
                        item.modelId = verifiedByModelId
                    }
                }

                sourceComponent: AuthorList {
                    userDid: page.userDid
                    interactive: !authorFeedView.interactive
                    getAuthorListFunc: (id) => getAuthorList(id)
                    getAuthorListNextPageFunc: (id) => getAuthorListNextPage(id)
                    showFollow: false

                    onVerticalOvershootChanged: {
                        if (verticalOvershoot < 0)
                            authorFeedView.interactive = true
                    }
                }
            }

            Component.onCompleted: {
                if (!isLabeler)
                    removeItem(labelsView)

                if (!page.isUser(author)) {
                    removeItem(likesView)
                    removeItem(blockedByView)
                    removeItem(onUserListsView)
                    removeItem(onModListsView)
                    removeItem(onStarterPacksView)
                }

                if (!hasFeeds)
                    removeItem(feedsView)

                if (!hasStarterPacks)
                    removeItem(starterPacksView)

                if (!hasLists)
                    removeItem(listsView)
            }

            function feedOk(modelId) {
                for (let i = 0; i < children.length; ++i) {
                    let c = children[i]

                    if (c instanceof AuthorPostsList && c.modelId === modelId) {
                        c.feedOk()
                    }
                }
            }

            function retryGetFeed(modelId) {
                for (let i = 0; i < children.length; ++i) {
                    let c = children[i]

                    if (c instanceof AuthorPostsList && c.modelId === modelId) {
                        return c.retryGetFeed()
                    }
                }

                return false
            }

            function refresh() {
                authorFeedView.headerItem.getFeedMenuBar().setCurrentIndex(0)

                for (let i = 0; i < contentChildren.length; ++i) {
                    let c = contentChildren[i]

                    if (c instanceof AuthorPostsList) {
                        if (c.modelId !== page.modelId)
                            c.removeModel()
                        else
                            c.refresh()
                    }
                    else if (c.item) {
                        c.item.refresh()
                    }
                }
            }

            function clear() {
                for (let i = 0; i < contentChildren.length; ++i) {
                    let c = contentChildren[i]

                    if (c instanceof AuthorPostsList)
                        c.clear()
                    else if (c.item)
                        c.item.clear()
                }
            }
        }

        function feedOk(modelId) {
            itemAtIndex(0).feedOk(modelId) // qmllint disable missing-property
        }

        function retryGetFeed(modelId, error, msg) {
            if (error === ATProtoErrorMsg.BLOCKED_ACTOR && itemAtIndex(0).retryGetFeed(modelId)) // qmllint disable missing-property
                return

            skywalker.showStatusMessage(msg, QEnums.STATUS_LEVEL_ERROR)
        }

        function refresh() {
            itemAtIndex(0).refresh() // qmllint disable missing-property
        }

        function clear() {
            itemAtIndex(0).clear() // qmllint disable missing-property
        }
    }

    PostUtils {
        id: postUtils
        skywalker: page.skywalker
    }

    FeedUtils {
        id: feedUtils
        skywalker: page.skywalker
    }

    GraphUtils {
        id: graphUtils
        skywalker: page.skywalker

        onFollowOk: (uri, profile) => {
                        following = uri
                        skywalker.showStatusMessage(qsTr(`You now follow ${profile.name}`), QEnums.STATUS_LEVEL_INFO)
                    }
        onFollowFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }
        onUnfollowOk: {
            following = ""
            skywalker.showStatusMessage(qsTr("Unfollowed"), QEnums.STATUS_LEVEL_INFO, 2)
        }
        onUnfollowFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

        onBlockOk: (uri, expiresAt) => {
                       blocking = uri
                       authorFeedView.clear()

                        if (!TimeUtils.isValidDateTime(expiresAt))
                            skywalker.showStatusMessage(qsTr("Blocked"), QEnums.STATUS_LEVEL_INFO, 2)
                        else
                            skywalker.showStatusMessage(qsTr(`Blocked till ${guiSettings.expiresIndication(expiresAt)}`), QEnums.STATUS_LEVEL_INFO, 2)
                   }

        onBlockFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

        onUnblockOk: {
            blocking = ""
            authorFeedView.refresh()
            skywalker.showStatusMessage(qsTr("Unblocked"), QEnums.STATUS_LEVEL_INFO, 2)
        }

        onUnblockFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

        onMuteOk: (expiresAt) => {
            authorMuted = true
            authorMutedReposts = false
            authorFeedView.clear()

            if (!TimeUtils.isValidDateTime(expiresAt))
                skywalker.showStatusMessage(qsTr("Muted"), QEnums.STATUS_LEVEL_INFO, 2)
            else
                skywalker.showStatusMessage(qsTr(`Muted till ${guiSettings.expiresIndication(expiresAt)}`), QEnums.STATUS_LEVEL_INFO, 2)
        }

        onMuteFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

        onUnmuteOk: (mutedReposts, mutedQuotes) => {
            authorMuted = false
            authorMutedReposts = mutedReposts
            authorFeedView.refresh()
            skywalker.showStatusMessage(qsTr("Unmuted"), QEnums.STATUS_LEVEL_INFO, 2)
        }

        onUnmuteFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

        onBlockListFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        onUnblockListFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        onMuteListFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        onUnmuteListFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

        onMuteRepostsQuotesOk: (did, reposts, quotes) => {
            if (!reposts && !quotes)
                authorMuted = false

            authorMutedReposts = reposts
            authorFeedView.refresh()
            skywalker.showStatusMessage(reposts ? qsTr("Muted reposts") : qsTr("Unmuted reposts"), QEnums.STATUS_LEVEL_INFO, 2)
        }
        onMuteRepostsQuotesFailed: (did, error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

        onAddTrustedVerifierOk: () => {
            isVerifier = true
            authorFeedView.headerItem.setTrustedVerifier(true)
            skywalker.showStatusMessage(qsTr(`${author.name} added to trusted verifiers`), QEnums.STATUS_LEVEL_INFO)
        }
        onAddTrustedVerifierFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

        onRemoveTrustedVerifierOk: () => {
            isVerifier = false
            authorFeedView.headerItem.setTrustedVerifier(false)
            skywalker.showStatusMessage(qsTr(`${author.name} removed from trusted verifiers`), QEnums.STATUS_LEVEL_INFO)
        }
        onRemoveTrustedVerifierFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
    }

    function getGraphUtils() {
        return graphUtils
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: graphUtils.blockBusy || graphUtils.muteBusy
    }

    ProfileUtils {
        property bool retrievingStatus: false
        property bool updatingStatus: false

        id: profileUtils
        skywalker: page.skywalker // qmllint disable missing-type

        onGetLabelerViewDetailedOk: (view) => setLabeler(view)
        onGetLabelerViewDetailedFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

        onLikeLabelerOk: (likeUri) => {
            labelerLikeUri = likeUri
            ++labelerLikeCount
            labelerLikeTransient = false
        }

        onLikeLabelerFailed: (error) => {
            labelerLikeTransient = false
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        }

        onUndoLikeLabelerOk: {
            labelerLikeUri = ""
            --labelerLikeCount
            labelerLikeTransient = false
        }

        onUndoLikeLabelerFailed: (error) => {
            labelerLikeTransient = false
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        }

        onFirstAppearanceOk: (did, appearance) => setFirstAppearance(appearance)

        onPdsOk: (did, pds) => page.pds = new URL(pds).hostname

        onBasicProfileOk: (profile) => contentLabeler = profile

        onUpdateStatusOk: (statusView) => {
            updatingStatus = false
            authorStatus = statusView
            skywalker.updateUserStatus(statusView)
            skywalker.showStatusMessage(qsTr("Live status updated"), QEnums.STATUS_LEVEL_INFO)
        }

        onUpdateStatusFailed: (error) => {
            updatingStatus = false
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        }

        onDeleteStatusOk: {
            updatingStatus = false
            authorStatus = getNullStatus()
            skywalker.updateUserStatus(authorStatus)
        }

        onDeleteStatusFailed: (error) => {
            updatingStatus = false
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        }

        onGetStatusOk: (uri, durationMinutes) => {
            retrievingStatus = false
            goLive(uri, durationMinutes)
        }

        function retrieveStatus() {
            if (retrievingStatus)
                return

            retrievingStatus = true
            getStatus(author.did)
        }
    }

    GermUtils {
        id: germUtils
        skywalker: page.skywalker
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: profileUtils.retrievingStatus
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: profileUtils.updatingStatus
    }

    NotificationUtils {
        id: notificationUtils
        skywalker: page.skywalker

        onSubscribeActivityOk: (did, subscription) => {
            page.activitySubscription = subscription

            if (!subscription.post && !subscription.reply) {
                skywalker.showStatusMessage(qsTr(`Unsubscribed from activities from ${author.name}`), QEnums.STATUS_LEVEL_INFO, 4)
                return
            }

            let activityList = []

            if (subscription.post)
                activityList.push(qsTr("posts"))

            if (subscription.reply)
                activityList.push(qsTr("replies"))

            const activityText = guiSettings.toWordSequence(activityList)
            skywalker.showStatusMessage(qsTr(`Subscribed to ${activityText} from ${author.name}`), QEnums.STATUS_LEVEL_INFO, 4)
        }

        onSubscribeActivityFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
    }

    AccessibilityUtils {
        id: accessibilityUtils
    }

    Utils {
        id: utils
        skywalker: page.skywalker
    }

    function authorCanBeMentioned() {
        return !page.isUser(author) && !author.hasInvalidHandle()
    }

    function subscribeActivity() {
        let component = guiSettings.createComponent("SubscribeActivity.qml")
        let dialog = component.createObject(page, { subscription: page.activitySubscription })

        dialog.onSubscribeTo.connect((post, reply) => {
            notificationUtils.subscribeActivity(author.did, post, reply)
        })

        dialog.onRejected.connect(() => dialog.close())
        dialog.open()
    }

    function setFirstAppearance(appearanceDate) {
        firstAppearanceDate = appearanceDate.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }

    function goLive(uri, durationMinutes) {
        if (profileUtils.updatingStatus)
            return

        let component = guiSettings.createComponent("GoLive.qml")
        let dialog = component.createObject(page, { uri: uri, duration: durationMinutes })

        dialog.onAccepted.connect(() => {
            const card = dialog.getLinkCard()
            const durationMinutes = dialog.getDuration()

            if (card) {
                console.debug("Live link card:", card)
                profileUtils.updatingStatus = true
                profileUtils.updateStatus(author.did, card.link, card.title, card.description, card.thumb, durationMinutes)
            }
            dialog.close()
        })

        dialog.onRejected.connect(() => dialog.close())
        dialog.open()
    }

    function deleteLiveStatus() {
        if (profileUtils.updatingStatus)
            return

        guiSettings.askYesNoQuestion(
                    page,
                    qsTr("Do you really want to delete your live status?"),
                    () => {
                        profileUtils.updatingStatus = true
                        profileUtils.deleteStatus(author.did)
                    })
    }

    function editAuthor(author) {
        let component = guiSettings.createComponent("EditProfile.qml")
        let editPage = component.createObject(page, {
                authorDid: author.did,
                authorName: authorName,
                authorPronouns: authorPronouns,
                authorDescription: authorDescription,
                authorAvatar: authorAvatar,
                authorBanner: authorBanner,
                authorVerified: authorVerified,
                links: authorLinks
            })
        editPage.onProfileUpdated.connect((name, description, avatar, banner, pronouns, links, partial) => {
            authorName = name
            authorPronouns = pronouns
            authorDescription = description
            authorAvatar = avatar
            setAuthorBanner(banner)
            authorLinks = links

            // NOTE: if avatar is an "image://" source, then the profile takes ownership
            skywalker.updateUserProfile(name, description, avatar, pronouns)

            root.popStack()

            // HACK: after a parital update the information on this page is incorrect.
            // Should not happen often, let's close for now instead of rebuilding the current
            // information (profile link buttons)
            if (partial)
                page.closed()
        })
        editPage.onClosed.connect(() => { root.popStack() })
        root.pushStack(editPage)
    }

    function setAuthorBanner(source) {
        if (source === authorBanner)
            return

        if (authorBanner.startsWith("image://"))
            postUtils.dropPhoto(authorBanner)

        authorBanner = source
    }

    function mentionPost(text = "", imgSource = "") {
        const mentionText = (page.isUser(author) || author.hasInvalidHandle()) ? text : `@${author.handle} ${text}`
        root.composePost(mentionText, imgSource, page.userDid)
    }

    function mentionVideoPost(text, videoSource, isGif) {
        const mentionText = (page.isUser(author) || author.hasInvalidHandle()) ? text : `@${author.handle} ${text}`
        root.composeVideoPost(mentionText, videoSource, isGif, page.userDid)
    }

    function feedOkHandler(modelId) {
        authorFeedView.feedOk(modelId)

        // HACK: When a live view is present the page is sometimes not positioned at
        // the beginning. Somehow positioning the page only works after the initial feed
        // has been loaded??
        if (!feedInitialized) {
            console.debug("INIT FEED")
            authorFeedView.positionViewAtBeginning()
            feedInitialized = true
        }
    }

    function feedFailedHandler(modelId, error, msg) {
        authorFeedView.retryGetFeed(modelId, error, msg)
    }

    function pinnedPostHandler(postUri, postCid) {
        let model = skywalker.getAuthorFeedModel(modelId)
        model.setPinnedPost(postUri)
        getFeed(modelId)
    }

    function unpinnedPostHandler() {
        let model = skywalker.getAuthorFeedModel(modelId)
        model.removePinnedPost()
        getFeed(modelId)
    }

    function getFeed(modelId) {
        if (mustGetFeed())
            skywalker.getAuthorFeed(modelId, 50)
    }

    function getFeedNextPage(modelId) {
        if (mustGetFeed())
            skywalker.getAuthorFeedNextPage(modelId)
    }

    function getFeedList(modelId) {
        if (mustGetFeed())
            skywalker.getAuthorFeedList(author.did, modelId)
    }

    function getFeedListNextPage(modelId) {
        if (mustGetFeed())
            skywalker.getAuthorFeedListNextPage(author.did, modelId)
    }

    function getListList(modelId) {
        if (mustGetFeed())
            skywalker.getListList(modelId)
    }

    function getListListNextPage(modelId) {
        if (mustGetFeed())
            skywalker.getListListNextPage(modelId)
    }

    function getStarterPackList(modelId) {
        if (mustGetFeed())
            skywalker.getStarterPackList(modelId)
    }

    function getStarterPackListNextPage(modelId) {
        if (mustGetFeed())
            skywalker.getStarterPackListNextPage(modelId)
    }

    function getAuthorList(modelId) {
        if (mustGetFeed())
            skywalker.getAuthorList(modelId, 25)
    }

    function getAuthorListNextPage(modelId) {
        if (mustGetFeed())
            skywalker.getAuthorListNextPage(modelId)
    }

    function updateLists() {
        let listModelId = skywalker.createListListModel(QEnums.LIST_TYPE_ALL, QEnums.LIST_PURPOSE_UNKNOWN, skywalker.getUserDid())
        let listModel = skywalker.getListListModel(listModelId)
        listModel.setMemberCheckDid(author.did)
        listModel.setExcludeInternalLists(true)
        let component = guiSettings.createComponent("AddUserListListView.qml")
        let view = component.createObject(page, {
                userDid: page.userDid,
                author: author,
                modelId: listModelId
        })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(view)
        skywalker.getListList(listModelId)
    }

    function updateStarterPacks() {
        let starterPackModelId = skywalker.createStarterPackListModel(QEnums.STARTER_PACK_TYPE_AUTHOR, skywalker.getUserDid())
        let starterPackModel = skywalker.getStarterPackListModel(starterPackModelId)
        starterPackModel.setMemberCheckDid(author.did)
        let component = guiSettings.createComponent("AddUserStarterPackListView.qml")
        let view = component.createObject(page, {
                userDid: page.userDid,
                author: author,
                modelId: starterPackModelId
        })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(view)
        skywalker.getStarterPackList(starterPackModelId)
    }

    function mustGetFeed() {
        return !authorMuted && !blocking && contentVisible()
    }

    function contentVisible() {
        return showWarnedMedia || guiSettings.contentVisible(author, page.userDid)
    }

    function contentVisibilityIsWarning() {
        return [QEnums.CONTENT_VISIBILITY_WARN_MEDIA,
                QEnums.CONTENT_VISIBILITY_WARN_POST].includes(contentVisibility) && !showWarnedMedia
    }

    function visibilityShowProfileLink(list) {
        return list.count === 0 && !blocking && !author.viewer.blockedBy &&
                !authorMuted && contentVisibilityIsWarning()
    }

    function disableWarning() {
        showWarnedMedia = true
        authorFeedView.refresh()
    }

    function getEmptyListIndicationSvg() {
        if (author.viewer.blockedBy || blocking) {
            return SvgOutline.block
        } else if (authorMuted) {
            return SvgOutline.mute
        } else if (!contentVisible()) {
            return SvgOutline.hideVisibility
        }

        return SvgOutline.noPosts
    }

    function getEmptyListIndicationText() {
        if (!author.viewer.blockingByList.isNull()) {
            const listName = UnicodeFonts.toCleanedHtml(author.viewer.blockingByList.name)
            return qsTr(`Blocked by list: <a href="${author.viewer.blockingByList.uri}" style="color: ${guiSettings.linkColor}">${listName}</a>`)
        } else if (blocking) {
            return getBlockingText()
        } else if (author.viewer.blockedBy) {
            return qsTr("You are blocked")
        } else if (!author.viewer.mutedByList.isNull()) {
            const listName = UnicodeFonts.toCleanedHtml(author.viewer.mutedByList.name)
            return qsTr(`Muted by list: <a href="${author.viewer.mutedByList.uri}" style="color: ${guiSettings.linkColor}">${listName}</a>`)
        } else if (authorMuted) {
            return getMutingText()
        } else if (!contentVisible()) {
            return contentWarning
        }

        return qsTr("No posts")
    }

    function getEmptyListIndicationLabeler() {
        return !contentVisible() ? contentLabeler : accessibilityUtils.nullAuthor
    }

    function getBlockingText() {
        const blocksWithExpiry = skywalker.getUserSettings().blocksWithExpiry
        const expiresAt = blocksWithExpiry.getExpiry(blocking)

        if (TimeUtils.isValidDateTime(expiresAt))
            return qsTr(`blocked by you till ${guiSettings.expiresIndication(expiresAt)}`)

        return qsTr("blocked by you")
    }

    function getMutingText() {
        const mutesWithExpiry = skywalker.getUserSettings().mutesWithExpiry
        const expiresAt = mutesWithExpiry.getExpiry(author.did)

        if (TimeUtils.isValidDateTime(expiresAt))
            return qsTr(`You muted this account till ${guiSettings.expiresIndication(expiresAt)}`)

        return qsTr("You muted this account")
    }

    function setLabeler(view) {
        contentGroupListModelId = skywalker.createContentGroupListModel(
                    author.did, view.policies, showLabelPrefsForListUri)
        labeler = view
        labelerLikeUri = labeler.viewer.like
        labelerLikeCount = labeler.likeCount
    }

    function likeLabeler(likeUri, uri, cid) {
        labelerLikeTransient = true

        if (likeUri)
            profileUtils.undoLikeLabeler(likeUri)
        else
            profileUtils.likeLabeler(uri, cid)
    }

    function reportProfileLink(link) {
        let component = guiSettings.createComponent("Report.qml")
        let form = component.createObject(page, {
            userDid: page.userDid,
            profileLink: link,
            profileLinkAuthor: page.author
        })
        form.onClosed.connect(() => { root.popStack() })
        root.pushStack(form)
    }

    function reportLink() {
        let component = guiSettings.createComponent("ProfileLinkList.qml")
        let form = component.createObject(page, { links: authorLinks })
        form.onClicked.connect((link) => {
            root.popStack()
            reportProfileLink(link)
        })
        form.onClosed.connect(() => { root.popStack() })
        root.pushStack(form)
    }

    function isUserDid(did) {
        return did === userDid
    }

    function isUser(author) {
        return isUserDid(author.did)
    }

    function getHeaderHeight() {
        return authorFeedView.headerItem.getFeedMenuBar().height + guiSettings.headerMargin
    }

    Component.onDestruction: {
        skywalker.onGetAuthorFeedFailed.disconnect(feedFailedHandler)
        skywalker.onGetAuthorFeedOk.disconnect(feedOkHandler)

        if (isUser(author)) {
            const pu = root.getProfileUtils()
            pu.onSetPinnedPostOk.disconnect(pinnedPostHandler)
            pu.onClearPinnedPostOk.disconnect(unpinnedPostHandler)
        }

        setAuthorBanner("")
        skywalker.removeFeedListModel(feedListModelId)
        skywalker.removeListListModel(listListModelId)
        skywalker.removeStarterPackListModel(starterPackListModelId)
        skywalker.removeAuthorListModel(verificationModelId)
        skywalker.removeAuthorListModel(verifiedByModelId)

        if (blockedByModelId > -1)
            skywalker.removeAuthorListModel(blockedByModelId)

        if (onUserListModelId > -1)
            skywalker.removeListListModel(onUserListModelId)

        if (onModListModelId > -1)
            skywalker.removeListListModel(onModListModelId)

        if (onStarterPackModelId > -1)
            skywalker.removeStarterPackListModel(onStarterPackModelId)

        if (contentGroupListModelId > -1) {
            // Tracking for new labels is only done for the default settings
            if (!showLabelPrefsForListUri)
                skywalker.getContentFilter().saveLabelIdsToSettings(author.did)

            skywalker.saveContentFilterPreferences(contentGroupListModel)
            skywalker.removeContentGroupListModel(contentGroupListModelId)
        }
    }

    Component.onCompleted: {
        skywalker.onGetAuthorFeedFailed.connect(feedFailedHandler)
        skywalker.onGetAuthorFeedOk.connect(feedOkHandler)

        if (isUser(author)) {
            const pu = root.getProfileUtils()
            pu.onSetPinnedPostOk.connect(pinnedPostHandler)
            pu.onClearPinnedPostOk.connect(unpinnedPostHandler)
        }

        authorName = author.name
        authorPronouns = author.pronouns
        authorDescription = author.description
        authorAvatar = author.avatarUrl
        authorBanner = author.banner
        authorHideFromTimeline = skywalker.getTimelineHide().contains(author.did)
        contentVisibility = skywalker.getContentVisibility(author.labels, author)
        contentWarning = skywalker.getContentWarning(author.labels, author)
        const labelerDid = skywalker.getContentLabelerDid(author.labels, author)

        if (labelerDid)
            profileUtils.getBasicProfile(labelerDid)

        getFeed(modelId)

        if (author.hasCreatedAt)
            setFirstAppearance(author.createdAt)
        else
            profileUtils.getFirstAppearance(author.did)

        profileUtils.getPds(author.did)

        if (isLabeler)
            profileUtils.getLabelerViewDetailed(author.did)

        // HACK: directly setting the current index does not work...
        Qt.callLater(() => {
            authorFeedView.headerItem.getFeedMenuBar().setCurrentIndex(0)
        })
    }
}
