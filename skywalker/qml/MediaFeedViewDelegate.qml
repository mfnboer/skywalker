import QtQuick
import QtQuick.Controls.Material
import skywalker

Rectangle {
    required property int index
    required property string userDid
    property Skywalker skywalker: root.getSkywalker(userDid)
    required property basicprofile author
    required property string postUri
    required property string postCid
    required property string postText
    required property string postPlainText
    required property textmetainfo postTextMetaInfo
    required property list<language> postLanguages
    required property string postIdentifiedLanguage
    required property date postIndexedDateTime
    required property date postEditedDateTime
    required property double postIndexedSecondsAgo
    required property basicprofile postRepostedByAuthor
    required property string postReasonRepostUri
    required property string postReasonRepostCid
    required property list<imageview> postImages
    required property var postVideo // videoView
    required property var postExternal // externalview (var allows NULL)
    required property var postRecord // recordview
    required property var postRecordWithMedia // record_with_media_view
    required property int postType // QEnums::PostType
    required property int postFoldedType // QEnums::PostFoldedType
    required property int postThreadType // QEnums::ThreadPostType flags
    required property bool postIsPlaceHolder
    required property int postGapId
    required property bool postHiddenPosts
    required property bool postNotFound
    required property bool postBlocked
    required property bool postNotSupported
    required property string postUnsupportedType
    required property bool postIsReply
    required property bool postParentInThread
    required property basicprofile postReplyToAuthor
    required property string postReplyRootAuthorDid
    required property string postReplyRootUri
    required property string postReplyRootCid
    required property list<string> postMentionDids
    required property string postFeedContext
    required property int postReplyCount
    required property int postRepostCount
    required property int postLikeCount
    required property int postQuoteCount
    required property string postRepostUri
    required property bool postRepostTransient
    required property string postLikeUri
    required property bool postLikeTransient
    required property bool postThreadMuted
    required property bool postReplyDisabled
    required property bool postEmbeddingDisabled
    required property bool postViewerStatePinned
    required property string postThreadgateUri
    required property int postReplyRestriction // QEnums::ReplyRestriction flags
    required property list<listviewbasic> postReplyRestrictionLists
    required property list<string> postHiddenReplies
    required property bool postIsHiddenReply
    required property bool postBookmarked
    required property bool postBookmarkTransient
    required property int postFeedback // QEnums::FeedbackType
    required property int postFeedbackTransient // QEnums::FeedbackType
    required property list<contentlabel> postLabels
    required property int postContentVisibility // QEnums::PostContentVisibility
    required property string postContentWarning
    required property basicprofile postContentLabeler
    required property int postMutedReason // QEnums::MutedPostReason
    required property string postHighlightColor
    required property int postThreadPostCount
    required property int postThreadPostIndex
    required property bool postIsThread
    required property bool postIsThreadReply
    required property bool postIsPinned
    required property bool postLocallyDeleted
    required property bool endOfFeed
    readonly property bool isLastPost: ListView.view.model.reverseFeed ? index === 0 : index === ListView.view.count - 1
    property int startImageIndex: -1
    property int startImageWidth: -1
    property var postOrRecordVideo: postVideo ? postVideo : postRecordWithMedia?.video
    property list<imageview> postOrRecordImages: postImages.length > 0 ? postImages : (postRecordWithMedia ? postRecordWithMedia.images : [])
    property bool feedAcceptsInteractions: false
    property string feedDid: ""
    property string feedUri: ""
    property bool origFollowingAuthor
    property int headerHeight: 0
    property int footerHeight: 0
    property int leftMarginWidth: 0
    property int rightMarginWidth: 0
    property int extraHeaderHeight: 0
    property int extraFooterHeight: 0

    property bool onScreen: ListView.isCurrentItem
    property bool showFullPostText: false
    property var videoItem: postOrRecordVideo ? videoLoader.item : null
    property var imageItem: postOrRecordImages.length > 0 ? imageLoader.item : null
    property bool zooming: imageItem ? imageItem.zooming : false
    readonly property int currentMediaIndex: imageItem ? imageItem.currentIndex : 0

    signal closed
    signal imageLoaded

    id: videoPage
    width: root.width
    height: root.height + extraHeaderHeight + extraFooterHeight
    color: guiSettings.fullScreenColor

    onOnScreenChanged: {
        if (onScreen) {
            if (feedAcceptsInteractions)
                videoPage.ListView.view.model.reportOnScreen(postUri)

            if (postOrRecordVideo)
                videoItem.play()
        } else {
            cover()
        }
    }

    function cover() {
        if (feedAcceptsInteractions)
            videoPage.ListView.view.model.reportOffScreen(postUri, postFeedContext)

        if (postOrRecordVideo)
            videoItem.pause()
    }

    Item {
        property int bottomMargin: videoItem ? videoItem.playControlsHeight : 0
        property int mediaWidth: videoItem ? videoItem.playControlsWidth : (imageItem ? imageItem.imageWidth : width)
        property bool showDetails: videoItem ? videoItem.showPlayControls : imageLoader.showDetails

        id: mediaRect
        y: extraHeaderHeight
        width: root.width
        height: root.height

        onShowDetailsChanged: {
            if (showDetails)
                displayUtils.showSystemBars()
            else
                displayUtils.hideSystemBars()
        }

        Loader {
            id: videoLoader
            active: Boolean(postOrRecordVideo)

            sourceComponent: VideoView {
                id: video
                width: mediaRect.width
                height: root.height - videoPage.footerHeight
                maxHeight: root.height
                videoView: postOrRecordVideo
                contentVisibility: postContentVisibility
                contentWarning: postContentWarning
                contentLabeler: postContentLabeler
                controlColor: "white"
                disabledColor: "darkslategrey"
                backgroundColor: videoPage.color
                isFullViewMode: true
                swipeMode: true
                autoPlay: false
                useIfNeededHeight: postColumn.height

                onThumbImageLoaded: imageLoaded()

                onVideoLoaded: {
                    if (onScreen)
                        videoItem.play()
                }

                Component.onCompleted: {
                    if (!getFilter().imageVisible())
                        imageLoaded()
                }
            }
        }

        Loader {
            property bool showDetails: true

            id: imageLoader
            active: postOrRecordImages.length > 0

            sourceComponent: SwipeView {
                property int imageWidth: currentItem ? currentItem.imageWidth : 0
                property bool zooming: currentItem ? currentItem.zooming : false

                id: imgSwipeView
                width: mediaRect.width
                height: root.height
                interactive: !zooming

                Repeater {
                    model: postOrRecordImages.length

                    Item {
                        required property int index
                        property int imageWidth: filter.imageVisible() ? img.paintedWidth : filter.width
                        property bool zooming: img.zooming

                        width: mediaRect.width
                        height: root.height

                        ImageWithZoom {
                            id: img
                            width: parent.width
                            height: parent.height
                            fillMode: Image.PreserveAspectFit
                            source: filter.getImage(index).fullSizeUrl
                            reloadIconColor: "white"

                            onHeightChanged: alignImage()
                            onPaintedHeightChanged: alignImage()

                            function alignImage() {
                                if (status === Image.Ready && height - paintedHeight < guiSettings.topAlignmentThreshold)
                                    verticalAlignment = Image.AlignTop;
                                else
                                    verticalAlignment = Image.AlignVCenter
                            }

                            onStatusChanged: {
                                if (status == Image.Ready && index == videoPage.startImageIndex) {
                                    imgSwipeView.currentIndex = videoPage.startImageIndex
                                    imageLoaded()
                                }
                            }
                        }

                        SkyMouseArea {
                            width: parent.width
                            height: parent.height

                            onClicked: showDetails = !showDetails
                            onDoubleClicked: (mouse) => {
                                showDetails = !showDetails
                                img.toggleFullScale(mouse.x, mouse.y)
                            }
                        }

                        FilteredImageWarning {
                            id: filter
                            x: 10
                            width: parent.width - 20
                            anchors.verticalCenter: parent.verticalCenter
                            contentVisibility: postContentVisibility
                            contentWarning: postContentWarning
                            contentLabeler: postContentLabeler
                            images: postOrRecordImages
                        }

                        Component.onCompleted: {
                            if (!filter.imageVisible())
                                imageLoaded()
                        }
                    }
                }
            }
        }
    }

    SvgButton {
        id: backButton
        x: leftMarginWidth + 10
        y: headerHeight + 10
        iconColor: "white"
        Material.background: "transparent"
        svg: SvgOutline.arrowBack
        accessibleName: qsTr("go back")
        visible: mediaRect.showDetails
        onClicked: videoPage.closed()
    }

    Loader {
        active: imageLoader.active
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: backButton.verticalCenter

        sourceComponent: PageIndicator {
            Material.foreground: "white"
            currentIndex: imageLoader.item.currentIndex
            count: imageLoader.item.count
            visible: imageLoader.item.count > 1 && mediaRect.showDetails
        }
    }

    SvgButton {
        id: optionsButton
        anchors.right: currentUserAvatar.active ? currentUserAvatar.left : parent.right
        anchors.rightMargin: currentUserAvatar.active ? 0 : rightMarginWidth + 10
        y: headerHeight + 10
        iconColor: "white"
        Material.background: "transparent"
        svg: SvgOutline.moreVert
        accessibleName: qsTr("more options")
        visible: mediaRect.showDetails && !postIsPlaceHolder
        onClicked: moreMenu.open()

        SkyMenu {
            id: moreMenu

            SkyMenuButton {
                text: qsTr("Save picture")
                color: "white"
                svg: SvgOutline.save
                popup: moreMenu
                onClicked: root.savePhoto(postOrRecordImages[imageItem.currentIndex].fullSizeUrl)
                visible: Boolean(imageItem)
            }

            SkyMenuButton {
                text: qsTr("Share picture")
                color: "white"
                svg: SvgOutline.share
                popup: moreMenu
                onClicked: root.sharePhotoToApp(postOrRecordImages[imageItem.currentIndex].fullSizeUrl)
                visible: Boolean(imageItem)
            }

            SkyMenuButton {
                text: qsTr("Save video")
                color: "white"
                svg: SvgOutline.save
                popup: moreMenu
                onClicked: root.saveVideo(videoItem.videoSource, postOrRecordVideo.playlistUrl)
                visible: Boolean(videoItem)
            }
        }
    }

    Loader {
        id: currentUserAvatar
        anchors.right: parent.right
        anchors.rightMargin: rightMarginWidth + 10
        y: headerHeight + 15
        height: 40
        width: height
        active: !root.isActiveUser(userDid)
        visible: mediaRect.showDetails

        sourceComponent: CurrentUserAvatar {
            userDid: videoPage.userDid
        }
    }

    Rectangle {
        width: parent.width
        anchors.top: postColumn.top
        height: postColumn.height + (Boolean(postOrRecordVideo) ? 0 : (root.height - postColumn.y - postColumn.height))
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 1.0; color: "#EF000000" }
        }
        visible: postColumn.visible
    }

    SkyMouseArea {
        width: parent.width
        anchors.top: postColumn.top
        anchors.bottom: postColumn.bottom
        enabled: postColumn.visible
        onClicked: showFullPostText = !showFullPostText
    }

    Column {
        id: postColumn
        x: Math.max(leftMarginWidth + 10, (mediaRect.width - width) / 2)
        anchors.bottom: mediaRect.bottom
        anchors.bottomMargin: mediaRect.bottomMargin + videoPage.footerHeight
        width: calcColumnWidth()
        visible: mediaRect.showDetails && !postIsPlaceHolder

        function calcColumnWidth() {
            let w = Math.max(mediaRect.mediaWidth, startImageWidth, 220)
            w = Math.min(w, mediaRect.width - leftMarginWidth - rightMarginWidth)
            w -= 20
            return w
        }

        Item {
            width: parent.width
            height: 5
        }

        PostHeaderWithAvatar {
            width: parent.width
            userDid: videoPage.userDid
            author: videoPage.author
            postIndexedSecondsAgo: videoPage.postIndexedSecondsAgo
            isEdited: TimeUtils.isValidDateTime(videoPage.postEditedDateTime)

            onEditedClicked: root.viewPostVersions(videoPage.postUri, videoPage.userDid)
        }

        // Reply to
        Loader {
            width: parent.width
            active: postIsReply
            visible: status == Loader.Ready
            sourceComponent: ReplyToRow {
                width: parent.width
                text: qsTr(`Reply to ${postReplyToAuthor.name}`)
            }
        }

        PostBody {
            width: parent.width
            userDid: videoPage.userDid
            postAuthor: videoPage.author
            postText: videoPage.postText
            postPlainText: videoPage.postPlainText
            postTextMetaInfo: videoPage.postTextMetaInfo
            postHasUnknownEmbed: false
            postUnknownEmbedType: ""
            postImages: []
            postLanguageLabels: videoPage.postLanguages
            postIdentifiedLanguage: videoPage.postIdentifiedLanguage
            postContentLabels: videoPage.postLabels
            postContentVisibility: videoPage.postContentVisibility
            postContentWarning: videoPage.postContentWarning
            postContentLabeler: videoPage.postContentLabeler
            postMuted: videoPage.postMutedReason
            postThreadPostCount: videoPage.postThreadPostCount
            postThreadPostIndex: videoPage.postThreadPostIndex
            postIsThread: videoPage.postIsThread
            postIsThreadReply: videoPage.postIsThreadReply
            postDateTime: videoPage.postIndexedDateTime
            postEditedDateTime: videoPage.postEditedDateTime
            maxTextLines: videoPage.showFullPostText ? 1000 : 2
            bodyBackgroundColor: "transparent"

            onUnrollThread: {
                if (!postIsPlaceHolder && postUri)
                    skywalker.getPostThread(postUri, QEnums.POST_THREAD_UNROLLED)
            }

            onTranslate: root.translateText(videoPage.postPlainText)
        }

        Loader {
            width: parent.width
            height: guiSettings.postStatsHeight(feedAcceptsInteractions, 10)
            active: true
            asynchronous: true

            sourceComponent: PostStats {
                id: postStats
                topPadding: 10
                skywalker: videoPage.skywalker
                replyCount: postReplyCount
                repostCount: postRepostCount + postQuoteCount
                likeCount: postLikeCount
                repostUri: postRepostUri
                repostTransient: postRepostTransient
                likeUri: postLikeUri
                likeTransient: postLikeTransient
                threadMuted: postThreadMuted
                replyDisabled: postReplyDisabled
                viewerStatePinned: postViewerStatePinned
                replyRestriction: postReplyRestriction
                isHiddenReply: postIsHiddenReply
                isReply: postIsReply
                replyRootAuthorDid: postReplyRootAuthorDid
                replyRootUri: postReplyRootUri
                authorIsUser: author.did === userDid
                isFollowingAuthor: author.viewer.following
                isMutedAuthor: author.viewer.muted
                isBlockingAuthor: author.viewer.blocking
                isBookmarked: postBookmarked
                bookmarkTransient: postBookmarkTransient
                feedback: postFeedback
                feedbackTransient: postFeedbackTransient
                isThread: postIsThread || postIsThreadReply
                isQuotePost: Boolean(postRecord) || Boolean(postRecordWithMedia)
                showViewThread: true
                showFollowOption: !origFollowingAuthor
                record: postRecord
                recordWithMedia: postRecordWithMedia
                feedAcceptsInteractions: videoPage.feedAcceptsInteractions
                indexedSecondsAgo: postIndexedSecondsAgo
                indexedDateTime: postIndexedDateTime
                editedDateTime: postEditedDateTime

                onReply: {
                    const lang = postLanguages.length > 0 ? postLanguages[0].shortCode : ""
                    root.composeReply(postUri, postCid, postText, postIndexedDateTime,
                                      author, postReplyRootUri, postReplyRootCid, lang,
                                      postMentionDids, "", "", feedDid, postFeedContext, userDid)
                }

                onReplyLongPress: (mouseEvent) => {
                    if (!root.isActiveUser(userDid))
                        return

                    const lang = postLanguages.length > 0 ? postLanguages[0].shortCode : ""
                    root.replyByNonActiveUser(
                            mouseEvent, postStats, videoPage.ListView.view,
                            postUri, postCid, postText, postIndexedDateTime,
                            author, postReplyRootUri, postReplyRootCid, lang,
                            postMentionDids)
                }

                onRepost: (mouseEvent) => {
                    root.repost(mouseEvent, postStats, videoPage.ListView.view,
                                postRepostUri, postUri, postCid,
                                postReasonRepostUri, postReasonRepostCid,
                                feedDid, postFeedContext, postText,
                                postIndexedDateTime, author, postEmbeddingDisabled,
                                postPlainText, userDid)
                }

                function quote(quoteByDid = "") {
                    root.quotePost(postUri, postCid,
                            postText, postIndexedDateTime, author, postEmbeddingDisabled,
                            feedDid, postFeedContext, quoteByDid)
                }

                onRepostLongPress: (mouseEvent) => {
                    if (!root.isActiveUser(userDid)) {
                        quote(userDid)
                        return
                    }

                    const actionDone = root.repostByNonActiveUser(
                            mouseEvent, postStats, videoPage.ListView.view, postUri, postCid,
                            postText, postIndexedDateTime, author, postEmbeddingDisabled,
                            postReasonRepostUri, postReasonRepostCid)

                    if (!actionDone)
                        quote()
                }

                onLike: root.like(postLikeUri, postUri, postCid,
                                  postReasonRepostUri, postReasonRepostCid,
                                  feedDid, postFeedContext, userDid)

                onLikeLongPress: (mouseEvent) => {
                    if (root.isActiveUser(userDid))
                        root.likeByNonActiveUser(mouseEvent, postStats, videoPage.ListView.view, postUri, postReasonRepostUri, postReasonRepostCid)
                }

                onBookmark: {
                    if (isBookmarked)
                        skywalker.getBookmarks().removeBookmark(postUri, postCid)
                    else
                        skywalker.getBookmarks().addBookmark(postUri, postCid)
                }

                onBookmarkLongPress: (mouseEvent) => {
                    if (root.isActiveUser(userDid))
                        root.bookmarkByNonActiveUser(mouseEvent, postStats, videoPage.ListView.view, postUri)
                }

                onShare: skywalker.getShareUtils().sharePost(postUri, feedDid, postFeedContext)

                onViewThread: {
                    if (!postIsPlaceHolder && postUri)
                        skywalker.getPostThread(postUri)
                }

                onUnrollThread: {
                    if (!postIsPlaceHolder && postUri)
                        skywalker.getPostThread(postUri, QEnums.POST_THREAD_UNROLLED)
                }

                onQuoteChain: {
                    if (!postIsPlaceHolder && postUri)
                        root.viewQuoteChain(postUri, userDid)
                }

                onMuteThread: root.muteThread(postIsReply ? postReplyRootUri : postUri, postThreadMuted, userDid)
                onThreadgate: root.gateRestrictions(postThreadgateUri, postIsReply ? postReplyRootUri : postUri, postIsReply ? postReplyRootCid : postCid, postUri, postReplyRestriction, postReplyRestrictionLists, postHiddenReplies, userDid)
                onHideReply: root.hidePostReply(postThreadgateUri, postReplyRootUri, postReplyRootCid, postUri, postReplyRestriction, postReplyRestrictionLists, postHiddenReplies, userDid)
                onEditPost: root.composePostEdit(videoPage.ListView.view.model, videoPage.index)
                onDeletePost: confirmDelete()
                onCopyPostText: skywalker.getShareUtils().copyPostTextToClipboard(postPlainText)
                onCopyPostLink: skywalker.getShareUtils().copyUriToClipboard(postUri)
                onReportPost: root.reportPost(postUri, postCid, postText, postIndexedDateTime, author, userDid)
                onTranslatePost: root.translateText(postPlainText)
                onDetachQuote: (uri, detach) => root.detachQuote(uri, postUri, postCid, detach, userDid)
                onPin: root.pinPost(postUri, postCid, userDid)
                onUnpin: root.unpinPost(postCid, userDid)
                onFollowAuthor: root.followAuthor(author, postUri, feedDid, postFeedContext, userDid)
                onUnfollowAuthor: root.unfollowAuthor(author.did, author.viewer.following, postUri, feedDid, userDid)
                onMuteAuthor: root.muteAuthor(author, userDid)
                onUnmuteAuthor: root.unmuteAuthor(author.did, userDid)
                onBlockAuthor: root.blockAuthor(author, userDid)
                onUnblockAuthor: root.unblockAuthor(author.did, author.viewer.blocking, userDid)
                onShowEmojiNames: root.showEmojiNamesList(postPlainText)
                onShowMoreLikeThis: root.showMoreLikeThis(feedUri, feedDid, postUri, postCid, postFeedContext, userDid)
                onShowLessLikeThis: root.showLessLikeThis(feedUri, feedDid, postUri, postCid, postFeedContext, userDid)
                onViewAlsoLiked: root.viewAlsoLikedPostFeed(postUri, userDid)
            }
        }

        Item {
            width: parent.width
            height: 5
        }
    }

    GuiSettings {
        id: guiSettings
        isLightMode: false
        backgroundColor: videoPage.color
        linkColor: "#58a6ff"
        textColor: "white"
    }

    Loader {
        x: leftMarginWidth
        height: root.height
        active: postIsPlaceHolder //endOfFeed

        sourceComponent: endOfFeedComp
    }

    Component {
        id: endOfFeedComp

        Item {
            width: mediaRect.width
            height: root.height

            SvgButton {
                x: 10
                y: headerHeight + 10
                iconColor: "white"
                Material.background: "transparent"
                svg: SvgOutline.arrowBack
                accessibleName: qsTr("go back")
                onClicked: videoPage.closed()
            }

            Image {
                anchors.centerIn: parent
                width: parent.width
                fillMode: Image.PreserveAspectFit
                source: "/images/thats_all_folks.png"
                asynchronous: true
            }
        }
    }

    function confirmDelete() {
        guiSettings.askYesNoQuestion(
                    root,
                    qsTr("Do you really want to delete your post?"),
                    () => root.deletePost(postUri, postCid, userDid))
    }

    function checkOnScreen() {}

    Component.onDestruction: {
        if (feedAcceptsInteractions && onScreen)
            videoPage.ListView.view.model.reportOffScreen(postUri, postFeedContext)
    }

    Component.onCompleted: {
        origFollowingAuthor = Boolean(author.viewer.following)
        ListView.view.enableOnScreenCheck = true
    }
}
