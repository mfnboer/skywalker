import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import skywalker
import sky_web_tiles
import atproto.lib

ApplicationWindow {
    property bool appIsRunning: false
    property bool appIsLoggedIn: false

    property double postButtonRelativeX: 1.0
    readonly property bool isPortrait: width < height
    readonly property bool showSideBar: mustShowSideBar()
    property var didSkywalkerMap: new Map()
    property var didPostUtilsMap: new Map()
    property var didProfileUtilsMap: new Map()
    property var didGraphUtilsMap: new Map()
    property var didFeedUtilsMap: new Map()
    property var didLinkUtilsMap: new Map()
    property var popup: null
    property var pendingSavedPasswordLogin: null

    // Monitor FPS. Qt6.9 brings QFrameTimer
    // property double frameIntervalStart: Date.now()
    // property double prevFrame: frameIntervalStart
    // property double minFrameMs: 1000
    // property double maxFrameMs: 0
    // property int frameCount: 0

    id: root
    objectName: "root"
    width: 480
    height: 960
    visible: true
    title: skywalker.APP_NAME // qmllint disable missing-property
    color: guiSettings.backgroundColor

    // According to documentation this flag should be set in edge-to-edge mode.
    // But it seems to break geometry in floating window mode (Android)
    // flags: Qt.ExpandedClientAreaHint

    // Added for Qt6.9 to make all the changes for full screen display in Android 15
    // work. Instead of those changes, using the SafeArea option may be nicer.
    topPadding: 0
    bottomPadding: 0
    leftPadding: 0
    rightPadding: 0

    // Monitor FPS. Qt6.9 brings QFrameTimer
    // onFrameSwapped: {
    //     const nextFrame = Date.now()
    //     const frameDt = nextFrame - prevFrame
    //     const dt = nextFrame - frameIntervalStart

    //     minFrameMs = Math.min(frameDt, minFrameMs)
    //     maxFrameMs = Math.max(frameDt, maxFrameMs)
    //     prevFrame = nextFrame
    //     ++frameCount

    //     if (dt > 1000) {
    //         const fps = Math.round(frameCount / dt * 1000)
    //         console.debug("FPS:", fps, "DT:", dt, "MIN:", minFrameMs, "MAX:", maxFrameMs)
    //         frameCount = 0
    //         frameIntervalStart = nextFrame
    //         minFrameMs = 1000
    //         maxFrameMs = 0
    //     }
    // }

    onAppIsRunningChanged: {
        if (!appIsRunning)
            return

        if (appIsLoggedIn)
            return

        // Try to resume the previous session. If that fails, then ask the user to login.
        if (skywalker.resumeAndRefreshSession()) {
            console.debug("Resuming previous session")
        } else if (skywalker.autoLogin()) {
            console.debug("Auto login")
        } else {
            console.debug("Sign in")
            closeStartupStatus()
            signIn()
        }

        appIsLoggedIn = true
    }

    onPostButtonRelativeXChanged: {
        let settings = root.getSkywalker().getUserSettings()
        settings.setPostButtonRelativeX(postButtonRelativeX)
    }

    onIsPortraitChanged: {
        // HACK: the light/dark mode of the status bar gets lost when orientation changes
        displayUtils.resetStatusBarLightMode()

        rootSplitView.init()
    }

    // Note for this to work on targetSdkVersion=36, the following has been
    // added to AndroidManifest.xml
    // <application android:enableOnBackInvokedCallback="false" ...>
    onClosing: (event) => {
        if (Qt.platform.os !== "android") {
            return
        }

        // This catches the back-button on Android

        if (root.popup) {
            destroyPopup()
            event.accepted = false
        }
        else if (utils.isEmojiPickerShown()) {
            utils.dismissEmojiPicker()
            event.accepted = false
        }
        else if (currentStack().depth > 1) {
            let item = currentStackItem()

            if (item instanceof SignIn || item instanceof Login || item instanceof StartupStatus) {
                // The Sign In page should not be popped from the stack.
                // The user must sign in or close the app.

                if (displayUtils.sendAppToBackground())
                    event.accepted = false

                return
            }

            event.accepted = false

            if (typeof item.cancel == 'function') {
                item.cancel()
                return
            }

            if (typeof item.closeTransition == 'number')
                popStack(null, item.closeTransition)
            else
                popStack()
        }
        else if (rootContent.currentIndex === rootContent.searchIndex) {
            // Hack to hide the selection anchor on Android that should not have been
            // there at all.
            currentStackItem().hide()
            event.accepted = false
            viewHomePage()
        }
        else if (rootContent.currentIndex !== rootContent.homePageIndex) {
            event.accepted = false
            viewHomePage()
        }
        else if (favoritesTabBar.currentKey !== skywalker.favoriteFeeds.homeFeedUri) {
            event.accepted = false
            const key = skywalker.favoriteFeeds.homeFeedUri
            favoritesTabBar.setCurrentKey(key)
        }
        else if (displayUtils.sendAppToBackground()) {
            event.accepted = false
        }
    }

    FontLoader {
        source: UnicodeFonts.getEmojiFontSource() // qmllint disable missing-property
        onStatusChanged: console.debug("Font loader status:", status, name, source)
    }

    BusyIndicator {
        id: busyIndicator
        z: 200
        anchors.centerIn: parent
        running: skywalker.getPostThreadInProgress || skywalker.getDetailedProfileInProgress || postEditUtils.busy
    }

    StatusPopup {
        id: statusPopup
        x: rootContent.x + guiSettings.leftMargin
        y: guiSettings.headerHeight + guiSettings.headerMargin
        width: rootContent.width
    }

    Timer {
        id: fixFavoriteTimer
        interval: 100
        onTriggered: favoritesTabBar.fixIndex = -1
    }

    FavoritesTabBar {
        property bool favoritesSwipeViewVisible: false
        property bool show: favoritesSwipeViewVisible && !sideBarLeft.active && !sideBarRight.active &&
                            skywalker.getUserSettings().favoritesBarPosition !== QEnums.FAVORITES_BAR_POSITION_NONE
        property int fixIndex: -1

        id: favoritesTabBar
        x: guiSettings.leftMargin + (sideBarLeft.active ? sideBarLeft.width : 0)
        y: calcY()
        z: guiSettings.headerZLevel
        width: parent.width - x - guiSettings.rightMargin - (sideBarRight.active ? sideBarRight.width : 0)
        position: skywalker.getUserSettings().favoritesBarPosition === QEnums.FAVORITES_BAR_POSITION_BOTTOM ? TabBar.Footer : TabBar.Header
        favoriteFeeds: skywalker.favoriteFeeds
        visible: show && favoriteFeeds.userOrderedPinnedFeeds.length > 0

        onCurrentIndexChanged: {
            if (currentIndex < 0)
                return

            // HACK: For some reasone the following may happen.
            // The side bar is visible. The user views a favorite feed.
            // The user clicks on an image. Full image view is pushed on the stack.
            // User leaves full image view.
            // Few ms later sometimes the current index goes to 0????
            // With this hack we move back to the previous current index.
            if (fixIndex >= 0 && fixIndex !== currentIndex) {
                console.debug("HACK Index changed to:", currentIndex, "fix:", fixIndex)
                Qt.callLater(() => setCurrentIndex(fixIndex))
                return
            }

            const item = contentChildren[currentIndex]

            if (item && item instanceof SkySettingsTabButton) {
                if (favoritesSwipeView) {
                    Qt.callLater(() => {
                        fixIndex = -1
                        setCurrentIndex(favoritesSwipeView.currentIndex)
                    })
                } else {
                    Qt.callLater(() => {
                        fixIndex = -1
                        setCurrentIndex(0)
                    })
                }
            }
            else if (favoritesSwipeView) {
                favoritesSwipeView.setCurrentIndex(currentIndex)
            }
        }

        function calcY() {
            if (position == TabBar.Header)
                return guiSettings.headerMargin + ((favoritesSwipeView && favoritesSwipeView.currentView) ? favoritesSwipeView.currentView.favoritesY : 0)

            return parent.height - height - footer.height
        }

        function update() {
            fixIndex = currentIndex
            fixFavoriteTimer.start()

            let view = currentStackItem()
            favoritesSwipeViewVisible = (view instanceof FavoritesSwipeView)
        }
    }

    footer: SkyFooter {
        property var favoritesSwipeView: favoritesTabBar.favoritesSwipeView

        width: parent.width - guiSettings.rightMargin
        timeline: favoritesSwipeView ? favoritesSwipeView.currentView : null
        skywalker: root.getSkywalker()
        activePage: QEnums.UI_PAGE_HOME
        footerMargin: guiSettings.footerMargin
        extraFooterMargin: getExtraFooterMargin()
        onHomeClicked: favoritesSwipeView.currentView.moveToHome()
        onNotificationsClicked: viewNotifications()
        onSearchClicked: viewSearchView()
        onMessagesClicked: viewChat()
        footerVisible: !showSideBar
        visible: favoritesTabBar.favoritesSwipeViewVisible

        function getExtraFooterMargin() {
            if (favoritesTabBar.position == TabBar.Footer)
                return favoritesTabBar.visible ? y - favoritesTabBar.y : 0
            else
                return (favoritesSwipeView && favoritesSwipeView.currentView ? favoritesSwipeView.currentView.extraFooterMargin : 0)
        }
    }

    function isFavoritesTabBarVisible() {
        return favoritesTabBar.visible
    }

    function showFavoritesSorter() {
        let component = guiSettings.createComponent("FavoritesSorter.qml")
        let page = component.createObject(root, { favoriteFeeds: skywalker.favoriteFeeds })
        page.onClosed.connect(() => { root.popStack() })
        root.pushStack(page)
    }

    function showEmojiNamesList(txt) {
        let component = guiSettings.createComponent("EmojiNamesList.qml")
        let page = component.createObject(rootContent, { txt: txt })
        page.onAccepted.connect(() => { page.close() })
        page.onRejected.connect(() => { page.close() })
        page.open()
    }

    function clearStatusMessage() {
        statusPopup.close()
    }

    function showStartupFeed() {
        let userSettings = skywalker.getUserSettings()
        getFavoritesSwipeView().trackLastViewedFeed = true
        const favorite = skywalker.favoriteFeeds.getStartupFeed()

        if (favorite.isNull()) {
            console.debug("Show following feed")
            return
        }

        showFavorite(favorite)
    }

    function showFavorite(favorite) {
        console.debug("Show favorite:", favorite)
        favoritesTabBar.setCurrent(favorite)
    }

    function requestSavedPasswordLogin(host, handle, did) {
        pendingSavedPasswordLogin = { host: host, handle: handle, did: did }
        skywalker.getUserSettings().requestPassword(did)
    }

    Skywalker {
        id: skywalker

        onSkywalkerCreated: (did, sw) => {
            console.debug("Skywalker created:", did)
            didSkywalkerMap.set(did, sw)

            const puComp = guiSettings.createComponent("MainPostUtils.qml")
            const pu = puComp.createObject(root, { skywalker: sw })
            didPostUtilsMap.set(did, pu)

            const profComp = guiSettings.createComponent("MainProfileUtils.qml")
            const profUtils = profComp.createObject(root, { skywalker: sw })
            didProfileUtilsMap.set(did, profUtils)

            const guComp = guiSettings.createComponent("MainGraphUtils.qml")
            const gu = guComp.createObject(root, { skywalker: sw })
            didGraphUtilsMap.set(did, gu)

            const fuComp = guiSettings.createComponent("MainFeedUtils.qml")
            const fu = fuComp.createObject(root, { skywalker: sw })
            didFeedUtilsMap.set(did, fu)

            const luComp = guiSettings.createComponent("MainLinkUtils.qml")
            const lu = luComp.createObject(root, { skywalker: sw })
            didLinkUtilsMap.set(did, lu)
        }

        onSkywalkerDestroyed: (did) => {
            console.debug("Skywalker destroyed:", did)
            didSkywalkerMap.delete(did)
            didPostUtilsMap.delete(did)
            didProfileUtilsMap.delete(did)
            didGraphUtilsMap.delete(did)
            didFeedUtilsMap.delete(did)
            didLinkUtilsMap.delete(did)
        }

        onLoginOk: start()

        onLoginFailed: (error, msg, useOAuth, host, handleOrDid, password) => {
            closeLoginPage()
            closeStartupStatus()

            if (handleOrDid.startsWith("did:")) {
                const did = handleOrDid
                const userSettings = getUserSettings()
                const user = userSettings.getUser(did)
                loginUser(useOAuth, host, user.handle, did, error, msg, password)
            } else {
                loginUser(useOAuth, host, handleOrDid, "", error, msg, password)
            }
        }

        onLoginOAuthRedirect: (url, host, user) => {
            console.debug("OAUth redirect:", url)

            if (!Qt.openUrlExternally(url))
                loginWithOAuthFailed("InternalError", qsTr("Could not redirect to login page"))
        }

        onLoginOAuthContinue: {
            closeLoginPage()
            showStartupStatus()
        }

        onResumeSessionOk: start()

        onResumeSessionFailed: (error) => {
            closeStartupStatus()

            if (skywalker.autoLogin()) {
                showStartupStatus()
                return
            }

            if (error)
                statusPopup.show(getUserDid(), error, QEnums.STATUS_LEVEL_ERROR)

            signOutCurrentUser()
            signIn()
        }

        onSessionExpired: (error) => {
            closeStartupStatus()
            statusPopup.show(getUserDid(), error, QEnums.STATUS_LEVEL_ERROR)
            signOutCurrentUser()
            signIn()
        }

        onSessionDeleted: {
            signOutCurrentUser()
            signIn()
        }

        onStatusMessage: (did, msg, level, seconds) => { // qmllint disable signal-handler-parameters
                const period = seconds > 0 ? seconds : (level === QEnums.STATUS_LEVEL_INFO ? 2 : 30)
                statusPopup.show(did, msg, level, period)
        }

        onStatusClear: statusPopup.clear()

        onPostThreadOk: (did, modelId, postEntryIndex) => viewPostThread(did, modelId, postEntryIndex)

        onGetUserProfileOK: () => skywalker.getUserPreferences()

        onGetUserProfileFailed: (error) => {
            console.warn("FAILED TO LOAD USER PROFILE:", error)
            closeStartupStatus()
            statusPopup.show(getUserDid(), error, QEnums.STATUS_LEVEL_ERROR)
            signOutCurrentUser()
            signIn()
        }

        onGetUserPreferencesOK: () => skywalker.dataMigration();

        onDataMigrationStatus: (status) => setStartupStatus(status)

        onDataMigrationDone: () => {
            const did = skywalker.getUserDid()
            let userSettings = skywalker.getUserSettings()
            const lastSignIn = userSettings.getLastSignInTimestamp(did)
            // inviteCodeStore.load(lastSignIn)
            skywalker.loadMutedWords()
            skywalker.loadHashtags()
            skywalker.focusHashtags.load(skywalker.getUserDid(), skywalker.getUserSettings())
            skywalker.chat.start()
            skywalker.syncTimeline()
            userSettings.updateLastSignInTimestamp(did)
            getTimelineView().switchToFullView()
            closeStartupStatus()

            // While feeds are rewinding, pending intent can be handled, e.g. sharing post
            skywalker.handlePendingIntent()
        }

        onGetUserPreferencesFailed: (error) => {
            console.warn("FAILED TO LOAD USER PREFERENCES")
            closeStartupStatus()
            statusPopup.show(getUserDid(), error, QEnums.STATUS_LEVEL_ERROR)
            signOutCurrentUser()
            signIn()
        }

        onGetDetailedProfileOK: (did, profile, labelPrefsListUri) => { // qmllint disable signal-handler-parameters
            Qt.callLater(() => {
                    let modelId = getSkywalker(did).createAuthorFeedModel(profile)
                    viewAuthor(profile, labelPrefsListUri, modelId, did)
                },
                profile)
        }

        onGetFeedGeneratorOK: (did, generatorView, viewPosts) => { // qmllint disable signal-handler-parameters
            if (viewPosts)
                viewPostFeed(generatorView, did)
            else
                viewFeedDescription(generatorView, did)
        }

        onGetStarterPackViewOk: (did, starterPack) => viewStarterPack(starterPack, did) // qmllint disable signal-handler-parameters

        onSharedTextReceived: (text) => {
            closeStartupStatus() // close startup status if sharing started the app
            let item = currentStackItem()

            if (item instanceof ComposePost)
                item.addSharedText(text)
            else if (item instanceof PostThreadView)
                item.reply(text)
            else if (item instanceof AuthorView)
                item.mentionPost(text)
            else
                composePost(text)
        }

        // "file://" or "image://" source
        onSharedImageReceived: (source, gifTempFileName, text) => {
            closeStartupStatus() // close startup status if sharing started the app

            if (!gifTempFileName) {
                handleSharedImageReceived(source, text)
                return
            }

            gifToVideoConverter.start(gifTempFileName, text)
        }

        function handleSharedImageReceived(source, text) {
            let item = currentStackItem()

            if (item instanceof ComposePost)
                item.addSharedPhoto(source, text)
            else if (item instanceof PostThreadView)
                item.reply(text, source)
            else if (item instanceof AuthorView)
                item.mentionPost(text, source)
            else
                composePost(text, source)
        }

        onSharedVideoReceived: (source, text) => {
            closeStartupStatus() // close startup status if sharing started the app
            handleSharedVideoReceived(source, text)
        }

        function handleSharedVideoReceived(source, text, isGif = false) {
            let item = currentStackItem()

            if (item instanceof ComposePost)
                item.addSharedVideo(source, text, isGif)
            else if (item instanceof PostThreadView)
                item.videoReply(text, source, isGif)
            else if (item instanceof AuthorView)
                item.mentionVideoPost(text, source, isGif)
            else
                composeVideoPost(text, source, isGif)
        }

        onSharedDmTextReceived: (text) => {
            closeStartupStatus() // close startup status if sharing started the app
            let item = currentStackItem()

            if (item instanceof MessagesListView)
                item.addMessage(text)
            else
                startConvo(text)
        }

        onShowNotifications: viewNotifications()
        onShowDirectMessages: viewChat()

        onShowLinkReceived: (uri) => {
            console.debug("Got the ShowLinkReceived Signal for:", uri)
            linkUtils.openLink(uri)
        }

        onAnniversary: {
            const years = skywalker.getAnniversary().getAnniversaryYears()
            guiSettings.notice(rootContent,
                qsTr(`Today is your ${years} year Bluesky anniversary. On this day you can send an anniversary card. You can find it on the post page, when you click the button to send a post.`),
                "🥳")
        }

        onUnreadNotificationsLoaded: (mentionsOnly, oldestUnreadIndex) => {
            getNotificationView().moveToNotification(oldestUnreadIndex, mentionsOnly)
        }

        onAppPaused: {
            let current = currentStackItem()

            if (current && typeof current.cover === 'function')
                current.cover()

            appIsRunning = false
        }

        onAppResumed: {
            // Display mode may have changed while sleeping.
            let userSettings = skywalker.getUserSettings()
            setDisplayMode(userSettings.getDisplayMode())

            let current = currentStackItem()

            if (current && typeof current.uncover === 'function')
                current.uncover()

            appIsRunning = true
        }

        // Note for search feeds the feedUri is the searchFeed key
        function saveLastViewedFeed(feedUri) {
            let userSettings = skywalker.getUserSettings()
            const userDid = skywalker.getUserDid()

            if (feedUri === skywalker.favoriteFeeds.getHomeFeedKey() ||
                    skywalker.favoriteFeeds.isPinnedFeed(feedUri) ||
                    skywalker.favoriteFeeds.isPinnedSearch(feedUri)) {
                userSettings.setLastViewedFeed(userDid, feedUri)
                console.debug("Saved last viewed feed:", feedUri)
            }
        }

        function start() {
            setStartupStatus(qsTr("Loading user profile"))
            skywalker.getUserProfileAndFollows()
        }
    }

    Connections {
        target: skywalker.getUserSettings()

        function onPasswordRetrieved(did, password, error) {
            const pending = root.pendingSavedPasswordLogin
            if (!pending || pending.did !== did)
                return

            root.pendingSavedPasswordLogin = null

            if (error) {
                loginUser(false, pending.host, pending.handle, did, error)
                return
            }

            skywalkerLogin(false, pending.host, pending.handle, did, password, true,
                           "", false, "", "", "", "")
        }

        function onPasswordStorageError(did, error) {
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
        }
    }

    GifToVideoConverter {
        property var progressDialog
        property string postText
        property string gifFileName

        id: gifToVideoConverter

        onConversionOk: (videoFileName) => {
            progressDialog.close()
            postUtils.dropVideo("file://" + gifFileName)
            skywalker.handleSharedVideoReceived(`file://${videoFileName}`, postText, true)
        }

        onConversionFailed: (error) => {
            progressDialog.close()
            postUtils.dropVideo("file://" + gifFileName)
            statusPopup.show(skywalker.getUserDid(), qsTr(`GIF conversion failed: ${error}`), QEnums.STATUS_LEVEL_ERROR)
        }

        onConversionProgress: (progress) => progressDialog.setProgress(progress)

        function start(fileName, text) {
            postText = text
            gifFileName = fileName
            progressDialog = guiSettings.showProgress(rootContent, qsTr("Processing GIF"), () => doCancel())
            gifToVideoConverter.convert(fileName)
        }

        function doCancel() {
            gifToVideoConverter.cancel()
            postUtils.dropVideo("file://" + gifFileName)
        }
    }

    SkySplitView {
        readonly property bool noSideBar: (currentStackItem() && typeof currentStackItem().noSideBar !== 'undefined' ? currentStackItem().noSideBar : false)
        readonly property bool fullScreen: noSideBar
        readonly property Loader sideBar: skywalker.getUserSettings().sideBarPosition === QEnums.SIDE_BAR_POSITION_LEFT ? sideBarLeft : sideBarRight

        id: rootSplitView
        anchors.left: parent.left
        anchors.leftMargin: fullScreen ? 0 : guiSettings.leftMargin
        anchors.right: parent.right
        anchors.rightMargin: fullScreen ? 0 : guiSettings.rightMargin
        anchors.top: parent.top
        anchors.topMargin: fullScreen ? 0 : guiSettings.headerMargin
        anchors.bottom: parent.bottom

        // 6.10.3 Added footer.height + footer.extraFooterMargin
        anchors.bottomMargin: fullScreen ? 0 : (root.footer.visible ? root.footer.height + root.footer.extraFooterMargin : guiSettings.footerMargin)

        locked: skywalker.getUserSettings().sideBarLocked

        // Disable everything when app is paused to avoid a token race between the background
        // worker in the app.
        enabled: appIsRunning

        onResizingChanged: {
            if (resizing)
                return

            console.debug("Save side bar width:", sideBar.SplitView.preferredWidth, "portrait:", isPortrait)
            let userSettings = skywalker.getUserSettings()

            if (isPortrait)
                userSettings.setPortraitSideBarWidth(sideBar.SplitView.preferredWidth)
            else
                userSettings.setLandscapeSideBarWidth(sideBar.SplitView.preferredWidth)
        }

        function init() {
            const w = getSideBarWidth()
            console.debug("Init side bar width:", w, "portrait:", isPortrait)
            sideBarLeft.SplitView.preferredWidth = w
            sideBarRight.SplitView.preferredWidth = w
        }

        function getSideBarWidth() {
            let userSettings = skywalker.getUserSettings()
            const w = isPortrait ? userSettings.getPortraitSideBarWidth() : userSettings.getLandscapeSideBarWidth()

            if (w < guiSettings.sideBarMinWidth)
                return guiSettings.sideBarMinWidth

            const maxWidth = Math.max(width * 0.5, guiSettings.sideBarMinWidth)

            if (w > maxWidth)
                return maxWidth

            return w
        }

        Loader {
            id: sideBarLeft
            SplitView.minimumWidth: !rootSplitView.locked ? guiSettings.sideBarMinWidth : SplitView.preferredWidth
            SplitView.preferredWidth: skywalker.getUserSettings().sideBarDefaultWidth
            SplitView.maximumWidth: !rootSplitView.locked ? Math.max(parent.width * 0.5, guiSettings.sideBarMinWidth) : SplitView.preferredWidth
            height: parent.height
            active: showSideBar && skywalker.getUserSettings().sideBarPosition === QEnums.SIDE_BAR_POSITION_LEFT
            visible: active && !rootSplitView.noSideBar
            sourceComponent: sideBarComp
        }

        StackLayout {
            readonly property int homePageIndex: 0
            readonly property int notificationIndex: 1
            readonly property int searchIndex: 2
            readonly property int chatIndex: 3
            property int prevIndex: homePageIndex

            id: rootContent
            SplitView.fillWidth: true
            height: parent.height
            currentIndex: homePageIndex
            clip: true

            onCurrentIndexChanged: {
                let prevStack = rootContent.children[prevIndex]

                if (prevStack.depth > 0) {
                    let prevItem = prevStack.get(prevStack.depth - 1)

                    if (typeof prevItem.cover === 'function')
                        prevItem.cover()
                }

                if (prevIndex === notificationIndex) {
                    skywalker.notificationListModel.updateRead()
                    skywalker.mentionListModel.updateRead()
                    getNotificationView().reset()
                    unwindStack(notificationStack)
                }
                else if (prevIndex === searchIndex) {
                    getSearchView().reset()
                    unwindStack(searchStack)
                }
                else if (prevIndex === chatIndex) {
                    getChatView().reset()
                    unwindStack(chatStack)
                }

                prevIndex = currentIndex
                let currentItem = currentStackItem()

                if (currentItem) {
                    if (typeof currentItem.uncover === 'function')
                        currentItem.uncover()

                    currentItem.forceActiveFocus()
                }

                favoritesTabBar.update()
            }

            StackView {
                id: homePageStack
            }
            StackView {
                id: notificationStack
            }
            StackView {
                id: searchStack
            }
            StackView {
                id: chatStack
            }
        }

        Loader {
            id: sideBarRight
            SplitView.minimumWidth: !rootSplitView.locked ? guiSettings.sideBarMinWidth : SplitView.preferredWidth
            SplitView.preferredWidth: skywalker.getUserSettings().sideBarDefaultWidth
            SplitView.maximumWidth: !rootSplitView.locked ? Math.max(parent.width * 0.5, guiSettings.sideBarMinWidth) : SplitView.preferredWidth
            height: parent.height
            active: showSideBar && skywalker.getUserSettings().sideBarPosition === QEnums.SIDE_BAR_POSITION_RIGHT
            visible: active && !rootSplitView.noSideBar
            sourceComponent: sideBarComp
        }
    }

    Component {
        id: sideBarComp

        SideBar {
            property var favoritesSwipeView: favoritesTabBar.favoritesSwipeView

            timeline: favoritesSwipeView ? favoritesSwipeView.currentView : null
            skywalker: root.getSkywalker()
            homeActive: rootContent.currentIndex === rootContent.homePageIndex
            notificationsActive: rootContent.currentIndex === rootContent.notificationIndex
            searchActive: rootContent.currentIndex === rootContent.searchIndex
            messagesActive: rootContent.currentIndex === rootContent.chatIndex

            onHomeClicked: {
                if (homeActive)
                    favoritesSwipeView.currentView.moveToHome()
                else
                    root.viewHomePage()
            }
            onNotificationsClicked: {
                if (!notificationsActive)
                    viewNotifications()
                else if (currentStackItem() instanceof NotificationListView)
                    currentStackItem().handleNotificationsClicked()
            }
            onSearchClicked: {
                if (!searchActive)
                    viewSearchView()
            }
            onMessagesClicked: {
                if (!messagesActive)
                    viewChat()
                else if (currentStackItem() instanceof ConvoListView)
                    currentStackItem().positionViewAtBeginning()
            }
            onAddConvoClicked: {
                if (currentStackItem() instanceof ConvoListView)
                    currentStackItem().addConvo()
            }
        }
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: !appIsRunning
    }

    // Left margin (navbar on Android)
    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: rootSplitView.left
        color: getBackgroundColor()
        visible: width > 0
    }

    // Right margin (navbar on Android)
    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: rootSplitView.right
        anchors.right: parent.right
        color: getBackgroundColor()
        visible: width > 0
    }

    function getBackgroundColor() {
        const item = currentStackItem()

        if (item && typeof item.background !== 'undefined' && item.background !== null && typeof item.background.color !== 'undefined')
            return item.background.color

        if (item && typeof item.color !== 'undefined')
            return item.color

        return guiSettings.backgroundColor
    }

    function getForegroundColor() {
        const backgroundColor = getBackgroundColor()
        const foregroundColor = utils.determineForegroundColor(backgroundColor, "black", "white")
        return foregroundColor
    }

    // Hack for Talkback
    // When a popup menu (drawer) is shown, then Talkback still lets the user navigate
    // throught the controls on the window underneath. The user may activate a control
    // and the popup stayse open forever!
    // Making this full screen rectangle visible, blocks Talkback from window beneath.
    Rectangle {
        id: popupShield
        parent: Overlay.overlay
        anchors.fill: parent
        color: "black"
        opacity: 0.2
        visible: false

        Accessible.role: Accessible.Window
    }

    // Color the status bar on Android for edge-to-edge mode
    Rectangle {
        width: parent.width
        height: guiSettings.headerMargin
        z: guiSettings.headerZLevel
        color: displayUtils.statusBarColor
        visible: height > 0
    }

    Loader {
        id: settingsLoader
        active: false

        sourceComponent: SettingsDrawer {
            id: settingsDrawer
            height: parent.height
            edge: (!showSideBar || skywalker.getUserSettings().sideBarPosition === QEnums.SIDE_BAR_POSITION_RIGHT) ? Qt.RightEdge : Qt.LeftEdge

            onProfile: {
                let did = skywalker.getUserDid()
                skywalker.getDetailedProfile(did)
                close()
            }

            // onInviteCodes: {
            //     let component = guiSettings.createComponent("InviteCodesView.qml")
            //     const codes = inviteCodeStore.getCodes()
            //     const failedToLoad = inviteCodeStore.failedToLoad()
            //     let page = component.createObject(root, { codes: codes, failedToLoad: failedToLoad })
            //     page.onClosed.connect(() => { popStack() })
            //     page.onAuthorClicked.connect((did) => { skywalker.getDetailedProfile(did) })
            //     pushStack(page)
            //     close()
            // }

            onBookmarks: {
                let component = guiSettings.createComponent("Bookmarks.qml")
                let page = component.createObject(root, { skywalker: skywalker })
                const r = root
                page.onClosed.connect(() => { r.popStack() })
                pushStack(page)
                skywalker.getBookmarks().getBookmarks()
                close()
            }

            onContentFiltering: {
                editContentFilterSettings()
                close()
            }

            onModerationInbox: {
                viewModerationInbox()
                close()
            }

            onUserStandingClicked: {
                viewModerationInbox(true)
                close()
            }

            onActiveFollows: {
                let userSettings = skywalker.getUserSettings()
                const interval = userSettings.getActiveOnlineIntervalMins()
                let modelId = skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_ACTIVE_FOLLOWS, "")
                viewAuthorList(modelId, qsTr("Now Online"),
                        qsTr(`Users you follow that have been active in the last ${interval} minutes.`),
                        false)
                close()
            }

            onBlockedAccounts: {
                let modelId = skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_BLOCKS, "")
                viewAuthorList(modelId, qsTr("Blocked Accounts"),
                        qsTr("Blocked accounts cannot reply in your threads, mention you, or otherwise interact with you. You will not see their content and they will be prevented from seeing yours."),
                        false)
                close()
            }

            onMutedAccounts: {
                let modelId = skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_MUTES, "")
                viewAuthorList(modelId, qsTr("Muted Accounts"),
                        qsTr("Muted accounts have their posts removed from your feed and from your notifications. Mutes are completely private."),
                        false)
                close()
            }

            onModLists: {
                let modelId = skywalker.createListListModel(QEnums.LIST_TYPE_ALL, QEnums.LIST_PURPOSE_MOD, skywalker.getUserDid())
                viewModerationLists(modelId)
                close()
            }

            onUserLists: {
                let listsModelId = skywalker.createListListModel(QEnums.LIST_TYPE_ALL, QEnums.LIST_PURPOSE_CURATE, skywalker.getUserDid())
                let starterPacksModelId = skywalker.createStarterPackListModel(QEnums.STARTER_PACK_TYPE_AUTHOR, skywalker.getUserDid())
                viewUserLists(listsModelId, starterPacksModelId)
                close()
            }

            onWebTiles: {
                viewWebTilesPage()
                close()
            }

            onMutedWords: {
                let component = guiSettings.createComponent("MutedWords.qml")
                let page = component.createObject(root, { skywalker: skywalker })
                const r = root
                page.onClosed.connect(() => { r.popStack() })
                pushStack(page)
                close()
            }

            onFocusHashtags: {
                let component = guiSettings.createComponent("FocusHashtags.qml")
                let page = component.createObject(root)
                const r = root
                page.onClosed.connect(() => { r.popStack() })
                pushStack(page)
                close()
            }

            onVerifiers: {
                viewTrustedVerifiers()
                close()
            }

            onSettings: {
                editSettings()
                close()
            }

            onSwitchAccount: {
                selectUser()
                close()
            }

            onSignOut: {
                skywalker.deleteSession()
                close()
            }

            onBackup: {
                backupSettings()
                close()
            }

            onRestore: {
                restoreSettings()
                close()
            }

            onBackupHelp: showBackupHelp()

            onAbout: {
                showAbout()
                close()
            }

            onBuyCoffee: {
                linkUtils.openLink("https://buymeacoffee.com/skywalker.thereforeiam.eu")
                close()
            }

            onClosed: {
                settingsLoader.active = false
            }

            function show() {
                user = skywalker.getUser()
                open()
            }
        }

        onStatusChanged: {
            if (status === Loader.Ready)
                item.show()
        }

        function show() {
            active = true
        }
    }

    function createBackupFileDialog() {
        let component = guiSettings.createComponent("BackupFileDialog.qml")
        return component.createObject(root)
    }

    function backupSettings() {
        let dialog = createBackupFileDialog()
        dialog.backup()
    }

    function restoreSettings() {
        let dialog = createBackupFileDialog()
        dialog.restore()
    }

    function showBackupHelp() {
        guiSettings.notice(root, qsTr(
            "Your configured accounts and some of their settings are stored locally on your " +
            "device. When you uninstall Skywalker you may lose these. You can backup these " +
            "settings to a file and restore them again, e.g. after a re-install or on another " +
            "device. Note that <b>all</b> your accounts (if you have multple) will be backed up, " +
            "not just the currently active one.<br><br>" +
            "To backup you have to enter a file name, e.g. 'skywalker', and the settings will be " +
            "saved to a file called 'skywalker.json'. Or you can select a previous backup file " +
            "and that file will be overwritten with the current settings.<br><br>" +
            "To restore you select a backup file. You will be signed out from Skwalker and the " +
            "backup will be restored."
        ))
    }

    Loader {
        id: switchUserLoader
        active: false

        sourceComponent: SwitchUserDrawer {
            id: switchUserDrawer
            width: parent.width
            height: parent.height * 0.7
            edge: Qt.BottomEdge
            dragMargin: 0
            bottomPadding: guiSettings.footerMargin
            modal: true

            onSelectedUser: (profile) => {
                if (!profile.did) {
                    signOutCurrentUser()
                    newUser()
                }
                else if (profile.did !== skywalker.getUserDid()) {
                    signOutCurrentUser()
                    skywalker.switchUser(profile.did)

                    if (skywalker.resumeAndRefreshSession()) {
                        showStartupStatus()
                    }
                    else if (skywalker.autoLogin()) {
                        showStartupStatus()
                    }
                    else {
                        const userSettings = skywalker.getUserSettings()
                        const host = userSettings.getHost(profile.did)
                        const useOAuth = userSettings.getOAuthEnabled(profile.did)
                        loginUser(useOAuth, host, profile.handle, profile.did)
                    }
                }

                close()
            }

            onClosed: switchUserLoader.active = false

            function show() {
                const userSettings = skywalker.getUserSettings()
                userList = userSettings.getUserListWithAddAccount()
                open()
            }
        }

        onStatusChanged: {
            if (status === Loader.Ready)
                item.show()
        }

        function show() {
            active = true
        }
    }

    MainPostUtils {
        id: postUtils
        skywalker: skywalker
    }

    PostEditUtils {
        property bool busy: false

        id: postEditUtils
        skywalker: skywalker

        onEditPostDataProgress: (msg) => {
            busy = true
            skywalker.showStatusMessage(msg, QEnums.STATUS_LEVEL_INFO, 120)
        }

        onEditPostDataFailed: (error) => {
            busy = false
            skywalker.showStatusMessage(msg, QEnums.STATUS_LEVEL_ERROR)
        }

        onEditPostDataOk: (draft, replyCount, repostCount, quoteCount, likeCount) => {
            busy = false
            skywalker.clearStatusMessage()
            doComposePostEdit(draft, replyCount, repostCount, quoteCount, likeCount)
        }

        onEditPostPaused: (replyCount, repostCount, quoteCount, likeCount) => {
            busy = false
            skywalker.clearStatusMessage()
            askEditPermission(replyCount, repostCount, quoteCount, likeCount)
        }

        function askEditPermission(replyCount, repostCount, quoteCount, likeCount) {
            let msg = qsTr("By editing this post you will lose:<br>")
            msg += getStatsMsg(replyCount, repostCount, quoteCount, likeCount)

            guiSettings.noticeOkCancel(root, msg,
                () => { postEditUtils.resume() },
                () => { postEditUtils.cancel() })
        }

        function getStatsMsg(replyCount, repostCount, quoteCount, likeCount) {
            let msg = ''

            if (replyCount > 0)
                msg += statText(replyCount, qsTr("reply"), qsTr("replies"))
            if (repostCount > 0)
                msg += statText(repostCount, qsTr("repost"), qsTr("reposts"))
            if (quoteCount > 0)
                msg += statText(quoteCount, qsTr("quote"), qsTr("quotes"))
            if (likeCount > 0)
                msg += statText(likeCount, qsTr("like"), qsTr("likes"))

            return msg
        }

        function statText(count, single, plural) {
            return "<br>" + (count === 1 ? `1 ${single}` : `${count} ${plural}`)
        }
    }

    MainProfileUtils {
        id: profileUtils
        skywalker: skywalker
    }

    MainFeedUtils {
        id: feedUtils
        skywalker: skywalker
    }

    MainLinkUtils {
        id: linkUtils
        skywalker: skywalker // qmllint disable missing-type
    }

    MainGraphUtils {
        id: graphUtils
        skywalker: skywalker
    }

    BusyIndicator {
        anchors.centerIn: parent
        z: 200
        running: graphUtils.blockBusy || graphUtils.muteBusy
    }

    M3U8Reader {
        id: m3u8Reader
        videoQuality: skywalker.getUserSettings().videoQuality

        onGetVideoStreamOk: (durationMs) => {
            m3u8Reader.resetStream()
            loadStream()
        }

        onGetVideoStreamError: skywalker.showStatusMessage(qsTr("Failed to save video"), QEnums.STATUS_LEVEL_ERROR)

        onLoadStreamOk: (videoSource) => {
            videoUtils.transcodeVideo(videoSource.slice(7), -1, -1, -1, false)
        }

        onLoadStreamError: {
            skywalker.showStatusMessage(qsTr("Failed to save video"), QEnums.STATUS_LEVEL_ERROR)
            m3u8Reader.resetStream()
        }
    }

    VideoUtils {
        id: videoUtils

        onCopyVideoOk: skywalker.showStatusMessage(qsTr("Video saved"), QEnums.STATUS_LEVEL_INFO)
        onCopyVideoFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

        onTranscodingOk: (inputFileName, outputFileName, outputWidth, outputHeight, durationMs) => {
            videoUtils.copyVideoToGallery(outputFileName)
            videoUtils.dropVideo(outputFileName)
            m3u8Reader.resetStream()
        }

        onTranscodingFailed: (inputFileName, error) => {
            skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
            m3u8Reader.resetStream()
        }
    }

    DisplayUtils {
        id: displayUtils
        skywalker: skywalker

        function updateBackground() {
            displayUtils.setNavigationBarColor(guiSettings.backgroundColor)
            displayUtils.setStatusBarColor(guiSettings.headerColor)
        }
    }

    Utils {
        id: utils
        skywalker: skywalker
    }

    LanguageUtils {
        id: languageUtils
        skywalker: skywalker
    }

    GuiSettings {
        id: guiSettings
    }

    function enablePopupShield(enable, opacity = 0.2) {
        popupShield.opacity = opacity
        popupShield.visible = enable
    }

    function showSettingsDrawer() {
        settingsLoader.show()
    }

    function showSwitchUserDrawer() {
        switchUserLoader.show()
    }

    function openLink(link, containingText = "", openByDid = "", warning = "") {
        if (link.startsWith("@")) {
            console.debug("@-MENTION:", link)
            getSkywalker(openByDid).getDetailedProfile(link.slice(1))
        } else if (link.startsWith("did:")) {
            console.debug("DID-MENTION:", link)
            getSkywalker(openByDid).getDetailedProfile(link)
        } else if (UnicodeFonts.isHashtag(link)) {
            console.debug("#-TAG:", link)
            viewSearchView(link)
        } else if (UnicodeFonts.isHashCashtag(link)) {
            console.debug("#$-TAG:", link)
            viewSearchView(link.slice(1))
        } else if (getSkywalker(openByDid).chat?.isJoinLinkUri(link)) {
            console.debug("JOIN LINK:", link)
            viewJoinLink(link)
        } else {
            getLinkUtils(openByDid).openLink(link, containingText, warning)
        }
    }

    function showStartupStatus() {
        let component = guiSettings.createComponent("StartupStatus.qml")
        let page = component.createObject(root)
        page.setStatus(qsTr("Connecting"))
        pushStack(page, StackView.Immediate)
    }

    function setStartupStatus(msg) {
        let item = currentStackItem()

        if (item instanceof StartupStatus)
            item.setStatus(msg)
    }

    function closeLoginPage() {
        let item = currentStackItem()

        if (item instanceof Login)
            popStack()
    }

    function closeStartupStatus() {
        let item = currentStackItem()

        if (item instanceof StartupStatus)
            popStack()
    }

    function showAbout() {
        let component = guiSettings.createComponent("About.qml")
        let page = component.createObject(root)
        page.onClosed.connect(() => { popStack() })
        pushStack(page)
    }

    function signIn() {
        let component = guiSettings.createComponent("SignIn.qml")
        let page = component.createObject(root)
        page.onSignIn.connect(() => {
            popStack()

            const userSettings = skywalker.getUserSettings()
            const userList = userSettings.getUserList()

            if (userList.length > 0) {
                selectUser()
                return
            }

            newUser()
        })
        pushStack(page, StackView.Immediate)
    }

    function loginUser(useOAuth, host, handle, did, error="", msg="", password="") {
        console.debug("login, host:", host, "handle:", handle, "did:", did)
        let component = guiSettings.createComponent("Login.qml")
        let page = component.createObject(root, {
                host: host,
                user: handle,
                did: did,
                errorCode: error,
                errorMsg: msg,
                password: password,
                useOAuth: useOAuth
        })
        page.onCanceled.connect(() => {
                popStack()
                signIn()
        })
        page.onAccepted.connect((useOAuth, host, handle, password, did, rememberPassword, authFactorToken,
                                 setAdvancedSettings, serviceAppView, serviceChat, serviceVideoHost, serviceVideoDid) => {
                // With OAuth the user gets redirected to the login web page.
                // If the users pressed back, then we want to current login page to show, so
                // do not pop it from the stack.
                if (!useOAuth)
                    popStack()

                skywalkerLogin(useOAuth, host, handle, did, password, rememberPassword, authFactorToken,
                               setAdvancedSettings, serviceAppView, serviceChat, serviceVideoHost, serviceVideoDid)
        })
        pushStack(page)
    }

    function newUser() {
        let component = guiSettings.createComponent("Login.qml")
        let page = component.createObject(root)
        page.onCanceled.connect(() => {
                popStack()
                signIn()
        })
        page.onAccepted.connect((useOAuth, host, handle, password, did, rememberPassword, _authFactorToken,
                                 setAdvancedSettings, serviceAppView, serviceChat, serviceVideoHost, serviceVideoDid) => {
                if (!useOAuth)
                    popStack()

                skywalkerLogin(useOAuth, host, handle, "", password, rememberPassword, "",
                               setAdvancedSettings, serviceAppView, serviceChat, serviceVideoHost, serviceVideoDid)
        })

        pushStack(page)
    }

    function selectUser() {
        const userSettings = skywalker.getUserSettings()
        const userList = userSettings.getUserListWithAddAccount()

        let component = guiSettings.createComponent("SelectSignInUser.qml")
        let page = component.createObject(root, { userList: userList })
        page.onCanceled.connect(() => {
                popStack()

                if (!skywalker.isSignedIn())
                    signIn()
        })
        page.onSelectedUser.connect((profile) => {
                popStack()

                if (skywalker.isSignedIn() && profile.did === skywalker.getUserDid())
                    return
                else
                    signOutCurrentUser()

                if (!profile.did) {
                    newUser()
                    return
                }

                skywalker.switchUser(profile.did)

                if (skywalker.resumeAndRefreshSession()) {
                    showStartupStatus()
                }
                else {
                    if (userSettings.getRememberPassword(profile.did)) {
                        const host = userSettings.getHost(profile.did)
                        requestSavedPasswordLogin(host, profile.handle, profile.did)
                    }
                    else {
                        const host = userSettings.getHost(profile.did)
                        const useOAuth = userSettings.getOAuthEnabled(profile.did)
                        loginUser(useOAuth, host, profile.handle, profile.did)
                    }
                }
        })
        page.onDeletedUser.connect((profile) => {
                popStack()

                if (profile.did) {
                    if (profile.did === skywalker.getUserDid())
                        signOutCurrentUser()
                    else
                        skywalker.getSessionManager().deleteSession(profile.did)

                    let userSettings = skywalker.getUserSettings()
                    userSettings.removeUser(profile.did)
                }

                if (!skywalker.isSignedIn())
                    selectUser()
        })
        page.onResetUser.connect((profile) => {
                if (profile.did) {
                    if (profile.did === skywalker.getUserDid())
                        signOutCurrentUser()
                    else
                        skywalker.getSessionManager().deleteSession(profile.did)

                    let userSettings = skywalker.getUserSettings()
                    userSettings.clearTokens(profile.did)
                    skywalker.showStatusMessage(qsTr("Session reset"), QEnums.STATUS_LEVEL_INFO)
                }

                if (!skywalker.isSignedIn())
                    selectUser()
        })
        pushStack(page)
    }

    function skywalkerLogin(useOAuth, host, handle, did, password, rememberPassword, authFactorToken,
                            setAdvancedSettings, serviceAppView, serviceChat, serviceVideoHost, serviceVideoDid) {
        if (useOAuth) {
            // For OAuth we only show the status page after login page tells us to continue.
            skywalker.loginWithOAuth(host, handle, did,
                                     setAdvancedSettings, serviceAppView, serviceChat,
                                     serviceVideoHost, serviceVideoDid)
        } else {
            showStartupStatus()
            const user = did ? did : handle
            skywalker.loginWithPassword(host, user, password, rememberPassword, authFactorToken,
                                        setAdvancedSettings, serviceAppView, serviceChat,
                                        serviceVideoHost, serviceVideoDid)
        }
    }

    function  signOutCurrentUser() {
        skywalker.stopTimelineAutoUpdate()
        getTimelineView().stopSync()
        getFavoritesSwipeView().reset()
        unwindStack()
        destroySearchView()
        // inviteCodeStore.clear()
        skywalker.signOut()
    }

    function composePost(initialText = "", imageSource = "", postByDid = "") {
        let component = guiSettings.createComponent("ComposePost.qml")
        let page = component.createObject(root, {
                postByDid: postByDid,
                initialText: initialText,
                initialImage: imageSource
        })
        page.onClosed.connect(() => { popStack() })
        pushStack(page)
    }

    function composePostEdit(postFeedModel, postIndex) {
        postEditUtils.getEditPostData(postFeedModel, postIndex)
    }

    function doComposePostEdit(draftPostData, replyCount, repostCount, quoteCount, likeCount) {
        if (!Boolean(draftPostData)) {
            skywalker.showStatusMessage(qsTr("Failed to load post for editing."), QEnums.STATUS_LEVEL_ERROR)
            return
        }

        const now = new Date()

        // The minor text edit from Bluesky can be done within 5 mins after posting. Only once.
        const correctionEdit =
            (now - draftPostData[0].indexedAt) < postUtils.CORRECTION_EDIT_INTERVAL_MS &&
            !TimeUtils.isValidDateTime(draftPostData[0].editedAt)

        let component = guiSettings.createComponent("ComposePost.qml")
        let page = component.createObject(root, {
                editPostData: draftPostData,
                editCorrectionMode: correctionEdit,
                beforeEditReplyCount: replyCount,
                beforeEditRepostCount: repostCount,
                beforeEditQuoteCount: quoteCount,
                beforeEditLikeCount: likeCount
        })
        page.onClosed.connect(() => { popStack() })
        pushStack(page)
    }

    function composeVideoPost(initialText, videoSource, isGif, postByDid = "") {
        let component = guiSettings.createComponent("ComposePost.qml")
        let page = component.createObject(root, {
                postByDid: postByDid,
                initialText: initialText,
                initialVideo: videoSource,
                initialVideoIsGif: isGif
        })
        page.onClosed.connect(() => { popStack() })
        pushStack(page)
    }

    function composeReply(replyToUri, replyToCid, replyToText, replyToDateTime, replyToAuthor,
                          replyRootUri, replyRootCid, replyToLanguage, replyToMentionDids, initialText = "", imageSource = "",
                          feedDid = "", feedContext = "", postByDid = "")
    {
        const pu = getPostUtils(postByDid)
        pu.checkPost(replyToUri, replyToCid,
            () => doComposeReply(replyToUri, replyToCid, replyToText, replyToDateTime, replyToAuthor,
                                 replyRootUri, replyRootCid, replyToLanguage, replyToMentionDids,initialText, imageSource,
                                 feedDid, feedContext, postByDid))
    }

    function doComposeReply(replyToUri, replyToCid, replyToText, replyToDateTime, replyToAuthor,
                          replyRootUri, replyRootCid, replyToLanguage, replyToMentionDids, initialText = "", imageSource = "",
                          feedDid = "", feedContext = "", postByDid = "")
    {
        let component = guiSettings.createComponent("ComposePost.qml")
        let page = component.createObject(root, {
                postByDid: postByDid,
                initialText: initialText,
                initialImage: imageSource,
                replyToPostUri: replyToUri,
                replyToPostCid: replyToCid,
                replyRootPostUri: replyRootUri,
                replyRootPostCid: replyRootCid,
                replyToPostText: replyToText,
                replyToPostDateTime: replyToDateTime,
                replyToAuthor: replyToAuthor,
                replyToLanguage: replyToLanguage,
                replyFeedDid: feedDid,
                replyFeedContext: feedContext,
                replyToMentionDids: replyToMentionDids
        })
        page.onClosed.connect(() => { popStack() })
        pushStack(page)
    }

    function composeVideoReply(replyToUri, replyToCid, replyToText, replyToDateTime, replyToAuthor,
                               replyRootUri, replyRootCid, replyToLanguage, replyToMentionDids,
                               initialText, videoSource, isGif, postByDid = "")
    {
        const pu = getPostUtils(postByDid)
        pu.checkPost(replyToUri, replyToCid,
            () => doComposeVideoReply(replyToUri, replyToCid, replyToText, replyToDateTime, replyToAuthor,
                                      replyRootUri, replyRootCid, replyToLanguage, replyToMentionDids,
                                      initialText, videoSource, isGif, postByDid))
    }

    function doComposeVideoReply(replyToUri, replyToCid, replyToText, replyToDateTime, replyToAuthor,
                                 replyRootUri, replyRootCid, replyToLanguage, replyToMentionDids,
                                 initialText, videoSource, isGif, postByDid = "")
    {
        let component = guiSettings.createComponent("ComposePost.qml")
        let page = component.createObject(root, {
                postByDid: postByDid,
                initialText: initialText,
                initialVideo: videoSource,
                initialVideoIsGif: isGif,
                replyToPostUri: replyToUri,
                replyToPostCid: replyToCid,
                replyRootPostUri: replyRootUri,
                replyRootPostCid: replyRootCid,
                replyToPostText: replyToText,
                replyToPostDateTime: replyToDateTime,
                replyToAuthor: replyToAuthor,
                replyToLanguage: replyToLanguage,
                replyToMentionDids: replyToMentionDids
        })
        page.onClosed.connect(() => { popStack() })
        pushStack(page)
    }

    function doComposeQuote(quoteUri, quoteCid, quoteText, quoteDateTime, quoteAuthor,
                            initialText = "", feedDid = "", feedContext = "", quoteByDid = "",
                            copyAndQuote = false)
    {
        let component = guiSettings.createComponent("ComposePost.qml")
        let page = component.createObject(root, {
                postByDid: quoteByDid,
                initialText: initialText,
                openedAsQuotePost: true,
                quoteUri: quoteUri,
                quoteCid: quoteCid,
                quoteText: quoteText,
                quoteDateTime: quoteDateTime,
                quoteAuthor: quoteAuthor,
                quoteFeedDid: feedDid,
                quoteFeedContext: feedContext,
                copyAndQuote: copyAndQuote
        })
        page.onClosed.connect(() => { popStack() })
        pushStack(page)
    }

    function repost(mouseEvent, mouseView, parentView,
                    repostUri, uri, cid, viaUri, viaCid, feedDid, feedContext, text,
                    dateTime, author, embeddingDisabled, plainText, repostByDid = "") {
        const pu = getPostUtils(repostByDid)
        pu.checkPost(uri, cid,
            () => doRepost(mouseEvent, mouseView, parentView,
                           repostUri, uri, cid, viaUri, viaCid, feedDid, feedContext, text,
                           dateTime, author, embeddingDisabled, plainText, repostByDid))
    }

    function doRepost(mouseEvent, mouseView, parentView,
                      repostUri, uri, cid, viaUri, viaCid, feedDid, feedContext, text,
                      dateTime, author, embeddingDisabled, plainText, repostByDid = "") {
        const mousePoint = mouseEvent ?
            mouseView.mapToItem(parentView, mouseEvent.x, mouseEvent.y) :
            mouseView.mapToItem(parentView, 0, 0)

        let component = guiSettings.createComponent("RepostMenu.qml")
        let menu = component.createObject(parentView, { x: mousePoint.x, y: mousePoint.y })
        menu.onClosed.connect(() => { menu.destroy() })

        menu.show(repostUri, uri, cid, viaUri, viaCid, feedDid, feedContext, text,
                  dateTime, author, embeddingDisabled, plainText, repostByDid)
    }

    function quotePost(uri, cid, text, dateTime, author, embeddingDisabled, feedDid = "", feedContext = "", quoteByDid = "") {
        if (embeddingDisabled) {
            skywalker.showStatusMessage(qsTr("Quoting not allowed"), QEnums.STATUS_LEVEL_INFO)
            return
        }

        const pu = getPostUtils(quoteByDid)
        pu.checkPost(uri, cid, () => doComposeQuote(uri, cid, text, dateTime, author, "", feedDid, feedContext, quoteByDid))
    }

    function like(likeUri, uri, cid, viaUri = "", viaCid = "", feedDid = "", feedContext = "", likeByDid = "") {
        const pu = getPostUtils(likeByDid)

        if (!pu)
            return

        if (likeUri)
            pu.undoLike(likeUri, uri, cid, feedDid)
        else
            pu.like(uri, cid, viaUri, viaCid, feedDid, feedContext)
    }

    function likeFeed(likeUri, uri, cid, likeByDid = "") {
        const fu = getFeedUtils(likeByDid)

        if (likeUri)
            fu.undoLike(likeUri, cid)
        else
            fu.like(uri, cid)
    }

    function followByNonActiveUser(mouseEvent, mouseView, parentView, did) {
        return actionByNonActiveUser(mouseEvent, mouseView, parentView, "", did,
                              QEnums.NON_ACTIVE_USER_FOLLOW,
                              (user) => { user.follow() })
    }

    function likeByNonActiveUser(mouseEvent, mouseView, parentView, postUri, viaUri, viaCid) {
        return actionByNonActiveUser(mouseEvent, mouseView, parentView, postUri, "",
                              QEnums.NON_ACTIVE_USER_LIKE,
                              (user) => { user.like(viaUri, viaCid) })
    }

    function bookmarkByNonActiveUser(mouseEvent, mouseView, parentView, postUri) {
        return actionByNonActiveUser(mouseEvent, mouseView, parentView, postUri, "",
                              QEnums.NON_ACTIVE_USER_BOOKMARK,
                              (user) => { user.bookmark() })
    }

    function replyByNonActiveUser(mouseEvent, mouseView, parentView,
                                  replyToUri, replyToCid, replyToText, replyToDateTime, replyToAuthor,
                                  replyRootUri, replyRootCid, replyToLanguage, replyToMentionDids) {
        return actionByNonActiveUser(
                    mouseEvent, mouseView, parentView, replyToUri, "",
                    QEnums.NON_ACTIVE_USER_REPLY,
                    (user) => {
                        if (user.postView.replyDisabled) {
                            console.warn("Reply disabled:", replyToUri)
                            return
                        }

                        composeReply(replyToUri, replyToCid, replyToText, replyToDateTime, replyToAuthor,
                                     replyRootUri, replyRootCid, replyToLanguage, replyToMentionDids,
                                     "", "", "", "", user.profile.did)
                    })
    }

    function repostByNonActiveUser(mouseEvent, mouseView, parentView, postUri, postCid,
                                   text, dateTime, author, embeddingDisabled, viaUri = "", viaCid = "") {
        return actionByNonActiveUser(
                    mouseEvent, mouseView, parentView, postUri, "",
                    QEnums.NON_ACTIVE_USER_REPOST,
                    (user) => { // fist action: repost
                        user.repost(viaUri, viaCid)
                    },
                    (user) => { // second action: quote post
                        if (embeddingDisabled) {
                            console.warn("Embedding disabled:", postUri)
                            return
                        }

                        quotePost(postUri, postCid, text, dateTime, author, embeddingDisabled,
                                  "", "", user.profile.did)
                    })
    }

    function actionByNonActiveUser(mouseEvent, mouseView, parentView, postUri, did, actionType, actionCb, secondActionCb) {
        console.debug("Action:", actionType, "postUri:", postUri, "did:", did)

        if (!skywalker.getSessionManager().hasNonActiveUsers()) {
            console.debug("No non-active users")
            return false
        }

        const mousePoint = mouseView.mapToItem(parentView, 0, mouseEvent ? mouseEvent.y : 0)
        let component = guiSettings.createComponent("NonActiveUsersPopup.qml")
        root.popup = component.createObject(parentView, {
                mouseY: mousePoint.y,
                postUri: postUri,
                did: did,
                action: actionType
            })
        root.popup.onUserClicked.connect((user) => {
                if (actionType === QEnums.NON_ACTIVE_USER_REPLY)
                    destroyPopup()

                actionCb(user)
            })
        root.popup.onRepostClicked.connect((user) => {
                actionCb(user)
            })
        root.popup.onQuoteClicked.connect((user) => {
                destroyPopup()
                secondActionCb(user)
            })
        root.popup.onClosed.connect(() => {
                destroyPopup()
            })
        root.popup.open()

        return true
    }

    function destroyPopup() {
        root.popup.destroy()
        root.popup = null
    }

    function isActiveUser(did) {
        return !did || skywalker.getUserDid() === did
    }

    function showMoreLikeThis(feedUri, feedDid, postUri, postCid, feedContext, interactByDid = "") {
        const fu = getFeedUtils(interactByDid)
        fu.showMoreLikeThis(postUri, postCid, feedUri, feedDid, feedContext)
    }

    function showLessLikeThis(feedUri, feedDid, postUri, postCid, feedContext, interactByDid = "") {
        const fu = getFeedUtils(interactByDid)
        fu.showLessLikeThis(postUri, postCid, feedUri, feedDid, feedContext)
    }

    function muteThread(uri, threadMuted, muteByDid = "") {
        if (!uri) {
            console.warn("Cannot mute thread, empty uri")
            return
        }

        const pu = getPostUtils(muteByDid)

        if (threadMuted)
            pu.unmuteThread(uri)
        else
            pu.muteThread(uri)
    }

    function detachQuote(uri, embeddingUri, embeddingCid, detach, detachByDid = "") {
        const pu = getPostUtils(detachByDid)
        pu.detachQuote(uri, embeddingUri, embeddingCid, detach)
    }

    function hidePostReply(threadgateUri, rootUri, rootCid, uri, replyRestriction, replyRestrictionLists, postHiddenReplies, hideByDid = "") {
        let hidden = postHiddenReplies
        const index = hidden.indexOf(uri)

        if (index < 0) {
            guiSettings.askYesNoQuestion(rootContent,
                qsTr("Do you want to move this reply to the hidden section at the bottom of your thread (in next post thread views), and mute notifications both for yourself and others?"),
                () => {
                    hidden.push(uri)
                    hidePostReplyContinue(threadgateUri, rootUri, rootCid, uri, replyRestriction, replyRestrictionLists, hidden, hideByDid)
                })
        }
        else {
            hidden.splice(index, 1)
            hidePostReplyContinue(threadgateUri, rootUri, rootCid, uri, replyRestriction, replyRestrictionLists, hidden, hideByDid)
        }
    }

    function hidePostReplyContinue(threadgateUri, rootUri, rootCid, uri, replyRestriction, replyRestrictionLists, postHiddenReplies, hideByDid = "") {
        const allowMentioned = Boolean(replyRestriction & QEnums.REPLY_RESTRICTION_MENTIONED)
        const allowFollower = Boolean(replyRestriction & QEnums.REPLY_RESTRICTION_FOLLOWER)
        const allowFollowing = Boolean(replyRestriction & QEnums.REPLY_RESTRICTION_FOLLOWING)
        const allowNobody = Boolean(replyRestriction === QEnums.REPLY_RESTRICTION_NOBODY)
        const pu = getPostUtils(hideByDid)

        if (postHiddenReplies.length === 0 && threadgateUri && replyRestriction === QEnums.REPLY_RESTRICTION_NONE) {
            pu.undoThreadgate(threadgateUri, rootCid)
        }
        else {
            pu.addThreadgate(rootUri, rootCid, allowMentioned, allowFollower, allowFollowing,
                                    replyRestrictionLists, allowNobody, postHiddenReplies)
        }
    }

    function gateRestrictions(threadgateUri, rootUri, rootCid, uri, replyRestriction, replyRestrictionLists, postHiddenReplies, restrictByDid = "") {
        const sw = getSkywalker(restrictByDid)
        const pu = getPostUtils(restrictByDid)

        const restrictionsListModelId = sw.createListListModel(QEnums.LIST_TYPE_ALL, QEnums.LIST_PURPOSE_CURATE, sw.getUserDid())
        sw.getListList(restrictionsListModelId)
        pu.setAllowListUris(replyRestrictionLists)

        let component = guiSettings.createComponent("AddReplyRestrictions.qml")
        let restrictionsPage = component.createObject(currentStackItem(), {
                userDid: restrictByDid,
                rootUri: rootUri,
                postUri: uri,
                restrictReply: replyRestriction !== QEnums.REPLY_RESTRICTION_NONE,
                allowMentioned: replyRestriction & QEnums.REPLY_RESTRICTION_MENTIONED,
                allowFollower: replyRestriction & QEnums.REPLY_RESTRICTION_FOLLOWER,
                allowFollowing: replyRestriction & QEnums.REPLY_RESTRICTION_FOLLOWING,
                allowLists: pu.allowLists,
                allowListIndexes: pu.allowListIndexes,
                allowListUrisFromDraft: pu.allowListUris,
                listModelId: restrictionsListModelId
        })
        restrictionsPage.onAccepted.connect(() => {
                if (restrictionsPage.restrictReply === Boolean(replyRestriction !== QEnums.REPLY_RESTRICTION_NONE) &&
                    restrictionsPage.allowMentioned === Boolean(replyRestriction & QEnums.REPLY_RESTRICTION_MENTIONED) &&
                    restrictionsPage.allowFollower === Boolean(replyRestriction & QEnums.REPLY_RESTRICTION_FOLLOWER) &&
                    restrictionsPage.allowFollowing === Boolean(replyRestriction & QEnums.REPLY_RESTRICTION_FOLLOWING) &&
                    !checkRestrictionListsChanged(getReplyRestrictionListUris(restrictionsListModelId, restrictionsPage.allowLists, restrictionsPage.allowListIndexes, restrictByDid), pu))
                {
                    console.debug("No reply restriction change!")
                }
                else if (threadgateUri && !restrictionsPage.restrictReply && postHiddenReplies.length === 0) {
                    pu.undoThreadgate(threadgateUri, rootCid)
                }
                else {
                    const allowLists = getReplyRestrictionLists(restrictionsListModelId, restrictionsPage.allowLists, restrictionsPage.allowListIndexes, restrictByDid)
                    const allowNobody = Boolean(restrictionsPage.restrictReply && !restrictionsPage.allowMentioned && !restrictionsPage.allowFollower && !restrictionsPage.allowFollowing && (allowLists.length === 0))

                    pu.addThreadgate(rootUri, rootCid,
                                            restrictionsPage.allowMentioned,
                                            restrictionsPage.allowFollower,
                                            restrictionsPage.allowFollowing,
                                            allowLists, allowNobody, postHiddenReplies)
                }

                if (restrictionsPage.prevAllowQuoting !== restrictionsPage.allowQuoting) {
                    const detachedUris = restrictionsPage.postgate.detachedEmbeddingUris

                    if (!restrictionsPage.postgate.isNull() && detachedUris.length === 0 && restrictionsPage.allowQuoting)
                        pu.undoPostgate(uri)
                    else
                        pu.addPostgate(uri, !restrictionsPage.allowQuoting, detachedUris)
                }
                else {
                    console.debug("No postgate change")
                }

                restrictionsPage.close()
                sw.removeListListModel(restrictionsListModelId)
        })
        restrictionsPage.onRejected.connect(() => {
                restrictionsPage.close()
                sw.removeListListModel(restrictionsListModelId)
        })
        restrictionsPage.open()
    }

    function checkRestrictionListsChanged(uris, pu) {
        if (uris.length !== pu.allowListUris.length)
            return true

        for (let i = 0; i < uris.length; ++i) {
            if (uris[i] !== pu.allowListUris[i])
                return true
        }

        return false
    }

    function getReplyRestrictionLists(restrictionsListModelId, allowLists, allowListIndexes, restrictByDid = "") {
        const sw = getSkywalker(restrictByDid)
        const pu = getPostUtils(restrictByDid)
        pu.allowListViews = []

        for (let i = 0; i < allowLists.length; ++i) {
            if (allowLists[i]) {
                let model = sw.getListListModel(restrictionsListModelId)
                const listView = model.getEntry(allowListIndexes[i])
                pu.allowListViews.push(listView)
            }
        }

        return pu.allowListViews
    }

    function getReplyRestrictionListUris(restrictionsListModelId, allowLists, allowListIndexes, restrictByDid = "") {
        const sw = getSkywalker(restrictByDid)
        let uris = []

        for (let i = 0; i < allowLists.length; ++i) {
            if (allowLists[i]) {
                let model = sw.getListListModel(restrictionsListModelId)
                const listView = model.getEntry(allowListIndexes[i])
                uris.push(listView.uri)
            }
        }

        console.debug("Restriction lists:", uris)
        return uris
    }

    function deletePost(uri, cid, deleteByDid = "") {
        const pu = getPostUtils(deleteByDid)
        pu.deletePost(uri, cid)
    }

    function pinPost(uri, cid, pinByDid = "") {
        const sw = getSkywalker(pinByDid)
        const profUtils = getProfileUtils(pinByDid)
        const did = sw.getUserDid()
        profUtils.setPinnedPost(did, uri, cid)
    }

    function unpinPost(cid, pinByDid = "") {
        const sw = getSkywalker(pinByDid)
        const profUtils = getProfileUtils(pinByDid)
        const did = sw.getUserDid()
        profUtils.clearPinnedPost(did, cid)
    }

    function showBlockMuteDialog(blockUser, author, okCb, blockByDid = "") {
        let component = guiSettings.createComponent("BlockMuteUser.qml")
        let dialog = component.createObject(root, { blockUser: blockUser, author: author })
        dialog.onAccepted.connect(() => {
            const today = new Date()

            if (dialog.expiresAt <= today)
                root.getSkywalker(blockByDid).showStatusMessage(qsTr("Already expired"), QEnums.STATUS_LEVEL_ERROR)
            else
                okCb(dialog.expiresAt)

            dialog.close()
        })
        dialog.onRejected.connect(() => dialog.close())
        dialog.open()
    }

    function muteAuthor(author, muteByDid = "") {
        let gu = getGraphUtils(muteByDid)
        const authorToMute = author
        showBlockMuteDialog(false, author, (expiresAt) => gu.mute(authorToMute, expiresAt), muteByDid)
    }

    function unmuteAuthor(authorDid, muteByDid = "") {
        let gu = getGraphUtils(muteByDid)
        gu.unmute(authorDid)
    }

    function blockAuthor(author, blockByDid = "") {
        let gu = getGraphUtils(blockByDid)
        let did = author.did
        showBlockMuteDialog(true, author, (expiresAt) => gu.block(did, expiresAt), blockByDid)
    }

    function unblockAuthor(authorDid, blockingUri, blockByDid = "") {
        let gu = getGraphUtils(blockByDid)
        gu.unblock(authorDid, blockingUri)
    }

    function followAuthor(author, feedPostUri = "", feedDid = "", feedContext = "", followByDid = "") {
        let gu = getGraphUtils(followByDid)
        gu.follow(author, feedPostUri, feedDid, feedContext)
    }

    function unfollowAuthor(authorDid, followingUri, feedPostUri = "", feedDid = "", followByDid = "") {
        let gu = getGraphUtils(followByDid)
        gu.unfollow(authorDid, followingUri)
    }

    function viewPostThread(did, modelId, postEntryIndex) {
        console.debug("View post thread:", did)
        let component = guiSettings.createComponent("PostThreadView.qml")
        let view = component.createObject(root, {
                userDid: did,
                modelId: modelId,
                postEntryIndex: postEntryIndex })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(view)
    }

    function savePhoto(sourceUrl) {
        postUtils.savePhoto(sourceUrl)
    }

    function sharePhotoToApp(sourceUrl) {
        postUtils.sharePhotoToApp(sourceUrl)
    }

    function viewFullWebTile(tileUri) {
        let component = guiSettings.createComponent("FullWebTile.qml")
        let view = component.createObject(root, { tileUri: tileUri })
        view.onClosed.connect(() => {
            popStack()

            // NOTE: this assumes we only have 1 WebView instance at a time.
            utils.clearAllWebViewData()
        })
        pushStack(view)
    }

    function viewFullImage(imageList, currentIndex, previewImage, closeCb) {
        let component = guiSettings.createComponent("FullImageView.qml")
        let view = component.createObject(root, {
                images: imageList,
                imageIndex: currentIndex,
                previewImage: previewImage
        })
        view.onClosed.connect((imgIndex) => {
            const closeFunc = () => root.popStack(null, StackView.Immediate)

            if (closeCb)
                closeCb(imgIndex, closeFunc)
            else
                closeFunc()
        })
        view.onSaveImage.connect((sourceUrl) => { savePhoto(sourceUrl) })
        view.onShareImage.connect((sourceUrl) => { sharePhotoToApp(sourceUrl) })
        pushStack(view, StackView.Immediate)
    }

    function viewFullAnimatedImage(imageUrl, imageTitle, previewImage, closeCb) {
        let component = guiSettings.createComponent("FullAnimatedImageView.qml")
        let view = component.createObject(root, {
                imageUrl: imageUrl,
                imageTitle: imageTitle,
                previewImage: previewImage
        })
        view.onClosed.connect(() => {
            popStack(null, StackView.Immediate)

            if (closeCb)
                closeCb()
        })
        pushStack(view, StackView.Immediate)
    }

    function saveVideo(videoSource, playlistUrl) {
        if (videoSource && videoSource.startsWith("file://")) {
            videoUtils.copyVideoToGallery(videoSource.slice(7))
        }
        else if (playlistUrl.endsWith(".m3u8")) {
            m3u8Reader.getVideoStream(playlistUrl)
            skywalker.showStatusMessage(qsTr("Saving video"), QEnums.STATUS_LEVEL_INFO, 60)
        }
        else {
            skywalker.showStatusMessage(qsTr(`Cannot save: ${videoView.playlistUrl}`), QEnums.STATUS_LEVEL_ERROR)
        }
    }

    function viewFullVideo(videoView, previewImage, closeCb) {
        let component = guiSettings.createComponent("FullVideoView.qml")
        let view = component.createObject(root, { videoView: videoView, previewImage: previewImage })
        view.onClosed.connect(() => {
            popStack(null, StackView.Immediate)

            if (closeCb)
                closeCb()
        })
        pushStack(view, StackView.Immediate)
    }

    function viewHomePage() {
        rootContent.currentIndex = rootContent.homePageIndex
    }

    function viewNotifications() {
        rootContent.currentIndex = rootContent.notificationIndex
        const unread = skywalker.getSessionManager().activeUserUnreadNotificationCount

        if (unread > 0) {
            const loadCount = Math.min(100, Math.max(skywalker.NOTIFICATION_PAGE_SIZE, unread))
            skywalker.getNotifications(loadCount, true, false, true)
            skywalker.getNotifications(loadCount, false, true, true)

            let view = getNotificationView()
            view.showOwnNotificationsTab()
        }
        else {
            if (skywalker.notificationListModel.rowCount() === 0)
                skywalker.getNotifications(skywalker.NOTIFICATION_PAGE_SIZE, false, false)

            if (skywalker.mentionListModel.rowCount() === 0)
                skywalker.getNotifications(skywalker.NOTIFICATION_PAGE_SIZE, false, true)

            let view = getNotificationView()
            view.showFirstTabWithUnreadNotifications()
        }
    }

    function viewChat(refreshIfNeeded = true) {
        rootContent.currentIndex = rootContent.chatIndex
        console.debug("Unread accepted:", skywalker.chat.acceptedConvoListModel.unreadCount, "request:", skywalker.chat.requestConvoListModel.unreadCount)
        getChatView().startView()

        if (!refreshIfNeeded)
            return

        if (!skywalker.chat.convosLoaded(QEnums.CONVO_STATUS_REQUEST) || skywalker.chat.requestConvoListModel.unreadCount > 0)
            skywalker.chat.getConvos(QEnums.CONVO_STATUS_REQUEST)

        if (!skywalker.chat.convosLoaded(QEnums.CONVO_STATUS_ACCEPTED) || skywalker.chat.acceptedConvoListModel.unreadCount > 0)
            skywalker.chat.getConvos(QEnums.CONVO_STATUS_ACCEPTED)
    }

    function viewJoinLink(link) {
        let component = guiSettings.createComponent("JoinLinkPreviewDialog.qml")
        let dialog = component.createObject(root, { joinUri: link })
        dialog.onRejected.connect(() => dialog.close())
        dialog.open()
    }

    function startConvo(text) {
        viewChat(false)
        getChatView().addConvo(text)
    }

    function openConvo(convo) {
        viewChat(false)
        getChatView().viewMessages(convo, true)
    }

    function createSearchView() {
        let searchComponent = guiSettings.createComponent("SearchView.qml")
        let searchView = searchComponent.createObject(root,
                { skywalker: skywalker, timeline: getTimelineView(), })
        searchView.onMemoryFreed.connect(() => { destroySearchView() })
        searchView.onClosed.connect(() => { rootContent.currentIndex = rootContent.homePageIndex })
        searchStack.push(searchView)
    }

    function destroySearchView() {
        if (searchStack.depth > 0) {
            let item = searchStack.get(0)
            item.forceDestroy()
            searchStack.clear()
        }
    }

    function viewSearchView(searchText = "", searchScope = "") {
        rootContent.currentIndex = rootContent.searchIndex
        let view = getSearchView()
        unwindStack()
        view.show(searchText, searchScope)
    }

    function viewSearchViewFeed(searchFeed) {
        rootContent.currentIndex = rootContent.searchIndex
        let view = getSearchView()
        unwindStack()
        view.showSearchFeed(searchFeed)
    }

    function viewFollowingFeed() {
        viewHomePage()
        unwindStack()
        favoritesTabBar.setCurrentIndex(0)
    }

    function viewPostFeed(feed, viewByDid = "") {
        const sw = getSkywalker(viewByDid)
        const modelId = sw.createPostFeedModel(feed)
        sw.getFeed(modelId)
        let component = guiSettings.createComponent("PostFeedView.qml")
        let view = component.createObject(root, { userDid: viewByDid, modelId: modelId })
        view.onClosed.connect(() => { popStack() })
        root.pushStack(view)
    }

    function viewMediaFeed(model, index, previewIndex, previewImg, closeCb = (newIndex, mediaIndex, cb) => { root.popStack(null, StackView.Immediate) }, viewByDid = "") {
        console.debug("View media feed:", model.feedName, "index:", index, "previewIndex:", previewIndex, previewImg)
        let component = guiSettings.createComponent("MediaFeedView.qml")
        let view = component.createObject(root, {
                userDid: viewByDid,
                model: model,
                startIndex: index,
                previewIndex: previewIndex,
                previewImage: previewImg})
        view.onClosed.connect(() => {
            const mediaIndex = view.currentItem ? view.currentItem.currentMediaIndex : 0
            console.debug("Close media feed:", model.feedName, "index:", view.currentIndex, "mediaIndex:", mediaIndex)
            const closeFunc = () => root.popStack(null, StackView.Immediate)
            closeCb(view.currentIndex, mediaIndex, closeFunc)
        })
        root.pushStack(view, StackView.Immediate)
    }

    function viewPostVersions(postUri, viewByDid = "") {
        const sw = getSkywalker(viewByDid)
        const modelId = sw.createPostVersionsFeedModel(postUri)
        sw.getPostVersionsFeed(modelId)
        let component = guiSettings.createComponent("PostVersionsView.qml")
        let view = component.createObject(root, { userDid: viewByDid, modelId: modelId })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        root.pushStack(view)
    }

    function viewQuotePostFeed(quoteUri, viewByDid = "") {
        const sw = getSkywalker(viewByDid)
        const modelId = sw.createQuotePostFeedModel(quoteUri, SortOrder.TOP)
        sw.getQuotesFeed(modelId)
        let component = guiSettings.createComponent("QuotePostFeedView.qml")
        let view = component.createObject(root, { userDid: viewByDid, topModelId: modelId, quoteUri: quoteUri })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        root.pushStack(view)
    }

    function viewQuoteChain(uri, viewByDid = "") {
        const sw = getSkywalker(viewByDid)
        const modelId = sw.createQuoteChainPostFeedModel(uri)
        sw.getQuoteChain(modelId)
        let component = guiSettings.createComponent("QuoteChainPostFeedView.qml")
        let view = component.createObject(root, { userDid: viewByDid, modelId: modelId })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        root.pushStack(view)
    }

    function viewAlsoLikedPostFeed(postUri, viewByDid = "") {
        const sw = getSkywalker(viewByDid)
        const modelId = sw.createAlsoLikedPostFeedModel(postUri)
        sw.getAlsoLikedFeed(modelId)
        let component = guiSettings.createComponent("AlsoLikedPostFeedView.qml")
        let view = component.createObject(root, { userDid: viewByDid, modelId: modelId })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        root.pushStack(view)
    }

    function viewListByUri(listUri, viewPosts, viewByDid = "") {
        const gu = getGraphUtils(viewByDid)
        gu.getListView(listUri, viewPosts)
    }

    function viewList(list, viewByDid = "") {
        switch (list.purpose) {
        case QEnums.LIST_PURPOSE_CURATE:
            viewPostListFeed(list, viewByDid)
            break
        case QEnums.LIST_PURPOSE_MOD:
            viewListFeedDescription(list, viewByDid)
            break
        }
    }

    function viewPostListFeed(list, viewByDid = "") {
        const sw = getSkywalker(viewByDid)
        const modelId = sw.createPostFeedModel(list)
        sw.getListFeed(modelId)
        let component = guiSettings.createComponent("PostFeedView.qml")
        let view = component.createObject(root, { userDid: viewByDid, modelId: modelId })
        view.onClosed.connect(() => { popStack() })
        root.pushStack(view)
    }

    function viewStarterPack(starterPack, viewByDid = "") {
        let component = guiSettings.createComponent("StarterPackView.qml")
        let view = component.createObject(root, {
                    userDid: viewByDid,
                    starterPack: starterPack })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        root.pushStack(view)
    }

    function viewAuthor(profile, labelPrefsListUri, modelId, viewByDid) {
        let component = guiSettings.createComponent("AuthorView.qml")
        let view = component.createObject(root, {
                userDid: viewByDid,
                author: profile,
                modelId: modelId,
                showLabelPrefsForListUri: labelPrefsListUri
        })
        view.onClosed.connect(() => { popStack() })
        pushStack(view)
    }

    function viewAuthorList(modelId, title, description = "", showFollow = true, showActivitySubscription = false, viewByDid = "") {
        let component = guiSettings.createComponent("AuthorListView.qml")
        let view = component.createObject(root, {
                title: title,
                modelId: modelId,
                userDid: viewByDid,
                description: description,
                showFollow: showFollow,
                showActivitySubscription: showActivitySubscription
        })
        view.onClosed.connect(() => { popStack() })
        pushStack(view)
        getSkywalker(viewByDid).getAuthorList(modelId)
    }

    function viewAuthorListByUser(viewByDid, modelId, title) {
        viewAuthorList(modelId, title, "", true, false, viewByDid)
    }

    function viewTrustedVerifiers(viewByDid = "") {
        let verifcationUtils = skywalker.getVerificationUtils()
        let listUri = verifcationUtils.getListUri()
        let modelId = skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_TRUSTED_VERIFIERS, listUri)

        let component = guiSettings.createComponent("AuthorListView.qml")
        let view = component.createObject(root, {
                title: qsTr("Trusted Verifiers"),
                modelId: modelId,
                userDid: viewByDid,
                description: qsTr("Verifiers you trust in addition to Bluesky trusted verifiers."),
                showFollow: false,
                showDescription: false,
                allowDeleteItem: true,
                allowAddItem: true,
                maxItems: verifcationUtils.MAX_VERIFIERS,
                sideBarButtonSvg: SvgOutline.help,
                sideBarButtonName: qsTr("help")
        })
        view.onSideBarButtonClicked.connect(() =>
            guiSettings.notice(root, qsTr(
                "These badges will be shown for users verified by:<br><br>" +
                "<img src=\"/images/verified_check.svg\" align=\"middle\" width=\"16\" height=\"16\"/>&nbsp; Bluesky trusted verfier<br>" +
                "<img src=\"/images/verified_check_pink.svg\" align=\"middle\" width=\"16\" height=\"16\"/>&nbsp; Verfier trusted by you<br><br>" +
                "For verifiers these badges will be shown:<br><br>" +
                "<img src=\"/images/verifier_check.svg\" align=\"middle\" width=\"16\" height=\"16\"/>&nbsp; Bluesky trusted<br>" +
                "<img src=\"/images/verifier_check_pink.svg\" align=\"middle\" width=\"16\" height=\"16\"/>&nbsp; Trusted by you"
            ))
        )
        view.onClosed.connect(() => { popStack() })
        pushStack(view)
        getSkywalker(viewByDid).getAuthorList(modelId, verifcationUtils.MAX_VERIFIERS)
    }

    function viewSimpleAuthorList(title, profiles, viewedByDid = "") {
        let component = guiSettings.createComponent("SimpleAuthorListPage.qml")
        let view = component.createObject(root, {
                title: title,
                userDid: viewedByDid,
                model: profiles
        })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(view)
    }

    function viewConvoAuthorList(chatAuthorListType, convo, viewedByDid = "") {
        let component = guiSettings.createComponent("ChatAuthorListView.qml")
        let view = component.createObject(root, {
                userDid: viewedByDid,
                convo: convo,
                type: chatAuthorListType
        })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(view)
    }

    function lockGroupConvo(convoId) {
        guiSettings.askYesNoQuestion(
            root,
            qsTr("Locking a group chat will prohibit members to send new messages. They can still read the chat history. Do you want to lock the group chat?"),
            () => skywalker.chat.lockGroupConvo(convoId))
    }

    function cancelJoinRequest(convo) {
        guiSettings.askYesNoQuestion(
            root,
            qsTr(`Do you want to cancel your request to join ${convo.group.name} ?`),
            () => skywalker.chat.withdrawJoinRequest(convo.id))
    }

    function editGroupName(convo) {
        let component = guiSettings.createComponent("NewGroupChatDialog.qml")
        let dialog = component.createObject(root, { convo: convo })

        dialog.onAccepted.connect(() => {
            const name = dialog.getText()

            if (name && name !== convo.name)
                skywalker.chat.editGroupConvo(convo.id, name)

            dialog.close()
            page.closed()
        })

        dialog.onRejected.connect(() => dialog.close())
        dialog.open()
    }

    function createOrEditJoinLink(convo, showLinkAfter = true) {
        let component = guiSettings.createComponent("NewInviteLink.qml")
        let dialog = component.createObject(root, { convo: convo })

        dialog.onAccepted.connect(() => {
            const group = dialog.convo.group
            const joinLink = group.joinLinkView

            if (joinLink.enabledStatus === QEnums.JOIN_LINK_ENABLED_STATUS_DISABLED)
                skywalker.chat.createJoinLink(convo.id, dialog.joinRule, dialog.requireApproval)
            else
                skywalker.chat.editJoinLink(convo.id, dialog.joinRule, dialog.requireApproval)

            dialog.close()

            if (showLinkAfter)
                showJoinLink(convo)
        })

        dialog.onRejected.connect(() => dialog.close())
        dialog.open()
    }

    function showJoinLink(convo) {
        let component = guiSettings.createComponent("InviteLink.qml")
        let dialog = component.createObject(root, { convo: convo })

        dialog.onRejected.connect(() => dialog.close())
        dialog.open()
    }

    function viewUserLists(listsModelId, starterPacksModelId) {
        let component = guiSettings.createComponent("UserListsPage.qml")
        let page = component.createObject(root, {
                listsModelId: listsModelId,
                starterPacksModelId: starterPacksModelId
        })
        page.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(page)
        skywalker.getListList(listsModelId)
        skywalker.getStarterPackList(starterPacksModelId)
    }

    function viewWebTilesPage() {
        let component = guiSettings.createComponent("WebTilePage.qml")
        let page = component.createObject(root, {
                userDid: skywalker.getUserDid()
            })
        page.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(page)
    }

    function viewModerationInbox(showSubjects = false) {
        const reportModelId = skywalker.createOzoneReportListModel(OzoneInboxFilter.ALL)
        const subjectModelId = skywalker.createOzoneSubjectListModel(OzoneInboxFilter.ALLs)

        let component = guiSettings.createComponent("ModerationInbox.qml")
        let page = component.createObject(root, {
                reportModelId: reportModelId,
                subjectModelId: subjectModelId
        })
        page.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(page)

        if (showSubjects)
            page.showAccountTab()
    }

    function viewModerationLists(modelId) {
        let component = guiSettings.createComponent("ModerationListsPage.qml")
        let page = component.createObject(root, {
                modelId: modelId
        })
        page.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(page)
        skywalker.getListList(modelId)
    }

    function viewFeedDescription(feed, viewByDid = "") {
        let component = guiSettings.createComponent("FeedDescriptionView.qml")
        let view = component.createObject(root, { feed: feed, userDid: viewByDid })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(view)
    }

    function viewListFeedDescription(list, viewByDid = "") {
        let component = guiSettings.createComponent("ListFeedDescriptionView.qml")
        let view = component.createObject(root, { list: list, skywalker: skywalker })
        view.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(view)
    }

    function viewContentFilterStats(postFeedModel) {
        let userSettings = skywalker.getUserSettings()

        if (!userSettings.contentFilterStatsEnabled) {
            skywalker.showStatusMessage(qsTr("Filter posts tracking is disabled. Enable in Moderation menu."), QEnums.STATUS_LEVEL_INFO, 5)
            return
        }

        const statsModel = postFeedModel.createContentFilterStatsModel()
        let component = guiSettings.createComponent("ContentFilterStatsView.qml")
        let view = component.createObject(root, { model: statsModel, sideBarSubTitle: postFeedModel.feedName })
        view.onClosed.connect(() => { popStack() })
        pushStack(view)
    }

    function editSettings() {
        let component = guiSettings.createComponent("SettingsForm.qml")
        let form = component.createObject(root)
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function editAdvancedSettings(did = "") {
        let component = guiSettings.createComponent("AdvancedSettingsForm.qml")
        let form = did === "" ?
                component.createObject(root) :
                component.createObject(root, { userDid: did })
        form.onClosed.connect(() => { popStack() })
        pushStack(form)
    }

    function editChatSettings() {
        let component = guiSettings.createComponent("SettingsForm.qml")
        let form = component.createObject(root, { allVisible: false, onlyChatVisible: true })
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function editNotificationSettings() {
        let component = guiSettings.createComponent("SettingsForm.qml")
        let form = component.createObject(root, { allVisible: false, onlyNotificationVisible: true })
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function editContentFilterSettings() {
        let component = guiSettings.createComponent("ContentFilterSettings.qml")
        let contentGroupListModel = skywalker.getGlobalContentGroupListModel()
        let labelerModelId = skywalker.createAuthorListModel(QEnums.AUTHOR_LIST_LABELERS, "")
        let form = component.createObject(root, {
                globalLabelModel: contentGroupListModel,
                labelerAuthorListModelId: labelerModelId })
        form.onClosed.connect(() => { popStack() })
        pushStack(form)
        skywalker.getAuthorList(labelerModelId)
    }

    function reportAuthor(author, reportByDid = "") {
        let component = guiSettings.createComponent("Report.qml")
        let form = component.createObject(root, { userDid: reportByDid, author: author })
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function reportPost(postUri, postCid, postText, postDateTime, author, reportByDid = "") {
        let component = guiSettings.createComponent("Report.qml")
        let form = component.createObject(root, {
                userDid: reportByDid,
                postUri: postUri,
                postCid: postCid,
                postText: postText,
                postDateTime: postDateTime,
                author: author })
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function reportFeed(feed, reportByDid = "") {
        let component = guiSettings.createComponent("Report.qml")
        let form = component.createObject(root, { userDid: reportByDid, feed: feed })
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function reportList(list, reportByDid = "") {
        let component = guiSettings.createComponent("Report.qml")
        let form = component.createObject(root, { userDid: reportByDid, list: list })
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function reportStarterPack(starterPack, reportByDid = "") {
        let component = guiSettings.createComponent("Report.qml")
        let form = component.createObject(root, { userDid: reportByDid, starterPack: starterPack })
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function reportLivestream(authorStatus, author, reportByDid = "") {
        let component = guiSettings.createComponent("Report.qml")
        let form = component.createObject(root, { userDid: reportByDid, authorStatus: authorStatus, authorStatusAuthor: author })
        form.onClosed.connect(() => { popStack() }) // qmllint disable missing-property
        pushStack(form)
    }

    function newList(listModel, purpose = QEnums.LIST_PURPOSE_UNKNOWN, userDid = "", doneCb = () => {}) {
        const sw = getSkywalker(userDid)
        let component = guiSettings.createComponent("EditList.qml")
        let page = component.createObject(root, {
                skywalker: sw,
                purpose: purpose !== QEnums.LIST_PURPOSE_UNKNOWN ? purpose : listModel.getPurpose()
            })
        page.onListCreated.connect((list) => {
            if (list.isNull()) {
                // This should rarely happen. Let the user refresh.
                sw.showStatusMessage(qsTr("List created. Please refresh page."), QEnums.STATUS_LEVEL_INFO)
            }
            else {
                sw.showStatusMessage(qsTr("List created."), QEnums.STATUS_LEVEL_INFO, 2)

                if (listModel)
                    listModel.prependList(list)
            }

            root.popStack()
            doneCb()
        })
        page.onClosed.connect(() => {
            root.popStack()
            doneCb()
        })
        root.pushStack(page)
    }

    function newStarterPack(starterPackModel, userDid = "", doneCb = () => {}){
        const sw = getSkywalker(userDid)
        let component = guiSettings.createComponent("EditStarterPack.qml")
        let page = component.createObject(root, {
                skywalker: sw
            })
        page.onStarterPackCreated.connect((starterPack) => {
            if (starterPack.isNull()) {
                // This should rarely happen. Let the user refresh.
                sw.showStatusMessage(qsTr("Starter pack created. Please refresh page."), QEnums.STATUS_LEVEL_INFO)
            }
            else {
                sw.showStatusMessage(qsTr("Starter pack created."), QEnums.STATUS_LEVEL_INFO, 2)

                if (starterPackModel)
                    starterPackModel.prependStarterPack(starterPack)
            }

            root.popStack()
            doneCb()
        })
        page.onClosed.connect(() => {
            root.popStack()
            doneCb()
        })
        root.pushStack(page)
    }

    function translateText(text) {
        if (Qt.platform.os === "android") {
            const settings = skywalker.getUserSettings()
            const translateApp = settings.getTranslateApp()

            if (languageUtils.translate(text, translateApp))
                return

            switch (translateApp) {
            case QEnums.TRANSLATE_APP_GOOGLE:
                break
            case QEnums.TRANSLATE_APP_DEEPL:
                //skywalker.showStatusMessage(qsTr("Cannot open DeepL. Did you install it?"), QEnums.STATUS_LEVEL_ERROR)
                guiSettings.notice(root,
                                   qsTr(`Cannot open DeepL. Did you <a href="https://www.deepl.com/en/mobile-apps" style="color: ${guiSettings.linkColor}">install</a> it?`),
                                   "",
                                   () => {},
                                   (link) => root.openLink(link))
                return
            default:
                skywalker.showStatusMessage(qsTr("Cannot open translation app."), QEnums.STATUS_LEVEL_ERROR)
                return
            }
        }

        const lang = Qt.locale().name.split("_")[0]
        const normalized = UnicodeFonts.normalizeToNFKD(text)
        const encoded = encodeURIComponent(normalized)
        const url = `https://translate.google.com/?hl=${lang}&sl=auto&tl=${lang}&text=${encoded}&op=translate`
        linkUtils.openInBrowser(url)
    }

    function getDefaultPostLanguage() {
        return languageUtils.defaultPostLanguage
    }

    function containsLanguageCode(languageList, code) {
        return languageUtils.contains(languageList, code)
    }

    function getFavoritesSwipeView() {
        return homePageStack.get(0)
    }

    function getTimelineView() {
        return getFavoritesSwipeView().itemAt(0)
    }

    function getSearchView() {
        if (searchStack.depth === 0)
            createSearchView()

        return searchStack.get(0)
    }

    function getNotificationView() {
        if (notificationStack.depth === 0)
            createNotificationListView()

        return notificationStack.get(0)
    }

    function getChatView() {
        if (chatStack.depth === 0)
            createChatView()

        return chatStack.get(0)
    }

    function currentStack() {
        return rootContent.children[rootContent.currentIndex]
    }

    function currentStackItem() {
        let stack = currentStack()
        return getStackTopItem(stack)
    }

    function getStackTopItem(stack) {
        if (stack.depth > 0)
            return stack.get(stack.depth - 1)

        return null
    }

    function currentStackIsChat() {
        return rootContent.currentIndex === rootContent.chatIndex
    }

    function popStack(stack = null, operation = StackView.PopTransition) {
        if (!stack)
            stack = currentStack()

        let item = stack.pop(operation)
        item.destroy()

        if (stack === currentStack()) {
            let currentItem = currentStackItem()

            if (currentItem) {
                if (typeof currentItem.uncover === 'function')
                    currentItem.uncover()

                currentItem.forceActiveFocus()
            }
        }

        favoritesTabBar.update()
    }

    function pushStack(item, operation = StackView.PushTransition) {
        let current = currentStackItem()

        if (current && typeof current.cover === 'function')
            current.cover()

        currentStack().pushItem(item, {}, operation)

        // NOTE: forcing acitve focus on the just pushed item seems to fix problems
        // with losing focus in the ComposePost page.
        currentStackItem().forceActiveFocus()

        favoritesTabBar.update()
    }

    function unwindStack(stack = null) {
        if (!stack)
            stack = currentStack()

        while (stack.depth > 1)
            popStack(stack)

        let currentItem = currentStackItem()

        if (currentItem)
            currentItem.forceActiveFocus()
    }

    function getFavoritesTabBar() {
        return favoritesTabBar
    }

    function mustShowSideBar() {
        let settings = skywalker.getUserSettings()

        switch (settings.sideBarType) {
        case QEnums.SIDE_BAR_OFF:
            return false
        case QEnums.SIDE_BAR_LANDSCAPE:
            if (isPortrait)
                return false

            break
        case QEnums.SIDE_BAR_PORTRAIT:
            if (!isPortrait)
                return false

            break
        case QEnums.SIDE_BAR_BOTH:
            break
        }

        return root.width * 0.33 >= guiSettings.sideBarMinWidth
    }

    function getActiveSideBarLeftWidth() {
        return sideBarLeft.active ? sideBarLeft.width + rootSplitView.handleWidth : 0
    }

    function getSideBarWidth() {
        return showSideBar ? rootSplitView.getSideBarWidth() + rootSplitView.handleWidth : 0
    }

    function getMaxContentWidth() {
        return width - getSideBarWidth() - guiSettings.leftMargin - guiSettings.rightMargin
    }

    function setDisplayMode(displayMode) {
        switch (displayMode) {
        case QEnums.DISPLAY_MODE_SYSTEM:
            root.Material.theme = Material.System
            break
        case QEnums.DISPLAY_MODE_LIGHT:
            root.Material.theme = Material.Light
            break
        case QEnums.DISPLAY_MODE_DARK:
            root.Material.theme = Material.Dark
            break
        default:
            root.Material.theme = Material.System
            break
        }
    }

    Material.onThemeChanged: {
        let userSettings = skywalker.getUserSettings()
        const oldDisplayMode = userSettings.getActiveDisplayMode()
        const newDisplayMode = (root.Material.theme === Material.Light ? QEnums.DISPLAY_MODE_LIGHT : QEnums.DISPLAY_MODE_DARK)

        console.debug("Theme changed:", root.Material.theme, "old display mode:", oldDisplayMode, "new:", newDisplayMode)

        userSettings.setDefaultBackgroundColor(Material.background)
        userSettings.setDefaultTextColor(Material.foreground)
        userSettings.setActiveDisplayMode(newDisplayMode)
        userSettings.setCurrentLinkColor(guiSettings.linkColor)
        root.Material.accent = guiSettings.accentColor
        displayUtils.updateBackground()

        // Refreshing the models makes them format text with the new colors (e.g. link color)
        if (oldDisplayMode !== newDisplayMode)
            skywalker.refreshAllModels()
    }

    function getSkywalker(did = "") {
        if (isActiveUser(did))
            return skywalker

        const sw = didSkywalkerMap.get(did)

        if (!sw)
            console.warn("No skywalker for:", did)

        return sw
    }

    function getPostUtils(did = "") {
        if (isActiveUser(did))
            return postUtils

        const pu = didPostUtilsMap.get(did)

        if (!pu)
            console.warn("No postUtils for:", did)

        return pu
    }

    function getPostEditUtils() {
        return postEditUtils
    }

    function getProfileUtils(did = "") {
        if (isActiveUser(did))
            return profileUtils

        const profUtils = didProfileUtilsMap.get(did)

        if (!profUtils)
            console.warn("No profileUtils for:", did)

        return profUtils
    }

    function getGraphUtils(did = "") {
        if (isActiveUser(did))
            return graphUtils

        const gu = didGraphUtilsMap.get(did)

        if (!gu)
            console.warn("No graphUtils for:", did)

        return gu
    }

    function getFeedUtils(did = "") {
        if (isActiveUser(did))
            return feedUtils

        const fu = didFeedUtilsMap.get(did)

        if (!fu)
            console.warn("No feedUtils for:", did)

        return fu
    }

    function getLinkUtils(did = "") {
        if (isActiveUser(did))
            return linkUtils

        const lu = didLinkUtilsMap.get(did)

        if (!lu)
            console.warn("No linkUtils for:", did)

        return lu
    }

    function chatOnStartConvoForMembersOk(convo, msg, moveToMsgId) {
        let component = guiSettings.createComponent("MessagesListView.qml")
        let view = component.createObject(root, { chat: skywalker.chat, convo: convo })
        view.onClosed.connect((lastMessageId) => root.popStack())

        skywalker.chat.getMessages(convo.id, "", moveToMsgId)
        root.pushStack(view)

        if (msg)
            view.addMessage(msg)
    }

    function chatOnStartConvoForMembersFailed(error) {
        skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
    }

    function initHandlers() {
        skywalker.chat.onStartConvoForMembersOk.connect(chatOnStartConvoForMembersOk)
        skywalker.chat.onStartConvoForMembersFailed.connect(chatOnStartConvoForMembersFailed)
        skywalker.favoriteFeeds.onInitialized.connect(showStartupFeed)
    }

    function createNotificationListView() {
        let notificationsComponent = guiSettings.createComponent("NotificationListView.qml")
        let notificationsView = notificationsComponent.createObject(root,
                { skywalker: skywalker, timeline: getTimelineView() })
        notificationsView.onMemoryFreed.connect(() => { destroyNotificationListView() })
        notificationsView.onClosed.connect(() => { rootContent.currentIndex = rootContent.homePageIndex })
        notificationStack.push(notificationsView)
    }

    function destroyNotificationListView() {
        if (notificationStack.depth > 0) {
            let item = notificationStack.get(0)
            item.destroy()
            notificationStack.clear()
        }
    }

    function createChatView() {
        let chatComponent = guiSettings.createComponent("ConvoListView.qml")
        let chatView = chatComponent.createObject(root, { chat: skywalker.chat })
        chatView.onMemoryFreed.connect(() => { destroyChatView() })
        chatView.onClosed.connect(() => { rootContent.currentIndex = rootContent.homePageIndex })
        chatStack.push(chatView)
    }

    function destroyChatView() {
        if (chatStack.depth > 0) {
            let item = chatStack.get(0)
            item.destroy()
            chatStack.clear()
        }
    }

    // DEBUG focus change issues
    // onActiveFocusItemChanged: {
    //     console.debug("Focus changed to:", activeFocusItem)
    //     if (activeFocusItem) {
    //         console.debug("  objectName:", activeFocusItem.objectName)
    //         console.debug("  type:", activeFocusItem.toString())
    //         console.debug("  parent:", activeFocusItem.parent)
    //     }
    // }

    Component.onCompleted: {
        displayUtils.setDevicePixelRatio(Screen.devicePixelRatio);
        console.debug("DPR:", displayUtils.getDevicePixelRatio())
        console.debug("Screen:", Screen.width, "x", Screen.height)
        console.debug("Font pt:", Qt.application.font.pointSize) // qmllint disable missing-property
        console.debug("Font px:", Qt.application.font.pixelSize)
        console.debug(Qt.fontFamilies());
        console.debug("Safe area:", SafeArea.margins.top, SafeArea.margins.bottom, SafeArea.margins.left, SafeArea.margins.right)

        const userSettings = skywalker.getUserSettings()
        setDisplayMode(userSettings.getDisplayMode())

        let homePageComponent = guiSettings.createComponent("FavoritesSwipeView.qml")
        let homePage = homePageComponent.createObject(root, { skywalker: skywalker })
        homePage.onCurrentIndexChanged.connect(() => {
            favoritesTabBar.setCurrentIndex(homePage.currentIndex)
        })
        homePageStack.push(homePage)
        favoritesTabBar.favoritesSwipeView = homePage

        // let chatComponent = guiSettings.createComponent("ConvoListView.qml")
        // let chatView = chatComponent.createObject(root, { chat: skywalker.chat })
        // chatView.onClosed.connect(() => { rootContent.currentIndex = rootContent.homePageIndex })
        // chatStack.push(chatView)

        favoritesTabBar.update()

        initHandlers()

        // NOTE: the user is not yet logged in, but global app settings are available.
        let settings = root.getSkywalker().getUserSettings()
        postButtonRelativeX = settings.getPostButtonRelativeX()
        rootSplitView.init()

        settings.onBackgroundColorChanged.connect(() => displayUtils.updateBackground() )

        // Login or resume previous session is done in onAppIsRunningChanged
        showStartupStatus()
    }
}
