import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window 2.2
import skywalker

SkyPage {
    property string postByDid
    property Skywalker skywalker: root.getSkywalker(postByDid)

    property string initialText
    property string initialImage
    property string initialVideo: ""
    property bool initialVideoIsGif: false
    property list<DraftPostData> editPostData: []

    // Edit correction mode is the mode where a post can be truly updated with text
    // corrections (within 5 mins after posting on Bluesky)
    property bool editCorrectionMode: false
    property int beforeEditReplyCount: 0
    property int beforeEditRepostCount: 0
    property int beforeEditQuoteCount: 0
    property int beforeEditLikeCount: 0

    property int margin: 15

    property bool largeEditor: false
    readonly property int maxLanguageIdentificationLength: 200
    readonly property int maxPostLength: largeEditor ? 15000 : postUtils.MAX_POST_GRAPHEMES
    property int threadCountOffset: 0
    readonly property int maxThreadPosts: 50
    readonly property int minPostSplitLineLength: 30
    readonly property int maxImages: 10 // per post
    property bool editingVideo: false

    // Reply restrictions (on post thread)
    property bool restrictReply: false
    property bool allowReplyMentioned: false
    property bool allowReplyFollower: false
    property bool allowReplyFollowing: false
    property list<int> allowListIndexes: [0, 1, 2]
    property list<bool> allowLists: [false, false, false]

    // Used for list restrictions from draft of default
    property list<string> allowListUrisFromDraft: []
    property list<string> allowListNamesFromDraft: []

    property int restrictionsListModelId: -1
    property bool allowQuoting: true
    property bool copyAndQuote: false

    // Reply-to (first post)
    property basicprofile replyToAuthor
    property string replyToPostUri: ""
    property string replyToPostCid: ""
    property string replyRootPostUri: ""
    property string replyRootPostCid: ""
    property string replyToPostText
    property date replyToPostDateTime
    property string replyToLanguage
    property string replyFeedDid // for feed interaction
    property string replyFeedContext // for feed interaction
    property list<string> replyToMentionDids: []

    // Quote post (for first post only)
    property bool openedAsQuotePost: false
    property basicprofile quoteAuthor
    property string quoteUri: ""
    property string quoteCid: ""
    property string quoteText
    property date quoteDateTime
    property string quoteFeedDid // for feed interaction
    property string quoteFeedContext // for feed interaction

    property basicprofile nullAuthor
    property generatorview nullFeed
    property listview nullList
    property tenorgif nullGif

    readonly property string userDid: skywalker.getUserDid()
    property bool requireAltText: skywalker.getUserSettings().getRequireAltText(userDid)
    property bool autoLinkCard: skywalker.getUserSettings().getAutoLinkCard() && !editCorrectionMode
    property bool threadAutoNumber: skywalker.getUserSettings().getThreadAutoNumber()
    readonly property string threadPrefix: skywalker.getUserSettings().threadPrefix
    property bool threadAutoSplit: skywalker.getUserSettings().getThreadAutoSplit() && !editCorrectionMode

    property int currentPostIndex: 0

    // Current post of a thread being sent
    property int sendingThreadPost: -1
    property string threadRootUri
    property string threadRootCid

    // Can be different from threadRoot if the thread is a reply to an existing post
    property string threadFirstPostUri
    property string threadFirstPostCid
    property bool threadGateCreated: false
    property list<string> postedUris: []

    property bool isAnniversary: skywalker.getAnniversary().isAnniversary()
    readonly property string sideBarTitle: qsTr("Compose post")
    readonly property SvgImage sideBarSvg: SvgOutline.chat
    readonly property int usableHeight: height - (keyboardHandler.keyboardVisible ? keyboardHandler.keyboardHeight : 0)

    // Cache
    property list<string> tmpImages: []
    property list<string> tmpVideos: []

    signal closed

    id: page
    width: parent.width
    height: parent.height
    contentHeight: flick.height
    topPadding: 0
    bottomPadding: 10

    onCurrentPostIndexChanged: languageIdentificationTimer.reset()

    onAllowListUrisFromDraftChanged: getListNamesFromDraft()

    header: Rectangle {
        width: parent.width
        height: guiSettings.headerHeight
        z: guiSettings.headerZLevel
        color: guiSettings.headerColor

        SvgPlainButton {
            y: (parent.height - height) / 2
            id: cancelButton
            anchors.left: parent.left
            svg: SvgOutline.cancel
            accessibleName: qsTr("cancel posting")
            onClicked: page.cancel()
        }

        SvgPlainButton {
            id: editModeButton
            anchors.left: cancelButton.right
            y: (parent.height - height) / 2
            accessibleName: page.largeEditor ? qsTr("switch to post edit mode") : qsTr("switch to document edit mode")
            svg: page.largeEditor ? SvgOutline.editDocument : SvgOutline.editPost
            enabled: page.largeEditor || page.canSwitchToLargeEditor()
            onClicked: page.toggleEditMode()
            visible: !editCorrectionMode
        }

        Loader {
            active: editCorrectionMode && editPostData.length > 0
            anchors.left: cancelButton.right
            anchors.leftMargin: 10
            y: (parent.height - height) / 2

            sourceComponent: DurationCountDown {
                endTime: {
                    let till = new Date()
                    till.setTime(editPostData[0].indexedAt.getTime() + postUtils.CORRECTION_EDIT_INTERVAL_MS)
                    return till
                }

                onExpired: {
                    console.debug("No more correction mode")
                    finishEditCorrectionMode()
                }

                SkyMouseArea {
                    anchors.fill: parent
                    onClicked: explainEditCorrectionMode()
                }
            }
        }

        CurrentUserAvatar {
            id: currentUserAvatar
            y: 5
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.height - 10
            userDid: postByDid
            onPressAndHold: skywalker.showStatusMessage(qsTr("Yes, you're really gorgeous!"), QEnums.STATUS_LEVEL_INFO)

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("your avatar")
            Accessible.onPressAction: clicked()
        }

        SkyButton {
            property bool isPosting: false

            id: postButton
            y: (parent.height - height) / 2
            anchors.right: moreOptions.left
            text: replyToPostUri ? qsTr("Reply", "verb on post composition") : qsTr("Post", "verb on post composition")
            enabled: !isPosting && postsAreValid() && hasFullContent() && checkAltText()
            onClicked: sendPost()
            visible: !largeEditor
            Accessible.name: replyToPostUri ? qsTr("send reply") : qsTr("send post")

            function sendPost() {
                if (!checkMisleadingEmbeddedLinks())
                    return

                postButton.isPosting = true
                threadPosts.copyPostItemsToPostList()

                if (threadPosts.count === 1) {
                    sendSinglePost(threadPosts.postList[0],
                                   replyToPostUri, replyToPostCid,
                                   replyRootPostUri, replyRootPostCid, 0, 1)
                }
                else {
                    sendThreadPosts(0, replyToPostUri, replyToPostCid,
                                    replyRootPostUri, replyRootPostCid)
                }
            }
        }

        SvgPlainButton {
            id: moreOptions
            y: (parent.height - height) / 2
            anchors.right: parent.right
            svg: SvgOutline.moreVert
            accessibleName: qsTr("post options")
            focusPolicy: Qt.NoFocus
            visible: !largeEditor
            onClicked: moreMenu.open()

            SkyMenu {
                id: moreMenu

                AccessibleMenuItem {
                    id: altItem
                    text: qsTr("Require ALT text")
                    checkable: true
                    checked: skywalker.getUserSettings().getRequireAltText(userDid)

                    onToggled: {
                        requireAltText = checked
                        skywalker.getUserSettings().setRequireAltText(userDid, checked)
                    }
                }
                AccessibleMenuItem {
                    text: qsTr("Auto link card")
                    checkable: true
                    checked: skywalker.getUserSettings().getAutoLinkCard()
                    enabled: !editCorrectionMode

                    onToggled: {
                        autoLinkCard = checked
                        skywalker.getUserSettings().setAutoLinkCard(checked)
                    }
                }
                AccessibleMenuItem {
                    id: autoNumberItem
                    text: qsTr("Auto number")
                    checkable: true
                    checked: skywalker.getUserSettings().getThreadAutoNumber()

                    onToggled: {
                        threadAutoNumber = checked
                        skywalker.getUserSettings().setThreadAutoNumber(checked)
                    }
                }
                AccessibleMenuItem {
                    id: numberPrefixItem
                    contentItem: RowLayout {
                        width: numberPrefixItem.width

                        AccessibleText {
                            Layout.fillWidth: true
                            text: qsTr("Number prefix:")
                        }
                        AccessibleText {
                            textFormat: Text.RichText
                            text: qsTr(`${(threadPrefix ? UnicodeFonts.toCleanedHtml(threadPrefix) : qsTr("<i>&lt;none&gt;</i>"))}`)
                        }
                    }

                    onTriggered: editThreadPrefix()
                }
                AccessibleMenuItem {
                    text: qsTr("Auto split")
                    checkable: true
                    checked: threadAutoSplit
                    enabled: !editCorrectionMode

                    onToggled: {
                        threadAutoSplit = checked
                        skywalker.getUserSettings().setThreadAutoSplit(checked)
                    }
                }
                AccessibleMenuItem {
                    text: qsTr("Merge posts")
                    enabled: threadPosts.count > 1
                    onTriggered: threadPosts.mergePosts()
                }
                AccessibleMenuItem {
                    text: qsTr("Video limits")
                    onTriggered: {
                        busyIndicator.running = true
                        postUtils.getVideoUploadLimits()
                    }
                }
            }
        }

        AccessibleText {
            y: (parent.height - height) / 2
            anchors.left: currentUserAvatar.right
            anchors.leftMargin: page.margin
            anchors.right: parent.right
            anchors.rightMargin: page.margin
            font.italic: true
            horizontalAlignment: Text.AlignRight
            text: qsTr("document editor")
            visible: largeEditor
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: page.width
        contentHeight: threadColumn.y + threadColumn.height
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        // Reply-to
        Rectangle {
            radius: guiSettings.radius
            anchors.fill: replyToColumn
            border.width: 1
            border.color: guiSettings.borderHighLightColor
            color: guiSettings.postHighLightColor
            visible: replyToColumn.visible
        }
        QuotePost {
            id: replyToColumn
            y: 10
            width: parent.width - 2 * page.margin
            anchors.horizontalCenter: parent.horizontalCenter
            author: replyToAuthor
            userDid: postByDid
            postText: replyToPostText
            postDateTime: replyToPostDateTime
            postLanguageLabels: [languageUtils.makeLanguage(replyToLanguage)]
            postBackgroundColor: guiSettings.postHighLightColor
            visible: replyToPostUri
        }

        Column {
            id: threadColumn
            y: replyToColumn.y + (replyToColumn.visible ? replyToColumn.height + 5 : 0)
            width: parent.width

            Repeater {
                property list<ComposePostItem> postList: [
                    ComposePostItem {
                        text: initialText ? initialText : ""
                        embeddedLinks: []
                        images: initialImage ? [initialImage] : []
                        altTexts: initialImage ? [""] : []
                        memeTopTexts: initialImage ? [""] : []
                        memeBottomTexts: initialImage ? [""] : []
                        quoteAuthor: page.quoteAuthor
                        quoteUri: page.quoteUri
                        quoteCid: page.quoteCid
                        quoteText: page.quoteText
                        quoteDateTime: page.quoteDateTime
                        language: replyToLanguage ? replyToLanguage : languageUtils.defaultPostLanguage
                        video: ""
                        videoAltText: ""
                    }
                ]

                id: threadPosts
                width: parent.width
                model: 1

                Item {
                    required property int index
                    property string text
                    property list<namedlink> embeddedLinks
                    property list<string> images
                    property list<string> altTexts
                    property list<string> memeTopTexts
                    property list<string> memeBottomTexts
                    property basicprofile quoteAuthor
                    property string quoteUri
                    property string quoteCid
                    property string quoteText
                    property date quoteDateTime
                    property bool quoteFixed: false
                    property generatorview quoteFeed
                    property listview quoteList
                    property string gifAltText
                    property bool cwSuggestive: false
                    property bool cwNudity: false
                    property bool cwPorn: false
                    property bool cwGore: false
                    property string language
                    property int languageSource
                    property string video
                    property string videoAltText
                    property int videoNewHeight
                    property int videoStartMs
                    property int videoEndMs
                    property bool videoRemoveAudio
                    property bool videoIsGif

                    function copyToPostList() {
                        threadPosts.postList[index].text = text
                        threadPosts.postList[index].embeddedLinks = postText.embeddedLinks
                        threadPosts.postList[index].images = images
                        threadPosts.postList[index].altTexts = altTexts
                        threadPosts.postList[index].memeTopTexts = memeTopTexts
                        threadPosts.postList[index].memeBottomTexts = memeBottomTexts
                        threadPosts.postList[index].quoteAuthor = quoteAuthor
                        threadPosts.postList[index].quoteUri = quoteUri
                        threadPosts.postList[index].quoteCid = quoteCid
                        threadPosts.postList[index].quoteText = quoteText
                        threadPosts.postList[index].quoteDateTime = quoteDateTime
                        threadPosts.postList[index].quoteFixed = quoteFixed
                        threadPosts.postList[index].quoteFeed = quoteFeed
                        threadPosts.postList[index].quoteList = quoteList
                        threadPosts.postList[index].gif = gifAttachment.gif
                        threadPosts.postList[index].gifAltText = gifAltText
                        threadPosts.postList[index].card = linkCard.card
                        threadPosts.postList[index].cwSuggestive = cwSuggestive
                        threadPosts.postList[index].cwNudity = cwNudity
                        threadPosts.postList[index].cwPorn = cwPorn
                        threadPosts.postList[index].cwGore = cwGore
                        threadPosts.postList[index].language = language
                        threadPosts.postList[index].languageSource = languageSource
                        threadPosts.postList[index].video = video
                        threadPosts.postList[index].videoAltText = videoAltText
                        threadPosts.postList[index].videoNewHeight = videoNewHeight
                        threadPosts.postList[index].videoStartMs = videoStartMs
                        threadPosts.postList[index].videoEndMs = videoEndMs
                        threadPosts.postList[index].videoRemoveAudio = videoRemoveAudio
                        threadPosts.postList[index].videoIsGif = videoIsGif
                    }

                    function copyFromPostList() {
                        images = threadPosts.postList[index].images
                        altTexts = threadPosts.postList[index].altTexts
                        memeTopTexts = threadPosts.postList[index].memeTopTexts
                        memeBottomTexts = threadPosts.postList[index].memeBottomTexts
                        quoteAuthor = threadPosts.postList[index].quoteAuthor
                        quoteUri = threadPosts.postList[index].quoteUri
                        quoteCid = threadPosts.postList[index].quoteCid
                        quoteText = threadPosts.postList[index].quoteText
                        quoteDateTime = threadPosts.postList[index].quoteDateTime
                        quoteFixed = threadPosts.postList[index].quoteFixed
                        quoteFeed = threadPosts.postList[index].quoteFeed
                        quoteList = threadPosts.postList[index].quoteList
                        linkCard.card = threadPosts.postList[index].card

                        if (!threadPosts.postList[index].gif.isNull())
                            gifAttachment.show(threadPosts.postList[index].gif)
                        else
                            gifAttachment.hide()

                        gifAltText = threadPosts.postList[index].gifAltText

                        cwSuggestive = threadPosts.postList[index].cwSuggestive
                        cwNudity = threadPosts.postList[index].cwNudity
                        cwPorn = threadPosts.postList[index].cwPorn
                        cwGore = threadPosts.postList[index].cwGore
                        language = threadPosts.postList[index].language
                        languageSource = threadPosts.postList[index].languageSource
                        video = threadPosts.postList[index].video
                        videoAltText = threadPosts.postList[index].videoAltText
                        videoNewHeight = threadPosts.postList[index].videoNewHeight
                        videoStartMs = threadPosts.postList[index].videoStartMs
                        videoEndMs = threadPosts.postList[index].videoEndMs
                        videoRemoveAudio = threadPosts.postList[index].videoRemoveAudio
                        videoIsGif = threadPosts.postList[index].videoIsGif

                        // Set text last as it will trigger link extractions which
                        // will check if a link card is already in place.
                        text = threadPosts.postList[index].text
                        postText.setEmbeddedLinks(threadPosts.postList[index].embeddedLinks)
                    }

                    function getPostText() { return postText }
                    function getImageScroller() { return imageScroller }
                    function getGifAttachment() { return gifAttachment }
                    function getLinkCard() { return linkCard }

                    function hasAttachment() {
                        return imageScroller.images.length > 0 ||
                                Boolean(videoAttachement.video) ||
                                !gifAttachment.gif.isNull() ||
                                linkCard.card ||
                                quoteFixed
                    }

                    function calcHeight() {
                        if (quoteColumn.visible)
                            return quoteColumn.y + quoteColumn.height

                        if (quoteFeedColumn.visible)
                            return quoteFeedColumn.y + quoteFeedColumn.height

                        if (quoteListColumn.visible)
                            return quoteListColumn.y + quoteListColumn.height

                        return quoteColumn.y
                    }

                    function hasContent() {
                        return postText.graphemeLength > 0 || hasAttachment()
                    }

                    function isValid() {
                        return postText.graphemeLength <= postText.maxLength
                    }

                    function fixQuoteLink(fix) {
                        quoteFixed = fix

                        if (!fix) {
                            quoteUri = ""
                            quoteList = page.nullList
                            quoteFeed = page.nullFeed
                        }
                    }

                    id: postItem
                    width: parent.width
                    height: calcHeight()
                    opacity: index === currentPostIndex ? 1.0 : 0.6

                    SeparatorLine {
                        id: separatorLine
                        visible: index > 0
                    }

                    SkyFormattedTextEdit {
                        property bool splitting: false

                        id: postText
                        anchors.top: separatorLine.bottom
                        width: parent.width
                        leftPadding: page.margin
                        rightPadding: page.margin
                        topPadding: 0
                        bottomPadding: 0
                        parentPage: page
                        parentFlick: flick
                        placeholderText: index === 0 ? qsTr("Say something nice") : qsTr(`Add post ${(index + 1)}`)
                        initialText: postItem.text
                        maxLength: page.maxPostLength - postCountText.size()
                        fontSelectorCombo: fontSelector

                        onTextUpdated: {
                            const textHasChanged = Boolean(postItem.text !== text)
                            postItem.text = text

                            if (splitting)
                                return

                            if (!largeEditor && threadAutoSplit && maxGraphemeLengthExceeded()) {
                                split()
                            }
                            else if (textHasChanged) {
                                if (index === currentPostIndex)
                                    languageIdentificationTimer.start()
                                else
                                    postUtils.identifyLanguage(textWithoutLinks, index)
                            }
                        }

                        function split() {
                            // NOTE: there could be text in the preedit buffer.
                            // Get the full text to get the preedit stuff too.
                            Qt.inputMethod.commit()
                            const fullText = postText.getFullText()
                            console.debug("SPLIT:", index)

                            // Avoid to re-split when the post count text becomes visible or longer
                            const maxPartLength = page.maxPostLength - postCountText.maxSize()
                            const parts = textSplitter.splitText(fullText, embeddedLinks, maxPartLength, minPostSplitLineLength, 2)

                            if (parts.length > 1) {
                                const moveCursor = cursorPosition > parts[0].text.length && index === currentPostIndex
                                const oldCursorPosition = cursorPosition

                                splitting = true
                                text = UnicodeFonts.rtrim(parts[0].text)
                                embeddedLinks = parts[0].embeddedLinks

                                if (!moveCursor && index === currentPostIndex)
                                    cursorPosition = oldCursorPosition

                                splitting = false
                                postUtils.identifyLanguage(textWithoutLinks, index)

                                if (index === threadPosts.count - 1 || threadPosts.itemAt(index + 1).hasAttachment()) {
                                    const newCursorPosition = moveCursor ? oldCursorPosition - parts[0].text.length : -1
                                    threadPosts.addPost(index, parts[1].text, parts[1].embeddedLinks, moveCursor, newCursorPosition)
                                }
                                else {
                                    // Prepend excess text to next post
                                    let nextPostText = threadPosts.itemAt(index + 1).getPostText()
                                    let joinedPart = textSplitter.joinText(parts[1].text, parts[1].embeddedLinks, nextPostText.text, nextPostText.embeddedLinks)
                                    const newText = joinedPart.text
                                    const newLinks = joinedPart.embeddedLinks
                                    const newCursorPosition = moveCursor ? oldCursorPosition - parts[0].text.length : -1

                                    setPostText(newText, newLinks, index + 1, newCursorPosition)

                                    if (moveCursor)
                                        currentPostIndex = index + 1
                                }
                            }
                        }

                        onActiveFocusChanged: {
                            if (activeFocus)
                                currentPostIndex = index
                        }

                        onFirstWebLinkChanged: {
                            if (!autoLinkCard)
                                return

                            if (postItem.images.length > 0)
                                return

                            if (postItem.video)
                                return

                            if (gifAttachment.visible)
                                return

                            if (linkCard.card && linkCard.card.link === firstWebLink)
                                return

                            if (linkCard.linkFixed)
                                return

                            linkCard.hide()

                            if (firstWebLink) {
                                linkCardTimer.startForLink(index, firstWebLink)
                            } else {
                                linkCardTimer.stop()
                            }
                        }

                        onCursorInFirstWebLinkChanged: {
                            if (!cursorInFirstWebLink && linkCard.card)
                                linkCard.linkFixed = true
                        }

                        onFirstPostLinkChanged: {
                            if (page.openedAsQuotePost && index === 0)
                                return

                            if (quoteFixed)
                                return

                            quoteList = page.nullList
                            quoteFeed = page.nullFeed
                            quoteUri = ""

                            if (firstPostLink)
                                postUtils.getQuotePost(firstPostLink)
                        }

                        onCursorInFirstPostLinkChanged: {
                            if (!cursorInFirstPostLink && quoteUri)
                                fixQuoteLink(true)
                        }

                        onFirstFeedLinkChanged: {
                            if (page.openedAsQuotePost && index === 0)
                                return

                            if (quoteFixed)
                                return

                            quoteList = page.nullList
                            quoteFeed = page.nullFeed

                            if (firstPostLink)
                                return

                            if (firstFeedLink)
                                postUtils.getQuoteFeed(firstFeedLink)
                        }

                        onCursorInFirstFeedLinkChanged: {
                            if (!cursorInFirstFeedLink && !quoteFeed.isNull())
                                fixQuoteLink(true)
                        }

                        onFirstListLinkChanged: {
                            if (page.openedAsQuotePost && index === 0)
                                return

                            if (quoteFixed)
                                return

                            quoteList = page.nullList

                            if (firstPostLink || firstFeedLink)
                                return

                            if (firstListLink)
                                postUtils.getQuoteList(firstListLink)
                        }

                        onCursorInFirstListLinkChanged: {
                            if (!cursorInFirstListLink && !quoteList.isNull())
                                fixQuoteLink(true)
                        }
                    }

                    SvgButton {
                        y: postText.y - 6
                        x: parent.width - width - 10
                        z: 10
                        width: 34
                        height: width
                        svg: SvgOutline.remove
                        accessibleName: qsTr("remove post")
                        visible: !postItem.hasContent() && threadPosts.count > 1 && (index > 0 || !replyToPostUri)

                        onClicked: threadPosts.removePost(index)
                    }

                    AccessibleText {
                        id: postCountText
                        width: page.width
                        leftPadding: page.margin
                        rightPadding: page.margin
                        anchors.top: postText.bottom
                        textFormat: Text.RichText
                        text: getPostCountText(index, threadPosts.count)
                        visible: (threadPosts.count > 1 || threadCountOffset > 0) && threadAutoNumber

                        function size() {
                            // +1 for newline
                            return visible ? text.length + 1 : 0
                        }

                        function maxSize() {
                            if (!threadAutoNumber)
                                return 0

                            const countText = getPostCountText(page.maxThreadPosts, page.maxThreadPosts)
                            return countText.length + 1
                        }
                    }

                    // Image attachments
                    ImageScroller {
                        property alias images: postItem.images
                        property alias altTexts: postItem.altTexts
                        property alias memeTopTexts: postItem.memeTopTexts
                        property alias memeBottomTexts: postItem.memeBottomTexts

                        id: imageScroller
                        width: page.width
                        anchors.top: postCountText.visible ? postCountText.bottom : postText.bottom
                        horizontalPadding: page.margin
                        requireAltText: page.requireAltText
                        postUtils: page.getPostUtils()
                        editCorrectionMode: page.editCorrectionMode
                        visible: !linkCard.visible && !gifAttachment.visible

                        onReturnFocus: currentPostItem().getPostText().forceActiveFocus()
                    }

                    AccessibleText {
                        id: maxImagesText
                        x: page.margin
                        width: page.width - 2 * page.margin
                        anchors.top: imageScroller.bottom
                        anchors.topMargin: 5
                        font.italic: true
                        text: qsTr(`${postItem.images.length} images (max ${maxImages})`)
                        visible: imageScroller.visible && postItem.images.length > 1
                    }

                    VideoAttachment {
                        property alias video: postItem.video
                        property alias altText: postItem.videoAltText
                        property alias startMs: postItem.videoStartMs
                        property alias endMs: postItem.videoEndMs
                        property alias removeAudio: postItem.videoRemoveAudio
                        property alias newHeight: postItem.videoNewHeight
                        property alias videoIsGif: postItem.videoIsGif

                        id: videoAttachement
                        x: page.margin
                        width: Math.min(height * 1.777, page.width - 2 * page.margin)
                        height: visible ? guiSettings.draftImageHeight : 0
                        anchors.top: maxImagesText.visible ? maxImagesText.bottom : imageScroller.bottom
                        anchors.topMargin: visible ? 10 : 0
                        videoSource: video
                        videoStartMs: startMs
                        videoEndMs: endMs
                        requireAltText: page.requireAltText
                        editCorrectionMode: page.editCorrectionMode
                        visible: Boolean(video) && !linkCard.visible && !linkCard.visible

                        onEdit: editVideo(video, startMs, endMs, removeAudio, newHeight)
                    }

                    // GIF attachment
                    AnimatedImage {
                        property tenorgif gif
                        property alias altText: postItem.gifAltText
                        readonly property int gifWidth: gif ? (gif.smallSize.width > 0 ? gif.smallSize.width : 320) : 1

                        id: gifAttachment
                        x: page.margin
                        width: Math.min(gifWidth, page.width - 2 * page.margin)
                        anchors.top: videoAttachement.bottom
                        anchors.topMargin: !gif.isNull() ? 10 : 0
                        fillMode: Image.PreserveAspectFit
                        source: !gif.isNull() ? gif.smallUrl : ""
                        visible: !gif.isNull()

                        onGifChanged: threadPosts.postList[index].gif = gif

                        Accessible.role: Accessible.StaticText
                        Accessible.name: qsTr("GIF image")

                        function show(gif) {
                            gifAttachment.gif = gif
                            linkCard.hide()
                        }

                        function hide() {
                            gifAttachment.gif = nullGif
                            altText = ""
                        }

                        function hasAltText() {
                            return Boolean(altText)
                        }

                        function editAltText() {
                            let component = guiSettings.createComponent("AltTextEditor.qml")
                            let altPage = component.createObject(page, {
                                imgSource: gif.imageUrl,
                                text: altText })
                            altPage.onAltTextChanged.connect((text) => {
                                altText = text
                                root.popStack()
                            })
                            root.pushStack(altPage)
                        }

                        SkyButton {
                            height: 34
                            flat: gifAttachment.hasAltText()
                            text: gifAttachment.hasAltText() ? qsTr("ALT") : qsTr("+ALT", "add alternative text button")
                            onClicked: gifAttachment.editAltText()
                            Accessible.name: gifAttachment.hasAltText() ? qsTr("edit alt text for GIF") : qsTr("add alt text to GIF")
                        }

                        SvgButton {
                            x: parent.width - width
                            width: 34
                            height: width
                            svg: SvgOutline.close
                            accessibleName: qsTr("remove GIF image")
                            enabled: !editCorrectionMode
                            onClicked: gifAttachment.hide()
                        }

                        BusyIndicator {
                            anchors.centerIn: parent
                            running: gifAttachment.status == Image.Loading
                        }
                    }

                    // Link card attachment
                    LinkCardView {
                        property var card: null
                        property bool linkFixed: false
                        property date nullDate
                        property externalsource nullSource

                        id: linkCard
                        x: page.margin
                        width: page.width - 2 * page.margin
                        height: card ? columnHeight : 0
                        anchors.top: gifAttachment.bottom
                        anchors.topMargin: card ? 10 : 0
                        userDid: postByDid
                        uri: card ? card.link : ""
                        title: card ? card.title : ""
                        description: card ? card.description : ""
                        thumbUrl: card ? card.thumb : ""
                        createdAt: card ? card.createdAt : nullDate
                        updatedAt: card ? card.updatedAt : nullDate
                        readingTime: card ? card.readingTime : 0
                        externalSource: card ? card.source : nullSource
                        associatedProfiles: card ? card.associatedProfiles : []
                        contentVisibility: QEnums.CONTENT_VISIBILITY_SHOW
                        contentWarning: ""
                        uriIsChatJoinLink: card ? skywalker.chat.isJoinLinkUri(card.link) : false
                        visible: card

                        onCardChanged: threadPosts.postList[index].card = card

                        Accessible.role: Accessible.StaticText
                        Accessible.name: getSpeech()

                        function getSpeech() {
                            if (!card)
                                return ""

                            const hostname = new URL(card.link).hostname
                            return qsTr("link card: ") + card.title + "\n\nfrom: " + hostname + "\n\n" + card.description
                        }

                        function show(card) {
                            linkCard.card = card
                            gifAttachment.hide()
                        }

                        function hide() {
                            linkCard.card = null
                            linkCard.linkFixed = false
                        }

                        SvgButton {
                            x: parent.width - width
                            width: 34
                            height: width
                            svg: SvgOutline.close
                            accessibleName: qsTr("remove link card")
                            enabled: !editCorrectionMode
                            onClicked: linkCard.hide()
                        }
                    }

                    // Quote post
                    Rectangle {
                        radius: guiSettings.radius
                        anchors.fill: quoteColumn
                        border.width: 1
                        border.color: guiSettings.borderHighLightColor
                        color: guiSettings.postHighLightColor
                        visible: quoteColumn.visible
                    }
                    QuotePost {
                        id: quoteColumn
                        width: parent.width - 2 * page.margin
                        anchors.top: linkCard.bottom
                        anchors.topMargin: visible ? 5 : 0
                        anchors.horizontalCenter: parent.horizontalCenter
                        userDid: postByDid
                        author: postItem.quoteAuthor
                        postText: postItem.quoteText
                        postDateTime: postItem.quoteDateTime
                        postBackgroundColor: guiSettings.postHighLightColor
                        showCloseButton: postItem.quoteFixed
                        visible: postItem.quoteUri

                        onCloseClicked: {
                            postItem.fixQuoteLink(false)
                            postItem.getPostText().forceActiveFocus()
                        }
                    }

                    // Quote feed
                    Rectangle {
                        radius: guiSettings.radius
                        anchors.fill: quoteFeedColumn
                        border.width: 1
                        border.color: guiSettings.borderHighLightColor
                        color: guiSettings.postHighLightColor
                        visible: quoteFeedColumn.visible
                    }
                    QuoteFeed {
                        id: quoteFeedColumn
                        width: parent.width - 2 * page.margin
                        anchors.top: linkCard.bottom
                        anchors.topMargin: visible ? 5 : 0
                        anchors.horizontalCenter: parent.horizontalCenter
                        userDid: postByDid
                        feed: postItem.quoteFeed
                        showCloseButton: postItem.quoteFixed
                        visible: !postItem.quoteFeed.isNull()

                        onCloseClicked: {
                            postItem.fixQuoteLink(false)
                            postItem.getPostText().forceActiveFocus()
                        }
                    }

                    // Quote list
                    Rectangle {
                        radius: guiSettings.radius
                        anchors.fill: quoteListColumn
                        border.width: 1
                        border.color: guiSettings.borderHighLightColor
                        color: guiSettings.postHighLightColor
                        visible: quoteListColumn.visible
                    }
                    QuoteList {
                        id: quoteListColumn
                        width: parent.width - 2 * page.margin
                        anchors.top: linkCard.bottom
                        anchors.topMargin: visible ? 5 : 0
                        anchors.horizontalCenter: parent.horizontalCenter
                        userDid: postByDid
                        list: postItem.quoteList
                        showCloseButton: postItem.quoteFixed
                        visible: !postItem.quoteList.isNull()

                        onCloseClicked: {
                            postItem.fixQuoteLink(false)
                            postItem.getPostText().forceActiveFocus()
                        }
                    }
                }

                function newComposePostItem() {
                    let component = guiSettings.createComponent("ComposePostItem.qml")
                    return component.createObject(page)
                }

                function copyPostItemsToPostList(copyCount = -1) {
                    const total = copyCount < 0 ? count : copyCount

                    for (let i = 0; i < total; ++i) {
                        let item = itemAt(i)
                        item.copyToPostList()
                    }
                }

                function copyPostListToPostItems() {
                    for (let i = 0; i < count; ++i) {
                        let item = itemAt(i)
                        item.copyFromPostList()
                    }
                }

                function removePost(index) {
                    console.debug("REMOVE POST:", index)

                    if (count === 1) {
                        console.warn("Cannot remove last post")
                        return
                    }

                    let item = itemAt(index)
                    item.images.forEach((value, index, array) => { postUtils.dropPhoto(value); })

                    if (Boolean(item.video))
                        postUtils.dropVideo(item.video)

                    copyPostItemsToPostList()

                    if (index === 0 && openedAsQuotePost) {
                        openedAsQuotePost = false
                    }

                    if (currentPostIndex === count - 1)
                        currentPostIndex -= 1

                    model = 0
                    postList.splice(index, 1)
                    model = postList.length

                    copyPostListToPostItems()
                    moveFocusToCurrent()
                    console.debug("REMOVED POST:", index)
                }

                function addPost(index, text = "", embeddedLinks = [], focus = true, newCursorPosition = -1) {
                    console.debug("ADD POST:", index, "FOCUS:", focus, "CUR:", newCursorPosition)

                    if (count >= maxThreadPosts) {
                        console.warn("Maximum posts reached:", count)
                        return
                    }

                    const postItem = threadPosts.itemAt(currentPostIndex);
                    const oldCursorPosition = postItem.getPostText().cursorPosition
                    const lang = postItem.language

                    copyPostItemsToPostList()
                    model = 0
                    let newItem = newComposePostItem()
                    newItem.language = lang
                    postList.splice(index + 1, 0, newItem)
                    model = postList.length
                    copyPostListToPostItems()

                    if (currentPostIndex === index && focus) {
                        currentPostIndex += 1
                        focusTimer.startAndSetCursor(newCursorPosition)
                    }
                    else {
                        setCursorTimer.startSetCursor(currentPostIndex, oldCursorPosition)
                    }

                    if (text)
                        setPostTextTimer.startSetText(text, embeddedLinks, index + 1, newCursorPosition)

                    console.debug("ADDED POST:", index)
                }

                function enableLargeEditor() {
                    page.largeEditor = true
                    mergePosts(false)
                }

                function disableLargeEditor() {
                    page.largeEditor = false
                    let postText = itemAt(0).getPostText()

                    if (postText.maxGraphemeLengthExceeded()) {
                        threadAutoSplit = true
                        postText.split()
                    }
                }

                function mergePosts(breakOnAttachment = true) {
                    for (let i = 0; i < count; ++i) {
                        let item = itemAt(i)

                        if (breakOnAttachment && item.hasAttachment())
                            continue

                        let postText = item.getPostText()
                        if (postText.text.length === postText.maxLength)
                            continue

                        i = mergePostsAt(i, breakOnAttachment)
                    }
                }

                function mergePostsAt(index, breakOnAttachment) {
                    if (index === count - 1)
                        return index

                    let postText = itemAt(index).getPostText()
                    let text = postText.text
                    let links = postText.embeddedLinks
                    let endIndex = index + 1

                    while (endIndex < count) {
                        let nextPost = itemAt(endIndex)

                        if (breakOnAttachment && nextPost.hasAttachment())
                            break

                        let nextPostText = nextPost.getPostText()
                        let part = textSplitter.joinText(text, links, nextPostText.text, nextPostText.embeddedLinks)
                        text = part.text
                        links = part.embeddedLinks
                        ++endIndex
                    }

                    if (endIndex === index + 1)
                        return index

                    const maxLength = itemAt(endIndex - 1).getPostText().maxLength

                    for (let i = index + 1; i < endIndex; ++i)
                        threadPosts.removePost(index + 1)

                    const parts = textSplitter.splitText(text, links, maxLength, page.minPostSplitLineLengths)
                    let firstPost = threadPosts.itemAt(index).getPostText()
                    firstPost.text = UnicodeFonts.rtrim(parts[0].text)
                    firstPost.setEmbeddedLinks(parts[0].embeddedLinks)

                    for (let j = 1; j < parts.length; ++j) {
                        threadPosts.addPost(index + j - 1, "", [], false)
                        let nextPost = threadPosts.itemAt(index + j).getPostText()
                        nextPost.text = UnicodeFonts.rtrim(parts[j].text)
                        nextPost.setEmbeddedLinks(parts[j].embeddedLinks)
                    }

                    return index + parts.length - 1
                }

                function moveFocusToCurrent() {
                    let postText = currentPostItem().getPostText()
                    postText.cursorPosition = postText.text.length
                    focusTimer.start()
                }
            }
        }

        Rectangle {
            anchors.left: threadColumn.left
            anchors.top: parent.top
            anchors.bottom: threadColumn.bottom
            width: page.margin - 5
            opacity: 0.9
            visible: threadPosts.count > 1

            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: guiSettings.threadStartColor(skywalker.getUserSettings().threadColor)
                }
                GradientStop {
                    position: 1.0
                    color: guiSettings.threadMidColor(skywalker.getUserSettings().threadColor)
                }
            }
        }
    }

    AccessibleText {
        id: draftsLink
        anchors.centerIn: parent
        font.pointSize: guiSettings.scaledFont(9/8)
        textFormat: Text.RichText
        text: qsTr(`<a href=\"drafts\" style=\"color: ${guiSettings.linkColor}\">Drafts</a>`)
        visible: threadPosts.count === 1 && !largeEditor && !hasFullContent() && !replyToPostUri &&
                 !openedAsQuotePost && (draftPosts.hasDrafts || blueskyDraftPosts.hasDrafts) &&
                 editPostData.length === 0
        onLinkActivated: showDraftPosts()

        Accessible.role: Accessible.Link
        Accessible.name: UnicodeFonts.toPlainText(text)
        Accessible.onPressAction: showDraftPosts()
    }

    AccessibleText {
        anchors.top: draftsLink.bottom
        anchors.topMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        font.pointSize: guiSettings.scaledFont(9/8)
        textFormat: Text.RichText
        text: qsTr(`<a href=\"card\" style=\"color: ${guiSettings.linkColor}\">Add anniversary card</a>`)
        visible: isAnniversary && threadPosts.count === 1 && !largeEditor && !hasFullContent() &&
                 !replyToPostUri && !openedAsQuotePost && editPostData.length === 0
        onLinkActivated: addAnniversaryCard()

        Accessible.role: Accessible.Link
        Accessible.name: UnicodeFonts.toPlainText(text)
        Accessible.onPressAction: addAnniversaryCard()
    }

    AccessibleText {
        anchors.centerIn: parent
        width: parent.width - 2 * margin
        font.italic: true
        wrapMode: Text.Wrap
        text: qsTr("In the document editor you can write a long text. When you are done, you switch back to the normal post editor. Your long text will be converted to a thread of posts. From the post editor you can send the full thread.")
        visible: largeEditor && !hasFullContent() && !replyToPostUri && !openedAsQuotePost
    }

    footer: Rectangle {
        id: textFooter
        width: page.width
        height: getFooterHeight() + (keyboardHandler.keyboardVisible ? keyboardHandler.keyboardHeight : 0)
        z: guiSettings.footerZLevel
        color: guiSettings.footerColor

        function getFooterHeight() {
            return guiSettings.footerHeight + (replyToPostUri ? 0 : restrictionRow.height + footerSeparator.height)
        }

        Rectangle {
            id: footerSeparator
            width: parent.width
            height: replyToPostUri ? 0 : 1
            color: guiSettings.separatorColor
            visible: !replyToPostUri
        }

        Rectangle {
            id: restrictionRow
            anchors.top: footerSeparator.top
            width: parent.width
            height: replyToPostUri ? 0 : restrictionText.height + 10
            color: "transparent"
            visible: !replyToPostUri

            Accessible.role: Accessible.Link
            Accessible.name: getRestrictionsSpeech()
            Accessible.onPressAction: page.addReplyRestrictions()

            function getRestrictionsSpeech() {
                const speech = UnicodeFonts.toPlainText(restrictionText.text)
                return qsTr(`${speech}, press to change reply restrictions`)
            }

            SkySvg {
                id: restrictionIcon
                x: 10
                y: height + 3
                width: 20
                height: 20
                color: guiSettings.linkColor
                svg: restrictReply ? SvgOutline.replyRestrictions : SvgOutline.noReplyRestrictions

                Accessible.ignored: true
            }
            AccessibleText {
                id: restrictionText
                y: 5
                anchors.left: restrictionIcon.right
                anchors.right: parent.right
                leftPadding: 5
                color: guiSettings.linkColor
                font.italic: true
                font.pointSize: guiSettings.scaledFont(7/8)
                wrapMode: Text.Wrap
                text: getRestrictionText()

                Accessible.ignored: true

                function getRestrictionText() {
                    const replyRestricionText = getReplyRestrictionText()

                    if (allowQuoting)
                        return replyRestricionText + " " + qsTr("Quoting allowed.")

                    return replyRestricionText + " " + qsTr("Quoting disabled.")
                }

                function getReplyRestrictionText() {
                    if (!restrictReply)
                        return qsTr("Everyone can reply.")

                    let restrictionList = []
                    let allowNames = []

                    if (allowReplyMentioned)
                        allowNames.push(qsTr("mentioned"))
                    if (allowReplyFollower)
                        allowNames.push(qsTr("following"))
                    if (allowReplyFollowing)
                        allowNames.push(qsTr("followed"))

                    if (allowNames.length > 0) {
                        const allowText = guiSettings.toWordSequence(allowNames) + qsTr(" users")
                        restrictionList.push(allowText)
                    }

                    let listNames = []

                    for (let i = 0; i < allowLists.length; ++i) {
                        if (allowLists[i]) {
                            let model = skywalker.getListListModel(restrictionsListModelId)
                            const listView = model.getEntry(allowListIndexes[i])
                            const listName = UnicodeFonts.toCleanedHtml(listView.name)
                            listNames.push(`<b>${listName}</b>`)
                        }
                    }

                    if (listNames.length === 0)
                        allowListNamesFromDraft.forEach((listName) => listNames.push(`<b>${listName}</b>`))

                    if (listNames.length > 0) {
                        const names = guiSettings.toWordSequence(listNames)
                        restrictionList.push(qsTr(`members of ${names}`))
                    }

                    if (restrictionList.length === 0)
                        return qsTr("Replies disabled.")

                    const restrictedListText = guiSettings.toWordSequence(restrictionList)
                    return qsTr(`Only ${restrictedListText} can reply.`)
                }
            }

            SkyMouseArea {
                anchors.fill: parent
                onClicked: page.addReplyRestrictions()
            }
        }

        TextLengthBar {
            anchors.top: restrictionRow.bottom
            textField: currentPostItem() ? currentPostItem().getPostText() : null
        }

        SvgTransparentButton {
            id: addImage
            x: 10
            y: height + 5 + restrictionRow.height + footerSeparator.height
            accessibleName: qsTr("add picture")
            svg: SvgOutline.addImage
            enabled: page.canAddImage()

            onClicked: {
                const pickVideo = page.canAddVideo()
                const maxItems = page.maxImagesToAdd()

                if (maxItems === 0) {
                    console.warn("Cannot add images")
                    return
                }

                if (Qt.platform.os === "android") {
                    postUtils.pickPhoto(pickVideo, maxItems)
                } else {
                    fileDialog.pick(pickVideo)
                }
            }
        }

        SvgTransparentButton {
            id: addCameraPhoto
            x: addImage.x + addImage.width + 3
            y: height + 5 + restrictionRow.height + footerSeparator.height
            accessibleName: qsTr("take photo to add")
            svg: SvgOutline.camera
            enabled: page.canAddImage()
            onClicked: cameraUtils.takePhoto()
        }

        AddGifButton {
            id: addGif
            x: addCameraPhoto.x + addCameraPhoto.width + 3
            y: height + 5 + restrictionRow.height + footerSeparator.height
            enabled: page.canAddGif()

            onSelectedGif: (gif) => currentPostItem().getGifAttachment().show(gif)
        }

        FontComboBox {
            id: fontSelector
            x: addGif.x + addGif.width + 8
            y: 5 + restrictionRow.height + footerSeparator.height + 6
            popup.height: Math.min(page.usableHeight, popup.contentHeight)
            focusPolicy: Qt.NoFocus
        }

        LanguageComboBox {
            id: languageSelector
            allLanguages: languageUtils.languages
            usedLanguages: languageUtils.usedLanguages
            anchors.left: fontSelector.right
            anchors.leftMargin: 10
            y: 5 + restrictionRow.height + footerSeparator.height + 6
            popup.x: Math.max(-x, Math.min(0, page.width - popup.width - x))
            popup.height: Math.min(page.usableHeight, popup.contentHeight)
            currentIndex: find(currentPostLanguage())
            reversedColors: languageUtils.isDefaultPostLanguageSet && currentValue === languageUtils.defaultPostLanguage
            autoDetectColor: currentPostLanguageSource() === QEnums.LANGUAGE_SOURCE_AUTO
            focusPolicy: Qt.NoFocus

            onActivated: (index) => {
                const value = valueAt(index)

                if (currentPostLanguage() === value)
                    return

                currentPostItem().language = value
                currentPostItem().languageSource = QEnums.LANGUAGE_SOURCE_USER
                console.debug("ACTIVATED LANG:", value)

                if (!languageUtils.getDefaultLanguageNoticeSeen()) {
                    guiSettings.notice(page,
                        qsTr("To set this language as default for your posts, you can press and hold the language button for a second."))
                    languageUtils.setDefaultLanguageNoticeSeen(true)
                }
            }

            SkyMouseArea {
                anchors.fill: parent
                onClicked: languageSelector.popup.open()
                onPressAndHold: {
                    if (languageUtils.isDefaultPostLanguageSet && languageSelector.currentValue === languageUtils.defaultPostLanguage)
                        languageUtils.defaultPostLanguage = ""
                    else
                        languageUtils.defaultPostLanguage = languageSelector.currentValue
                }
            }
        }

        Rectangle {
            id: languageMargin
            anchors.left: languageSelector.right
            y: height + 7 + restrictionRow.height + footerSeparator.height
            width: 5
            height: 30
            color: "transparent"
        }

        SvgTransparentButton {
            id: mentionsButton
            anchors.left: languageMargin.right
            anchors.leftMargin: visible ? 3 : 0
            y: height + 7 + restrictionRow.height + footerSeparator.height
            width: visible ? height: 0
            height: 30
            accessibleName: qsTr("copy mentions")
            svg: SvgOutline.atSign
            enabled: profileUtils.unaddedReplyToMentions.length > 0
            visible: profileUtils.replyToMentions.length > 0

            onClicked: page.addReplyToMentions()
        }

        SvgTransparentButton {
            id: linkButton
            anchors.left: mentionsButton.right
            anchors.leftMargin: visible ? 3 : 0
            y: height + 5 + restrictionRow.height + footerSeparator.height
            width: visible ? height: 0
            accessibleName: qsTr("embed link")
            svg: SvgOutline.link
            visible: getCursorInWebLink() >= 0 || getCursorInMention() >= 0 || getCursorInEmbeddedLink() >= 0
            onClicked: {
                if (getCursorInWebLink() >= 0)
                    page.addEmbeddedLink(QEnums.LINK_TYPE_WEB)
                else if (getCursorInEmbeddedLink() >= 0)
                    page.updateEmbeddedLink()
                else if (getCursorInMention() >= 0)
                    page.addEmbeddedLink(QEnums.LINK_TYPE_MENTION)
            }
        }

        SvgTransparentButton {
            id: contentWarningIcon
            anchors.left: linkButton.right
            anchors.leftMargin: visible ? 3 : 0
            y: height + 5 + restrictionRow.height + footerSeparator.height
            accessibleName: qsTr("add content warning")
            svg: hasContentWarning() ? SvgOutline.hideVisibility : SvgOutline.visibility
            visible: hasImageContent()
            onClicked: page.addContentWarning()
        }

        SvgButton {
            id: addPost
            y: 5 + restrictionRow.height + footerSeparator.height
            width: 34
            height: 34
            anchors.rightMargin: 10
            anchors.right: parent.right
            svg: SvgOutline.add
            accessibleName: qsTr("add post")
            enabled: !page.largeEditor && hasFullContent() && threadPosts.count < maxThreadPosts && !editCorrectionMode
            focusPolicy: Qt.NoFocus
            onClicked: {
                Qt.inputMethod.commit()
                threadPosts.addPost(currentPostIndex)
            }
        }
    }

    BusyIndicator {
        id: busyIndicator
        anchors.centerIn: parent
        running: false
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: postButton.isPosting
    }

    ImageFileDialog {
        id: fileDialog
        onImageSelected: (fileUri) => photoPicked(fileUri)
        onVideoSelected: (fileUri) => videoPicked(fileUri)
    }

    CameraUtils {
        id: cameraUtils

        function takePhoto() {
            if (!cameraUtils.checkCameraPermission()) {
                skywalker.showStatusMessage(qsTr("No permission to access camera"), QEnums.STATUS_LEVEL_INFO)
                return
            }

            let component = guiSettings.createComponent("PhotoCamera.qml")
            let camera = component.createObject(page, {})
            camera.onCaptured.connect((fileName) => {
                const source = "file://" + fileName
                page.tmpImages.push(source)
                photoPicked(source)
                root.popStack()
            })
            camera.onClosed.connect(() => { root.popStack() })
            root.pushStack(camera)
        }
    }

    TextSplitter {
        id: textSplitter
    }

    LinkCardReader {
        property list<var> linksToGet: []

        id: linkCardReader
        skywalker: page.skywalker

        onLinkCard: (card) => {
            busyIndicator.running = false
            console.debug("Got card:", card.link, card.title, card.thumb)
            console.debug(card.description)
            linkCardTimer.immediateGetInProgress = false

            let postItem = threadPosts.itemAt(linkCardTimer.postIndex)

            if (postItem) {
                postItem.getLinkCard().show(card)
                let postText = postItem.getPostText()

                if (!postText.cursorInFirstWebLink)
                    postItem.getLinkCard().linkFixed = true
                else
                    postText.cutLinkIfJustAdded(postText.firstWebLink, () => postItem.getLinkCard().linkFixed = true)
            }

            getNextLink()
        }

        onLinkGif: (gif) => {
            busyIndicator.running = false
            console.debug("Got GIF:", gif.url)
            linkCardTimer.immediateGetInProgress = false

            let postItem = threadPosts.itemAt(linkCardTimer.postIndex)

            if (postItem) {
                postItem.getGifAttachment().show(gif)
                let postText = postItem.getPostText()
                postText.cutLinkIfJustAdded(postText.firstWebLink, () => {})
            }
        }

        onLinkCardRichEmbedFailed: (msg) => {
            skywalker.showStatusMessage(qsTr(`Could not get rich card data: ${msg}`), QEnums.STATUS_LEVEL_ERROR)
        }

        onLinkCardFailed: {
            busyIndicator.running = false
            console.debug("Failed to get link card")
            linkCardTimer.immediateGetInProgress = false
            getNextLink()
        }

        function getLink(postIndex, webLink) {
            if (!linkCardTimer.immediateGetInProgress) {
                linkCardTimer.getLinkImmediate(postIndex, webLink)
            }
            else {
                linksToGet.push([postIndex, webLink])
            }
        }

        function getNextLink() {
            if (linksToGet.length > 0) {
                const link = linksToGet.pop()
                getLink(link[0], link[1])
            }
        }
    }

    Timer {
        property int postIndex
        property string webLink
        property bool immediateGetInProgress: false

        id: linkCardTimer
        interval: 1000
        onTriggered: {
            busyIndicator.running = true
            linkCardReader.getLinkCard(webLink)
        }

        function startForLink(postIndex, webLink) {
            if (immediateGetInProgress) {
                console.debug("Immedate get in progress:", webLink)
                return
            }

            linkCardTimer.postIndex = postIndex
            linkCardTimer.webLink = webLink
            start()
        }

        function getLinkImmediate(postIndex, webLink) {
            stop()
            linkCardTimer.postIndex = postIndex
            linkCardTimer.webLink = webLink
            immediateGetInProgress = true
            linkCardReader.getLinkCard(webLink)
        }
    }

    PostUtils {
        property var callbackCanUploadVideo: () => {}
        property var callbackCannotUploadVideo: (error) => {}
        property var callbackCanQuotePost: (canQuote) => {}
        property var callbackCanQuotePostFailed: (error) => {}
        property int deletePostIndex: 0

        id: postUtils
        skywalker: page.skywalker

        // This can only happen just after the ComposePost pages has been created.
        // See WrappedSkywalker::setNonActiveUserDid
        onNonActiveUserSessionExpired: {
            skywalker.showStatusMessage(qsTr("Session expired"), QEnums.STATUS_LEVEL_ERROR)
            page.closed()
        }

        function setThreadGateOnPost(uri, cid) {
            const restrictionListUris = page.getReplyRestrictionListUris()
            const allowNobody = !page.allowReplyMentioned && !page.allowReplyFollower && !page.allowReplyFollowing && restrictionListUris.length === 0
            postUtils.addThreadgate(uri, cid, page.allowReplyMentioned, page.allowReplyFollower, page.allowReplyFollowing, restrictionListUris, allowNobody, [])
        }

        onPostOk: (uri, cid) => {
            postedUris.push(uri)

            if (!page.allowQuoting)
                postUtils.addPostgate(uri, true, [])

            if (page.sendingThreadPost > -1)
                sendNextThreadPost(uri, cid)
            else if (page.restrictReply)
                setThreadGateOnPost(uri, cid)
            else
                postDone()
        }

        onPostFailed: (error) => page.postFailed(error)
        onPostProgress: (msg) => page.postProgress(msg)

        onPostUpdateOk: (uri, cid) => {
            const firstPost = editPostData[0]

            console.debug("Post updated:", uri, cid)
            console.debug("Orig post   :", firstPost.uri, firstPost.cid)

            // Do not add post to postedUri. This is an update. We do not
            // want to do delete the post on a later failure.

            if (page.allowQuoting !== !firstPost.embeddingDisabled) {
                if (!page.allowQuoting)
                    postUtils.addPostgate(uri, true, [])
                else
                    postUtils.undoPostgate(uri)
            }

            // NOTE: the CID is used to identify posts inside the post feed model.
            // The CID changes when the post got edited. PostUtils::continueUpdatePost
            // has updated the old CID to the new CID.
            if (page.restrictReply !== firstPost.restrictReplies) {
                if (page.restrictReply)
                    setThreadGateOnPost(uri, cid)
                else
                    postUtils.undoThreadgateByPostUri(uri, cid)
            } else if (page.restrictReply) {
                if (page.allowReplyMentioned !== firstPost.allowMention ||
                    page.allowReplyFollower !== firstPost.allowFollower ||
                    page.allowReplyFollowing !== firstPost.allowFollowing ||
                    page.getReplyRestrictionListUris() !== firstPost.allowLists)
                {
                    setThreadGateOnPost(uri, cid)
                }
            } else {
                postDone()
            }
        }

        onPostUpdateFailed: (error) => page.postFailed(error)
        onPostUpdateProgress: (msg) => page.postProgress(msg)

        function nextPostAction() {
            if (page.sendingThreadPost > -1)
                sendNextThreadPost(threadFirstPostUri, threadFirstPostCid)
            else
                postDone()
        }

        onThreadgateOk: {
            threadGateCreated = true
            nextPostAction()
        }

        onThreadgateFailed: (error) => page.postFailed(error)

        onUndoThreadgateOk: {
            threadGateCreated = false
            nextPostAction()
        }

        onUndoThreadgateFailed: (error) => page.postFailed(error)

        onPostgateFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        onUndoPostgateFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

        onPhotoPicked: (imgSource, gifTempFileName) => {
            page.photoPicked(imgSource, gifTempFileName)
            currentPostItem().getPostText().forceActiveFocus()
        }

        onVideoPicked: (videoUrl) => {
            if (!canAddVideo()) {
                console.debug("Cannot add video")
                currentPostItem().getPostText().forceActiveFocus()
                return
            }

            editVideo(videoUrl)
        }

        onVideoPickedFailed: (error) => {
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
            currentPostItem().getPostText().forceActiveFocus()
        }

        onPhotoPickFailed: (error) => {
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
            currentPostItem().getPostText().forceActiveFocus()
        }

        onPhotoPickCanceled: {
            currentPostItem().getPostText().forceActiveFocus()
        }

        onQuotePost: (uri, cid, text, author, timestamp) => { // qmllint disable signal-handler-parameters
            let postItem = currentPostItem()
            let postText = postItem.getPostText()

            if (!postText.firstPostLink)
                return

            postItem.quoteList = page.nullList
            postItem.quoteFeed = page.nullFeed
            postItem.quoteUri = uri
            postItem.quoteCid = cid
            postItem.quoteText = text
            postItem.quoteAuthor = author
            postItem.quoteDateTime = timestamp

            if (!postText.cursorInFirstPostLink)
                postItem.fixQuoteLink(true)
            else
                postText.cutLinkIfJustAdded(postText.firstPostLink, () => postItem.fixQuoteLink(true))
        }

        onQuoteFeed: (feed) => { // qmllint disable signal-handler-parameters
            let postItem = currentPostItem()
            let postText = postItem.getPostText()

            if (!postText.firstFeedLink)
                return

            if (postText.firstPostLink)
                return

            postItem.quoteList = page.nullList
            postItem.quoteFeed = feed

            if (!postText.cursorInFirstFeedLink)
                postItem.fixQuoteLink(true)
            else
                postText.cutLinkIfJustAdded(postText.firstFeedLink, () => postItem.fixQuoteLink(true))
        }

        onQuoteList: (list) => { // qmllint disable signal-handler-parameters
            let postItem = currentPostItem()
            let postText = postItem.getPostText()

            if (!postText.firstListLink)
                return

            if (postText.firstPostLink || postText.firstFeedLink)
                return

            postItem.quoteList = list

            if (!postText.cursorInFirstListLink)
                postItem.fixQuoteLink(true)
            else
                postText.cutLinkIfJustAdded(postText.firstListLink, () => postItem.fixQuoteLink(true))
        }

        onVideoUploadLimits: (limits) => { // qmllint disable signal-handler-parameters
            busyIndicator.running = false
            showVideoUploadLimits(limits)
        }

        function checkVideoLimits(cbOk, cbFailed) {
            callbackCanUploadVideo = cbOk
            callbackCannotUploadVideo = cbFailed
            checkVideoUploadLimits()
        }

        onCheckVideoLimitsOk: { // qmllint disable signal-handler-parameters
            callbackCanUploadVideo() // qmllint disable use-proper-function
            callbackCanUploadVideo = () => {}
            callbackCannotUploadVideo = (error) => {}
        }

        onCheckVideoLimitsFailed: (error) => {
            callbackCannotUploadVideo(error) // qmllint disable use-proper-function
            callbackCanUploadVideo = () => {}
            callbackCannotUploadVideo = (error) => {}
        }

        function checkCanQuotePost(uri, cbOk, cbFailed) {
            callbackCanQuotePost = cbOk
            callbackCanQuotePostFailed = cbFailed
            canQuotePost(uri)
        }

        onCanQuotePostOk: (uri, canQuote) => {
            callbackCanQuotePost(canQuote)
            callbackCanQuotePost = (canQuote) => {}
            callbackCanQuotePostFailed = (error) => {}
        }

        onCanQuotePostFailed: (uri, error) => {
            callbackCanQuotePostFailed(error)
            callbackCanQuotePost = (canQuote) => {}
            callbackCanQuotePostFailed = (error) => {}
        }

        onLanguageIdentified: (languageCode, postIndex) => {
            let postItem = threadPosts.itemAt(postIndex)

            if (postItem && postItem.languageSource !== QEnums.LANGUAGE_SOURCE_USER && postItem.language !== languageCode) {
                postItem.language = languageCode

                // Trigger language source state change.
                if (postItem.languageSource === QEnums.LANGUAGE_SOURCE_AUTO)
                    postItem.languageSource = QEnums.LANGUAGE_SOURCE_NONE

                postItem.languageSource = QEnums.LANGUAGE_SOURCE_AUTO
            }
        }

        function deleteEditedPosts() {
            if (editCorrectionMode || deletePostIndex >= page.editPostData.length) {
                console.debug("No edited posts to delete")
                skywalker.clearStatusMessage()
                finish()
                return
            }

            console.debug("Delete edited post:", deletePostIndex)
            skywalker.showStatusMessage(qsTr(`Deleting post #${deletePostIndex + 1}`), QEnums.STATUS_LEVEL_INFO, 60)
            const postData = page.editPostData[deletePostIndex]
            deletePost(postData.uri, postData.cid)
        }

        onPostDeletedOk: {
            ++deletePostIndex
            deleteEditedPosts()
        }

        onPostDeletedFailed: (msg) => {
            skywalker.showStatusMessage(qsTr("Failed to delete post: ") + msg, QEnums.STATUS_LEVEL_ERROR)
            finish()
        }
    }

    Timer {
        property string prevText: ""

        id: languageIdentificationTimer
        interval: 500

        onTriggered: {
            let postItem = currentPostItem()

            if (!postItem)
                return

            if (postItem.langaugeSource === QEnums.LANGUAGE_SOURCE_USER)
                return

            let postText = postItem.getPostText()
            const text = postText.textWithoutLinks.trim().slice(0, maxLanguageIdentificationLength)

            if (text !== prevText) {
                prevText = text
                postUtils.identifyLanguage(prevText, currentPostIndex)
            }
        }

        function reset() {
            stop()
            prevText = ""
        }
    }

    ProfileUtils {
        property list<string> replyToMentions: []
        property list<string> unaddedReplyToMentions: getUnaddedReplyToMentions()

        id: profileUtils
        skywalker: page.skywalker

        onBasicProfileOk: (profile) => {
            if (!replyToMentions.includes(profile.handle)) {
                console.debug("Got mention:", profile.handle)
                replyToMentions.push(profile.handle)
            }
        }

        function getUnaddedReplyToMentions() {
            const postItem = currentPostItem()

            if (!postItem)
                return []

            const postMentionLinks = postItem.getPostText().mentions
            let postMentions = []

            for (const link of postMentionLinks)
                postMentions.push(link.link.slice(1)) // slice off @

            console.debug("POST MENTIONS:", postMentions)
            return replyToMentions.filter((m) => !postMentions.includes(m))
        }
    }

    GraphUtils {
        id: graphUtils
        skywalker: page.skywalker // qmllint disable missing-type

        onCachedList: getListNamesFromDraft()
    }

    VideoUtils {
        property var callbackOk: (videoSource, width, height, durationMs) => {}
        property var callbackFailed: (error) => {}

        id: videoUtils

        onTranscodingOk: (inputFileName, outputFileName, outputWidth, outputHeight, durationMs) => {
            const source = "file://" + outputFileName
            page.tmpVideos.push(source)
            callbackOk(source, outputWidth, outputHeight, durationMs) // qmllint disable use-proper-function
            callbackOk = (videoSource, width, height) => {}
            callbackFailed = (error) => {}
        }

        onTranscodingFailed: (inputFileName, error) => {
            callbackFailed(error) // qmllint disable use-proper-function
            callbackOk = (videoSource, width, height, durationMs) => {}
            callbackFailed = (error) => {}
        }

        function transcode(videoSource, newHeight, startMs, endMs, removeAudio, isGif, cbOk, cbFailed) {
            callbackOk = cbOk
            callbackFailed = cbFailed
            const fileName = videoSource.slice(7)
            transcodeVideo(fileName, newHeight, startMs, endMs, removeAudio)
            postProgress(isGif ? qsTr("Transcoding GIF") : qsTr("Transcoding video"))
        }
    }

    GifToVideoConverter {
        property var progressDialog

        id: gifToVideoConverter

        onConversionOk: (videoFileName) => {
            progressDialog.close()
            page.tmpVideos.push("file://" + videoFileName)
            autoEditGif(`file://${videoFileName}`)
        }

        onConversionFailed: (error) => {
            progressDialog.close()
            skywalker.showStatusMessage(qsTr(`GIF conversion failed: ${error}`), QEnums.STATUS_LEVEL_ERROR)
        }

        onConversionProgress: (progress) => {
            if (progressDialog)
                progressDialog.setProgress(progress)
        }

        function start(gifFileName) {
            progressDialog = guiSettings.showProgress(page, qsTr("Processing GIF"), () => doCancel())
            gifToVideoConverter.convert(gifFileName)
        }

        function doCancel() {
            gifToVideoConverter.cancel()
            let postItem = currentPostItem()

            if (postItem)
                postItem.getPostText().forceActiveFocus()
        }
    }

    SkyDraftPosts {
        id: draftPosts
        skywalker: page.skywalker
        storageType: DraftPosts.STORAGE_FILE

        onDraftSaved: page.closed()
    }

    SkyDraftPosts {
        id: blueskyDraftPosts
        skywalker: page.skywalker
        storageType: DraftPosts.STORAGE_BLUESKY

        onDraftSaved: page.closed()
    }

    LanguageUtils {
        id: languageUtils
        skywalker: page.skywalker
    }

    Tenor {
        id: tenor
        skywalker: page.skywalker
    }

    Klipy {
        id: klipy
        skywalker: page.skywalker
    }

    MemeMaker {
        id: memeMaker
    }

    function setPostText(text, embeddedLinks, index, cursorPosition = -1) {
        let postText = threadPosts.itemAt(index).getPostText()

        if (cursorPosition > -1)
            setCursorTimer.startSetCursor(index, cursorPosition)

        postText.suppressTextUpdates = true
        postText.text = text
        postText.suppressTextUpdates = false

        postText.setEmbeddedLinks(embeddedLinks)
        postText.textUpdated()
    }

    Timer {
        property string text
        property list<namedlink> embeddedLinks
        property int index
        property int cursorPosition

        id: setPostTextTimer
        interval: 0
        onTriggered: {
            setPostText(text, embeddedLinks, index, cursorPosition)
        }

        function startSetText(text, embeddedLinks, index, cursorPosition = -1) {
            setPostTextTimer.text = text
            setPostTextTimer.embeddedLinks = embeddedLinks
            setPostTextTimer.index = index
            setPostTextTimer.cursorPosition = cursorPosition
            start()
        }
    }

    Timer {
        property int index
        property int cursorPosition

        id: setCursorTimer
        interval: 0
        onTriggered: {
            let postText = threadPosts.itemAt(index).getPostText()
            postText.cursorPosition = cursorPosition
            postText.forceActiveFocus()
        }

        function startSetCursor(index, cursorPosition) {
            setCursorTimer.index = index
            setCursorTimer.cursorPosition = cursorPosition
            start()
        }
    }

    // Async cursor positioning
    Timer {
        property int cursorPosition: -1

        id: focusTimer
        interval: 10
        onTriggered: {
            let postText = currentPostItem().getPostText()

            if (cursorPosition >= 0)
                postText.cursorPosition = cursorPosition
            else if (!postText.text.startsWith("\n#") && !postText.text.startsWith("\n$")) // hashtag/cashtag post
                postText.cursorPosition = postText.text.length

            if (Boolean(page.initialVideo)) {
                if (page.initialVideoIsGif)
                    autoEditGif(page.initialVideo)
                else
                    editVideo(page.initialVideo)
            }
            else {
                console.log("Focus:", postText.cursorPosition)
                postText.ensureVisible(Qt.rect(0, 0, postText.width, postText.height))
                postText.forceActiveFocus()
            }

            cursorPosition = -1
        }

        function startAndSetCursor(cursorPosition = -1) {
            focusTimer.cursorPosition = cursorPosition
            start()
        }
    }


    function getPostUtils() {
        return postUtils
    }

    function currentPostItem() {
        // Checking threadPosts.count here makes this function re-evaluate when count changes
        if (threadPosts.count === 0)
            console.debug("No thread posts available yet")

        return threadPosts.itemAt(currentPostIndex)
    }

    function postFailed(error) {
        skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

        // Delete posts already posted (in a thread, or on failed thread gate creation)
        postUtils.batchDeletePosts(postedUris)

        // Clear all state so user can try to post again
        sendingThreadPost = -1
        threadRootUri = ""
        threadRootCid = ""
        threadFirstPostUri = ""
        threadFirstPostCid = ""
        threadGateCreated = false
        postedUris = []

        postButton.isPosting = false
    }

    function postProgress(msg) {
        if (sendingThreadPost < 0)
            skywalker.showStatusMessage(msg, QEnums.STATUS_LEVEL_INFO, 300)
        else
            skywalker.showStatusMessage(qsTr(`Post ${(sendingThreadPost + 1)}: ${msg}`), QEnums.STATUS_LEVEL_INFO, 300)
    }

    function checkAltText() {
        if (!requireAltText)
            return true

        for (let postIndex = 0; postIndex < threadPosts.count; ++postIndex) {
            const postItem = threadPosts.itemAt(postIndex)

            if (Boolean(postItem.video) && !Boolean(postItem.videoAltText))
                return false

            for (let i = 0; i < postItem.images.length; ++i) {
                if (i >= postItem.altTexts.length || postItem.altTexts[i].length === 0)
                    return false
            }
        }

        return true
    }

    // "file://" or "image://" source
    function photoPicked(source, gifTempFileName = "", altText = "") {
        if (!canAddImage()) {
            console.debug("Cannot add photo:", source)
            return
        }

        if (gifTempFileName)
            page.tmpVideos.push("file://" + gifTempFileName)

        if (!canAddVideo()) {
            photoPickedContinued(source, altText)
            return
        }

        let gifFileName = gifTempFileName

        if (source.startsWith("file://") && source.endsWith(".gif"))
            gifFileName = source.slice(7)

        if (!gifFileName) {
            photoPickedContinued(source, altText)
            return
        }

        gifToVideoConverter.start(gifFileName)
    }

    function photoPickedContinued(source, altText = "") {
        console.debug("IMAGE:", source)
        let postItem = currentPostItem()

        if (!postItem)
            return

        postItem.altTexts.push(altText)
        postItem.images.push(source)
        postItem.memeTopTexts.push("")
        postItem.memeBottomTexts.push("")
        let scrollBar = postItem.getImageScroller().ScrollBar.horizontal
        scrollBar.position = 1.0 - scrollBar.size
        postItem.getPostText().forceActiveFocus()
    }

    function videoPicked(source, isGif = false, altText = "") {
        console.debug("VIDEO:", source, "isGif:", isGif)

        if (!canAddVideo()) {
            console.debug("Cannot add video:", source)
            return
        }

        let postItem = currentPostItem()

        if (!postItem)
            return

        postItem.video = source
        postItem.videoIsGif = isGif
        postItem.videoAltText = altText
    }

    function addSharedText(text) {
        if (text) {
            let postItem = currentPostItem()

            if (!postItem)
                return

            postItem.getPostText().append(text)
        }
    }

    function addSharedPhoto(source, text) {
        console.debug("Add shared photo:", source)
        let postItem = currentPostItem()

        if (!postItem)
            return

        if (!canAddImage()) {
            skywalker.showStatusMessage(qsTr("Cannot add an image to this post."), QEnums.STATUS_LEVEL_INFO, 30)
            postUtils.dropPhoto(source)
            return
        }

        photoPicked(source)
        addSharedText(text)
    }

    function addSharedVideo(source, text, isGif) {
        let postItem = currentPostItem()

        if (!postItem)
            return

        if (!canAddVideo()) {
            skywalker.showStatusMessage(qsTr("Cannot add video to this post."), QEnums.STATUS_LEVEL_INFO, 30)
            postUtils.dropVideo(source)
            return
        }

        addSharedText(text)

        if (isGif)
            autoEditGif(source)
        else
            editVideo(source)
    }

    function addReplyToMentions() {
        let mentionText = ""

        // Add space at end of mention to avoid author typeahead search to popup
        for (const mention of profileUtils.unaddedReplyToMentions)
            mentionText += `@${mention} `

        addSharedText(mentionText)
    }

    function postDone() {
        skywalker.clearStatusMessage()
        postUtils.deleteEditedPosts()
    }

    function finish() {
        page.closed()
    }

    function checkMisleadingEmbeddedLinks()
    {
        for (let i = 0; i < threadPosts.count; ++ i) {
            const postItem = threadPosts.itemAt(i)

            if (!postItem.getPostText().checkMisleadingEmbeddedLinks())
                return false
        }

        return true
    }

    function postsAreValid() {
        for (let i = 0; i < threadPosts.count; ++ i) {
            const postItem = threadPosts.itemAt(i)

            if (!postItem.isValid())
                return false
        }

        return true
    }

    function hasFullContent() {
        for (let i = 0; i < threadPosts.count; ++ i) {
            const postItem = threadPosts.itemAt(i)

            if (!postItem.hasContent())
                return false
        }

        return threadPosts.count > 0
    }

    function hasPartialContent() {
        for (let i = 0; i < threadPosts.count; ++ i) {
            const postItem = threadPosts.itemAt(i)

            if (postItem.hasContent())
                return true
        }

        return false
    }

    function canSwitchToLargeEditor() {
        for (let i = 1; i < threadPosts.count; ++ i) {
            const postItem = threadPosts.itemAt(i)

            if (postItem.hasAttachment())
                return false
        }

        return true
    }

    function cancel() {
        if (!hasPartialContent()) {
            page.closed()
            return
        }

        if (page.largeEditor) {
            guiSettings.askYesNoQuestion(
                    page,
                    qsTr("Do you want to go back to the post editor?"),
                    () => toggleEditMode())
            return
        }

        if (!root.isActiveUser(page.postByDid) || editCorrectionMode) {
            // Saving a post as draft not supported for non-active users
            // No need to save draft when making only text corrections. The original post
            // is already posted.
            guiSettings.askYesNoQuestion(
                    page,
                    editCorrectionMode ? qsTr("Do you want to discard your changes?") : qsTr("Do you want to to discard your post?"),
                    () => page.closed())
        }
        else if (draftPosts.canSaveDraft()) {
            guiSettings.askDiscardSaveQuestion(
                    page,
                    qsTr("Do you want to discard your post or save it as draft?"),
                    () => page.closed(),
                    (storageType) => page.saveDraftPost(storageType))
        }
        else {
            guiSettings.askYesNoQuestion(
                    page,
                    qsTr("Do you want to to discard your post?<br>You cannot save more drafts."),
                    () => page.closed())
        }
    }

    function getPostCountText(postIndex, postCount) {
        return `${UnicodeFonts.toCleanedHtml(threadPrefix)}${(postIndex + threadCountOffset + 1)}/${postCount + threadCountOffset}`
    }

    function editThreadPrefix() {
        let component = guiSettings.createComponent("EditThreadPrefix.qml")
        let dialog = component.createObject(page, { prefix: threadPrefix })

        dialog.onAccepted.connect(() => {
            skywalker.getUserSettings().threadPrefix = dialog.getPrefix()
            dialog.close()
        })

        dialog.onRejected.connect(() => dialog.close())
        dialog.open()
    }

    function getImagesToSend(postItem) {
        let images = []

        for (let i = 0; i < postItem.images.length; ++i) {
            if (postItem.imageHasMeme(i)) {
                if (!memeMaker.setOrigImage(postItem.images[i])) {
                    console.warn("Cannot load image:", postItem.images[i])
                    images.push(postItem.images[i])
                    continue
                }

                memeMaker.topText = postItem.memeTopTexts[i]
                memeMaker.bottomText = postItem.memeBottomTexts[i]
                images.push(memeMaker.memeImgSource)
                page.tmpImages.push(memeMaker.memeImgSource)
                memeMaker.releaseMemeOwnership()
            }
            else {
                images.push(postItem.images[i])
            }
        }

        return images
    }

    function sendSinglePost(postItem, parentUri, parentCid, rootUri, rootCid, postIndex, postCount) {
        const qUri = postItem.getQuoteUri()

        // NOTE: quote uri can be a post, feed, list or starter pack uri
        if (Boolean(qUri) && postUtils.isPostUri(qUri)) {
            postUtils.checkCanQuotePost(qUri,
                (canQuote) => {
                    if (canQuote)
                        continueSendSinglePost(postItem, parentUri, parentCid, rootUri, rootCid, postIndex, postCount)
                    else
                        postFailed(qsTr("Author does not allow post to be quoted."))
                },
                (error) => {
                    postFailed(error)
                }
            )
        }
        else {
            continueSendSinglePost(postItem, parentUri, parentCid, rootUri, rootCid, postIndex, postCount)
        }
    }

    function continueSendSinglePost(postItem, parentUri, parentCid, rootUri, rootCid, postIndex, postCount) {
        const qUri = postItem.getQuoteUri()
        const qCid = postItem.getQuoteCid()
        const labels = postItem.getContentLabels()

        const postFeedContext = postIndex === 0 ?
                postUtils.makePostFeedContext(replyFeedDid, replyFeedContext, quoteFeedDid, quoteFeedContext) :
                postUtils.makePostFeedContext()

        let postText = postItem.text

        if (threadAutoNumber && (postCount > 1 || threadCountOffset > 0))
            postText += `\n${getPostCountText(postIndex, postCount)}`

        if (editCorrectionMode && editPostData.length > 0) {
            const altTexts = postItem.videoAltText ? [postItem.videoAltText] : postItem.altTexts
            postUtils.updatePost(editPostData[0].uri, editPostData[0].cid, postText, altTexts,
                                 postItem.embeddedLinks, labels, postItem.language)
        } else if (postItem.card) {
            postUtils.post(postText,
                           postItem.card,
                           parentUri, parentCid,
                           rootUri, rootCid,
                           qUri, qCid,
                           postItem.embeddedLinks,
                           labels, postItem.language,
                           postFeedContext)
        } else if (!postItem.gif.isNull() && (postItem.gif.getGifProvider() !== QEnums.GIF_PROVIDER_GIPHY || !postItem.gif.mp4Url)) {
            let attribution = ""

            switch (postItem.gif.getGifProvider()) {
            case QEnums.GIF_PROVIDER_TENOR:
                tenor.registerShare(postItem.gif)
                attribution = "via Tenor"
                break
            case QEnums.GIF_PROVIDER_KLIPY:
                klipy.registerShare(postItem.gif)
                attribution = "Powered by KLIPY"
                break
            case QEnums.GIF_PROVIDER_GIPHY:
                attribution = "Powered by Giphy"
                break
            }

            // HACK: Prefix "Alt: " is used to indicate an ALT-text
            const description = postItem.gifAltText ? `Alt: ${postItem.gifAltText}` :
                      qsTr("This GIF has been posted from Skywalker for Android. " +
                           "Get Skywalker from Google Play.") +
                           (`<br>Bluesky: ${guiSettings.skywalkerHandle}`)

            const gifAttachment = threadPosts.itemAt(postIndex).getGifAttachment()
            const gifSourceSize = gifAttachment.sourceSize

            let gifCard = linkCardReader.makeLinkCard(
                    postItem.gif.getUrlForPosting(gifSourceSize),
                    `${postItem.gif.description} (${attribution})\nPosted from Skywalker ${guiSettings.skywalkerHandle}`,
                    description,
                    postItem.gif.imageUrl)

            postUtils.post(postText, gifCard,
                           parentUri, parentCid,
                           rootUri, rootCid,
                           qUri, qCid,
                           postItem.embeddedLinks,
                           labels, postItem.language,
                           postFeedContext)
        } else if (!postItem.gif.isNull() && postItem.gif.getGifProvider() === QEnums.GIF_PROVIDER_GIPHY && postItem.gif.mp4Url) {
            const altText = postItem.gifAltText ? postItem.gifAltText : postItem.gif.description

            // Upload Giphy GIF as MP4
            postUtils.checkVideoLimits(
                () => postUtils.postVideo(postText, postItem.gif.mp4Url,
                        true, /* isGif */
                        altText,
                        postItem.gif.size.width, postItem.gif.size.height,
                        -1, /* duration ms */
                        parentUri, parentCid,
                        rootUri, rootCid,
                        qUri, qCid,
                        postItem.embeddedLinks,
                        labels, postItem.language,
                        postFeedContext),
                (error) => postFailed(error))
        } else if (Boolean(postItem.video)) {
            postUtils.checkVideoLimits(
                () => videoUtils.transcode(postItem.video, postItem.videoNewHeight,
                        postItem.videoStartMs, postItem.videoEndMs, postItem.videoRemoveAudio, postItem.videoIsGif,
                        (transcodedVideo, videoWidth, videoHeight, videoDurationMs) => {
                            postUtils.postVideo(postText, transcodedVideo,
                                postItem.videoIsGif,
                                postItem.videoAltText,
                                videoWidth, videoHeight,
                                videoDurationMs,
                                parentUri, parentCid,
                                rootUri, rootCid,
                                qUri, qCid,
                                postItem.embeddedLinks,
                                labels, postItem.language,
                                postFeedContext) },
                        (error) => postFailed(error)),
                (error) => postFailed(error))
        } else {
            const images = getImagesToSend(postItem)
            postUtils.post(postText, images, postItem.altTexts,
                           parentUri, parentCid,
                           rootUri, rootCid,
                           qUri, qCid,
                           postItem.embeddedLinks,
                           labels, postItem.language,
                           postFeedContext);
        }

        postUtils.cacheTags(postItem.text)
        languageUtils.addUsedPostLanguage(postItem.language)
    }

    function sendThreadPosts(postIndex, parentUri, parentCid, rootUri, rootCid) {
        if (postIndex >= threadPosts.postList.length) {
            console.debug("Done posting thread")
            postDone()
            return
        }

        console.debug(`Send thread post ${postIndex}`)
        sendingThreadPost = postIndex
        let postItem = threadPosts.postList[postIndex]
        sendSinglePost(postItem, parentUri, parentCid, rootUri, rootCid, postIndex, threadPosts.count)
    }

    function sendNextThreadPost(prevUri, prevCid) {
        if (sendingThreadPost === 0) {
            threadFirstPostUri = prevUri
            threadFirstPostCid = prevCid

            if (restrictReply && !threadGateCreated) {
                const restrictionListUris = getReplyRestrictionListUris()
                const allowNobody = !allowReplyMentioned && !allowReplyFollower && !allowReplyFollowing && restrictionListUris.length === 0
                postUtils.addThreadgate(prevUri, prevCid, allowReplyMentioned, allowReplyFollower, allowReplyFollowing,
                                        restrictionListUris, allowNobody, [])
                return
            }

            if (replyRootPostUri) {
                threadRootUri = replyRootPostUri
                threadRootCid = replyRootPostCid
            }
            else if (replyToPostUri) {
                threadRootUri = replyToPostUri
                threadRootCid = replyToPostCid
            }
            else {
                threadRootUri = prevUri
                threadRootCid = prevCid
            }
        }

        sendThreadPosts(sendingThreadPost + 1, prevUri, prevCid, threadRootUri, threadRootCid)
    }

    function saveDraftPost(storageType) {
        threadPosts.copyPostItemsToPostList()
        const postItem = threadPosts.postList[0]
        const qUri = postItem.getQuoteUri()
        const qCid = postItem.getQuoteCid()
        const labels = postItem.getContentLabels()

        const draft = draftPosts.createDraft(
                        postItem.text,
                        postItem.embeddedLinks,
                        postItem.images, postItem.altTexts,
                        postItem.memeTopTexts, postItem.memeBottomTexts,
                        postItem.video, postItem.videoIsGif, postItem.videoAltText,
                        postItem.videoStartMs, postItem.videoEndMs, postItem.videoNewHeight,
                        postItem.videoRemoveAudio,
                        replyToPostUri, replyToPostCid,
                        replyRootPostUri, replyRootPostCid,
                        replyToAuthor, UnicodeFonts.toPlainText(replyToPostText),
                        replyToPostDateTime,
                        qUri, qCid, postItem.quoteAuthor, UnicodeFonts.toPlainText(postItem.quoteText),
                        postItem.quoteDateTime, postItem.quoteFixed,
                        postItem.quoteFeed, postItem.quoteList,
                        postItem.gif, postItem.gifAltText,
                        postItem.card, labels, postItem.language,
                        restrictReply, allowReplyMentioned, allowReplyFollower, allowReplyFollowing,
                        getReplyRestrictionListUris(), !allowQuoting)

        let draftItemList = []

        for (let i = 1; i < threadPosts.postList.length; ++i) {
            const threadItem = threadPosts.postList[i]
            const qUriItem = threadItem.getQuoteUri()
            const qCidItem = threadItem.getQuoteCid()
            const labelsItem = threadItem.getContentLabels()

            const draftItem = draftPosts.createDraft(
                                threadItem.text,
                                threadItem.embeddedLinks,
                                threadItem.images, threadItem.altTexts,
                                threadItem.memeTopTexts, threadItem.memeBottomTexts,
                                threadItem.video, threadItem.videoIsGif, threadItem.videoAltText,
                                threadItem.videoStartMs, threadItem.videoEndMs, threadItem.videoNewHeight,
                                threadItem.videoRemoveAudio,
                                "", "",
                                "", "",
                                nullAuthor, "",
                                new Date(),
                                qUriItem, qCidItem, threadItem.quoteAuthor, UnicodeFonts.toPlainText(threadItem.quoteText),
                                threadItem.quoteDateTime, threadItem.quoteFixed,
                                threadItem.quoteFeed, threadItem.quoteList,
                                threadItem.gif, threadItem.gifAltText,
                                threadItem.card, labelsItem, threadItem.language,
                                false, false, false, false,
                                [], false)

            draftItemList.push(draftItem)
            postUtils.cacheTags(threadItem.text)
            languageUtils.addUsedPostLanguage(threadItem.language)
        }

        switch (storageType) {
        case DraftPosts.STORAGE_FILE:
            draftPosts.saveDraftPost(draft, draftItemList)
            break
        case DraftPosts.STORAGE_BLUESKY:
            blueskyDraftPosts.saveDraftPost(draft, draftItemList)
            break
        default:
            console.warn("Unknown storage type", storageType)
            break
        }

        postUtils.cacheTags(postItem.text)
        languageUtils.addUsedPostLanguage(postItem.language)
    }

    function showDraftPosts() {
        let component = guiSettings.createComponent("DraftPostsPage.qml")
        let draftsPage = component.createObject(page, {
                localDraftPosts: draftPosts,
                blueskyDraftPosts: blueskyDraftPosts
        })
        draftsPage.onClosed.connect(() => root.popStack())
        draftsPage.onLocalSelected.connect((index) => {
            const draftDataList = draftPosts.getDraftPostData(index)
            setDraftPost(draftDataList)
            draftPosts.removeDraftPost(index)
            root.popStack()
        })
        draftsPage.onBlueskySelected.connect((index) => {
            const mediaWarning = blueskyDraftPosts.getMediaStorageWarning(index)

            if (mediaWarning) {
                guiSettings.noticeOkCancel(
                    draftsPage,
                    qsTr(`You will lose: ${mediaWarning}`),
                    () => {
                        openBlueskyDraft(index)
                        root.popStack()
                    })
            } else {
                openBlueskyDraft(index)
                root.popStack()
            }
        })
        draftsPage.onLocalDeleted.connect((index) => draftPosts.deleteDraft(index))
        draftsPage.onBlueskyDeleted.connect((index) => blueskyDraftPosts.deleteDraft(index))

        root.pushStack(draftsPage)
    }

    function openBlueskyDraft(index) {
        const draftDataList = blueskyDraftPosts.getDraftPostData(index)
        setDraftPost(draftDataList)
        blueskyDraftPosts.removeDraftPost(index)
    }

    function addAnniversaryCard() {
        let component = guiSettings.createComponent("AnniversaryCardMaker.qml")
        let cardPage = component.createObject(page)
        cardPage.onCanceled.connect(() => root.popStack())
        cardPage.onAddCard.connect((source, years) => {
            page.photoPicked(source, "", qsTr(`Bluesky anniversary card sent with ${guiSettings.skywalkerHandle}`))
            page.addSharedText(qsTr(`Today is my ${years} year Bluesky anniversary 🥳`))
            root.popStack()
        })
        root.pushStack(cardPage)
    }

    function setDraftPost(draftDataList, from = 0, draftCount = draftDataList.length) {
        for (let j = from; j < draftCount; ++j) {
            const draftData = draftDataList[j]
            let postItem = threadPosts.newComposePostItem()
            postItem.text = draftData.text
            postItem.embeddedLinks = draftData.embeddedLinks

            for (let i = 0; i < draftData.images.length; ++i) {
                postItem.images.push(draftData.images[i].fullSizeUrl)
                postItem.altTexts.push(draftData.images[i].alt)
                postItem.memeTopTexts.push(draftData.images[i].memeTopText)
                postItem.memeBottomTexts.push(draftData.images[i].memeBottomText)
            }

            if (!draftData.video.isNull())
            {
                postItem.video = draftData.video.playlistUrl
                postItem.videoIsGif = draftData.video.presentation === QEnums.VIDEO_PRESENTATION_GIF
                postItem.videoAltText = draftData.video.alt
                postItem.videoStartMs = draftData.video.startMs
                postItem.videoEndMs = draftData.video.endMs
                postItem.videoNewHeight = draftData.video.newHeight
                postItem.videoRemoveAudio = draftData.video.removeAudio
            }

            if (j === 0) {
                replyToAuthor = draftData.replyToAuthor
                replyToPostUri = draftData.replyToUri
                replyToPostCid = draftData.replyToCid
                replyRootPostUri = draftData.replyRootUri
                replyRootPostCid = draftData.replyRootCid
                replyToPostText = draftData.replyToText
                replyToPostDateTime = draftData.replyToDateTime

                openedAsQuotePost = draftData.openAsQuotePost

                restrictReply = draftData.restrictReplies
                allowReplyMentioned = draftData.allowMention
                allowReplyFollower = draftData.allowFollower
                allowReplyFollowing = draftData.allowFollowing
                allowListUrisFromDraft = draftData.allowLists
                allowListIndexes = [0, 1, 2]
                allowLists = [false, false, false]
                allowQuoting = !draftData.embeddingDisabled
            }

            postItem.quoteUri = draftData.quoteUri
            postItem.quoteCid = draftData.quoteCid
            postItem.quoteAuthor = draftData.quoteAuthor
            postItem.quoteText = draftData.quoteText
            postItem.quoteDateTime = draftData.quoteDateTime
            postItem.quoteFixed = draftData.quoteFixed
            postItem.quoteFeed = draftData.quoteFeed
            postItem.quoteList = draftData.quoteList

            postItem.gif = draftData.gif
            postItem.gifAltText = draftData.gifAltText

            if (draftData.externalLink)
                linkCardReader.getLink(j, draftData.externalLink)

            postItem.setContentWarnings(draftData.labels)
            postItem.language = draftData.language

            console.debug("ADD DRAFT:", j)
            if (j > 0)
                threadPosts.postList.push(postItem)
            else
                threadPosts.postList[0] = postItem
            console.debug("ADDED DRAFT:", j)
        }


        threadPosts.copyPostItemsToPostList(from)
        threadPosts.model = draftCount
        threadPosts.copyPostListToPostItems()
    }

    function createRestrictionListModel() {
        if (restrictionsListModelId < 0) {
            restrictionsListModelId = skywalker.createListListModel(QEnums.LIST_TYPE_ALL, QEnums.LIST_PURPOSE_CURATE, userDid)
            skywalker.getListList(restrictionsListModelId, 100)
        }
    }

    function addReplyRestrictions() {
        createRestrictionListModel()

        let component = guiSettings.createComponent("AddReplyRestrictions.qml")
        let restrictionsPage = component.createObject(page, {
                userDid: postByDid,
                rootUri: "",
                postUri: "",
                restrictReply: page.restrictReply,
                allowMentioned: page.allowReplyMentioned,
                allowFollower: page.allowReplyFollower,
                allowFollowing: page.allowReplyFollowing,
                allowLists: page.allowLists,
                allowListIndexes: page.allowListIndexes,
                allowListUrisFromDraft: page.allowListUrisFromDraft,
                listModelId: page.restrictionsListModelId,
                allowQuoting: page.allowQuoting,
                allowSaveAsDefault: true
        })
        restrictionsPage.onAccepted.connect(() => {
                page.restrictReply = restrictionsPage.restrictReply
                page.allowReplyMentioned = restrictionsPage.allowMentioned
                page.allowReplyFollower = restrictionsPage.allowFollower
                page.allowReplyFollowing = restrictionsPage.allowFollowing
                page.allowLists = restrictionsPage.allowLists
                page.allowListIndexes = restrictionsPage.allowListIndexes
                page.allowQuoting = restrictionsPage.allowQuoting
                allowListUrisFromDraft = []
                restrictionsPage.close()
        })
        restrictionsPage.onRejected.connect(() => restrictionsPage.close())
        restrictionsPage.open()
    }

    function getReplyRestrictionListUris() {
        if (allowListUrisFromDraft.length > 0)
            return allowListUrisFromDraft

        return root.getReplyRestrictionListUris(restrictionsListModelId, allowLists, allowListIndexes, postByDid)
    }

    function getListNamesFromDraft() {
        console.debug("Get list names, uris:", allowListUrisFromDraft)

        if (allowListUrisFromDraft.length == 0) {
            allowListNamesFromDraft = []
            return
        }

        let names = []
        let listModel = skywalker.getListListModel(restrictionsListModelId)

        for (let i = 0; i < allowListUrisFromDraft.length; ++i) {
            const uri = allowListUrisFromDraft[i]
            const listView = graphUtils.getCachedListView(uri)

            if (listView.isNull())
                names.push(uri)
            else
                names.push(listView.name)
        }

        console.debug("Get list names:", names)
        allowListNamesFromDraft = names
    }

    function toggleEditMode() {
        if (largeEditor) {
            threadPosts.disableLargeEditor()
            return
        }

        if (threadPosts.count === 1) {
            threadPosts.enableLargeEditor()
            return
        }

        guiSettings.noticeOkCancel(
                page,
                qsTr("Switching to the document editor will merge your posts into a single text. When you later go back to the post editor the text may be split into multiple posts in a different way."),
                () => threadPosts.enableLargeEditor())
    }

    function addContentWarning() {
        let postItem = currentPostItem()

        if (!postItem)
            return

        let component = guiSettings.createComponent("AddContentWarning.qml")
        let cwPage = component.createObject(page, {
                suggestive: postItem.cwSuggestive,
                nudity: postItem.cwNudity,
                porn: postItem.cwPorn,
                gore: postItem.cwGore,
                onlyAdd: editCorrectionMode
        })
        cwPage.onAccepted.connect(() => {
                postItem.cwSuggestive = cwPage.suggestive
                postItem.cwNudity = cwPage.nudity
                postItem.cwPorn = cwPage.porn
                postItem.cwGore = cwPage.gore
                cwPage.close()
        })
        cwPage.onRejected.connect(() => cwPage.close())
        cwPage.open()
    }

    function addEmbeddedLink(linkType) {
        let postItem = currentPostItem()

        if (!postItem)
            return -1

        const postText = postItem.getPostText()
        const linkIndex = linkType === QEnums.LINK_TYPE_MENTION ? postText.cursorInMention : postText.cursorInWebLink

        if (linkIndex < 0)
            return

        const namedLinks = linkType === QEnums.LINK_TYPE_MENTION ? postText.mentions : postText.webLinks

        console.debug("Link index:", linkIndex, "size:", namedLinks.length)
        const namedLink = namedLinks[linkIndex]
        console.debug("Link:", namedLink.link)
        let component = guiSettings.createComponent("EditEmbeddedLink.qml")
        let linkPage = component.createObject(page, {
                linkType: linkType,
                link: namedLink.link,
                canAddLinkCard: !Boolean(postItem.getLinkCard().card) && linkType === QEnums.LINK_TYPE_WEB && !editCorrectionMode
        })
        linkPage.onAccepted.connect(() => {
                const name = linkPage.getName()
                const addLinkCard = linkPage.addLinkCard
                linkPage.close()

                if (name.length > 0)
                    postText.addEmbeddedLink(linkType, linkIndex, name)

                if (addLinkCard)
                    linkCardTimer.getLinkImmediate(currentPostIndex, namedLink.link)

                postText.forceActiveFocus()
        })
        linkPage.onRejected.connect(() => {
                linkPage.close()
                postText.forceActiveFocus()
        })
        linkPage.open()
    }

    function updateEmbeddedLink() {
        let postItem = currentPostItem()

        if (!postItem)
            return -1

        const postText = postItem.getPostText()
        const linkIndex = postText.cursorInEmbeddedLink

        if (linkIndex < 0)
            return

        console.debug("Embedded link index:", linkIndex, "size:", postText.embeddedLinks.length)
        const link = postText.embeddedLinks[linkIndex]
        const error = link.hasMisleadingName() ? link.getMisleadingNameError() :
                            (link.isTouchingOtherLink() ? qsTr("Connected to previous link") : "")
        console.debug("Embedded link:", link.link, "name:", link.name, "error:", error)

        let component = guiSettings.createComponent("EditEmbeddedLink.qml")
        let linkPage = component.createObject(page, {
                linkType: link.linkType,
                link: link.link,
                name: link.name,
                error: error,
                canAddLinkCard: !Boolean(postItem.getLinkCard().card) && link.linkType === QEnums.LINK_TYPE_WEB && !editCorrectionMode
        })
        linkPage.onAccepted.connect(() => {
                const name = linkPage.getName()
                const addLinkCard = linkPage.addLinkCard
                linkPage.close()

                if (name.length <= 0)
                    postText.removeEmbeddedLink(linkIndex)
                else
                    postText.updateEmbeddedLink(linkIndex, name)

                if (addLinkCard)
                    linkCardTimer.getLinkImmediate(currentPostIndex, link.link)

                postText.forceActiveFocus()
        })
        linkPage.onRejected.connect(() => {
                linkPage.close()
                postText.forceActiveFocus()
        })
        linkPage.open()
    }

    function getCursorInWebLink() {
        let postItem = currentPostItem()

        if (!postItem)
            return -1

        return postItem.getPostText().cursorInWebLink
    }

    function getCursorInMention() {
        let postItem = currentPostItem()

        if (!postItem)
            return -1

        return postItem.getPostText().cursorInMention
    }

    function getCursorInEmbeddedLink() {
        let postItem = currentPostItem()

        if (!postItem)
            return -1

        return postItem.getPostText().cursorInEmbeddedLink
    }

    function hasImageContent() {
        let postItem = currentPostItem()

        if (!postItem)
            return false

        return !postItem.getGifAttachment().gif.isNull() ||
                (postItem.getLinkCard().card && postItem.getLinkCard().card.thumb) ||
                postItem.images.length > 0 ||
                Boolean(postItem.video)
    }

    function canAddImage() {
        if (editCorrectionMode)
            return false

        const postItem = currentPostItem()

        if (!postItem)
            return false

        return postItem.images.length < maxImages &&
                postItem.video.length === 0 &&
                threadPosts.postList[currentPostIndex].gif.isNull() &&
                !threadPosts.postList[currentPostIndex].card &&
                !editingVideo
    }

    function maxImagesToAdd() {
        const postItem = currentPostItem()

        if (!postItem)
            return 0

        return maxImages - postItem.images.length
    }

    function canAddVideo() {
        const postItem = currentPostItem()

        if (!postItem)
            return false

        return canAddImage() && postItem.images.length === 0
    }

    function canAddGif() {
        if (editCorrectionMode)
            return false

        const postItem = currentPostItem()

        if (!postItem)
            return false

        return threadPosts.postList[currentPostIndex].gif.isNull() &&
                !threadPosts.postList[currentPostIndex].card &&
                postItem.images.length === 0 &&
                postItem.video.length === 0
    }

    function currentPostLanguage() {
        const postItem = currentPostItem()

        if (!postItem)
            return languageUtils.defaultPostLanguage

        return postItem.language ? postItem.language : languageUtils.defaultPostLanguage
    }

    function currentPostLanguageSource() {
        const postItem = currentPostItem()

        if (!postItem)
            return QEnums.LANGUAGE_SOURCE_NONE

        return postItem.languageSource
    }

    function hasContentWarning() {
        const postItem = currentPostItem()

        if (!postItem)
            return false

        return hasImageContent() && (postItem.cwSuggestive || postItem.cwNudity || postItem.cwPorn || postItem.cwGore)
    }

    function editVideo(videoSource, startMs = 0, endMs = 0, removeAudio = false, newHeight = 0) {
        console.debug("Edit video, start:", startMs, "end:", endMs, "height:", newHeight)
        let component = guiSettings.createComponent("VideoEditor.qml")
        let videoPage = component.createObject(page, {
                videoSource: videoSource,
                startMs: startMs,
                endMs: endMs,
                newHeight: newHeight,
                removeAudio: removeAudio
        })
        videoPage.onVideoEdited.connect((newHeight, startMs, endMs, removeAudio) => {
            const postItem = currentPostItem()
            let altText = ""
            let isGif = false

            if (postItem) {
                postItem.videoNewHeight = newHeight
                postItem.videoStartMs = startMs
                postItem.videoEndMs = endMs
                postItem.videoRemoveAudio = removeAudio
                altText = postItem.videoAltText
                isGif = postItem.videoIsGif
            }

            page.editingVideo = false
            page.videoPicked(videoSource, isGif, altText)
            root.popStack()
            currentPostItem().getPostText().forceActiveFocus()
        })
        videoPage.onCancel.connect(() => {
            page.editingVideo = false
            root.popStack()
            currentPostItem().getPostText().forceActiveFocus()
        })
        page.editingVideo = true
        root.pushStack(videoPage)
    }

    function autoEditGif(videoSource) {
        const postItem = currentPostItem()

        if (postItem) {
            postItem.videoNewHeight = -1
            postItem.videoStartMs = -1
            postItem.videoEndMs = -1
            postItem.videoRemoveAudio = false
        }

        page.videoPicked(videoSource, true, "")
    }

    function showVideoUploadLimits(limits) {
        let component = guiSettings.createComponent("VideoUploadLimits.qml")
        let limitsPage = component.createObject(page, { limits: limits })
        limitsPage.onAccepted.connect(() => limitsPage.close())
        limitsPage.open()
    }

    function explainEditCorrectionMode() {
        let msg = qsTr("This shows the time left to make (alt) text corrections without losing existing replies, reposts, quotes and likes. All options to edit other parts of the post, like images, video, link cards are disabled.")
        msg += "<br><br>"
        msg += qsTr(`<a href="fulledit" style="color: ${guiSettings.linkColor}; text-decoration: none">Click here if you want to edit all content.</a> You will lose:`)
        msg += "<br>"
        if (beforeEditReplyCount + beforeEditRepostCount + beforeEditQuoteCount + beforeEditLikeCount > 0) {
            msg += root.getPostEditUtils().getStatsMsg(beforeEditReplyCount, beforeEditRepostCount, beforeEditQuoteCount, beforeEditLikeCount)
        } else {
            msg += "<br>"
            msg += qsTr("Replies, reposts, quotes and likes you receive while editing")
        }

        guiSettings.notice(page, msg, "",
            () => {},
            () => {
                if (editPostData.length > 1)
                    setDraftPost(editPostData, 1)

                editCorrectionMode = false
            })
    }

    function finishEditCorrectionMode() {
        let msg = qsTr("The time for making text corrections has ended.<br><br>")

        if (beforeEditReplyCount + beforeEditRepostCount + beforeEditQuoteCount + beforeEditLikeCount > 0) {
            msg += qsTr("By continuing to edit this post you will lose:<br>")
            msg += root.getPostEditUtils().getStatsMsg(beforeEditReplyCount, beforeEditRepostCount, beforeEditQuoteCount, beforeEditLikeCount)
        } else {
            msg += qsTr("By continuing to edit this post you will lose replies, reposts, quotes and likes you receive while editing")
        }

        guiSettings.noticeOkCancel(page, msg,
            () => {
                if (editPostData.length > 1)
                    setDraftPost(editPostData, 1)

                editCorrectionMode = false
            },
            () => {
                editCorrectionMode = false
                page.closed()
            })
    }

    VirtualKeyboardHandler {
        id: keyboardHandler
    }

    Component.onDestruction: {
        for (let i = 0; i < threadPosts.count; ++i) {
            let postItem = threadPosts.itemAt(i)
            postItem.images.forEach((value, index, array) => { postUtils.dropPhoto(value); })

            if (Boolean(postItem.video))
                postUtils.dropVideo(postItem.video)
        }

        if (initialVideo)
            postUtils.dropVideo(initialVideo)

        page.tmpImages.forEach((value, index, array) => { postUtils.dropPhoto(value); })
        page.tmpVideos.forEach((value, index, array) => { postUtils.dropVideo(value); })

        if (initialImage)
            postUtils.dropPhoto(initialImage)

        if (restrictionsListModelId >= 0)
            skywalker.removeListListModel(restrictionsListModelId)

        draftPosts.removeDraftPostsModel()
        blueskyDraftPosts.removeDraftPostsModel()

        for (const postData of editPostData)
            postData.release()

        editPostData = []
    }

    Component.onCompleted: {
        // Wait a bit for the window to render.
        // Then make sure the text field is in the visible area.
        focusTimer.start()

        const postInteractionSettings = postUtils.getPostInteractionSettings()
        allowReplyMentioned = postInteractionSettings.allowMention
        allowReplyFollower = postInteractionSettings.allowFollower
        allowReplyFollowing = postInteractionSettings.allowFollowing
        allowListUrisFromDraft = postInteractionSettings.allowListUris
        restrictReply = postInteractionSettings.allowNobody || allowReplyMentioned || allowReplyFollower || allowReplyFollowing || allowListUrisFromDraft.length > 0

        if (!copyAndQuote)
            allowQuoting = !postInteractionSettings.disableEmbedding

        for (const mentionDid of replyToMentionDids) {
            if (mentionDid !== userDid)
                profileUtils.getBasicProfile(mentionDid)
        }

        threadPosts.copyPostListToPostItems()
        draftPosts.loadDraftPosts()
        blueskyDraftPosts.loadDraftPosts()

        if (editPostData.length > 0) {
            if (editCorrectionMode)
                setDraftPost(editPostData, 0, 1)
            else
                setDraftPost(editPostData)

            if (editPostData[0].postThreadCount > 1)
                threadCountOffset = editPostData[0].postThreadCount - 1
        }
    }
}
