import QtQuick
import QtQuick.Controls
import QtMultimedia
import skywalker

Column {
    required property videoview videoView // videoView
    required property int contentVisibility // QEnums::ContentVisibility
    required property string contentWarning
    required property basicprofile contentLabeler
    property string controlColor: guiSettings.textColor
    property string disabledColor: guiSettings.disabledColor
    property string backgroundColor: "transparent"
    property bool highlight: false
    property bool swipeMode: false
    property string borderColor: highlight ? guiSettings.borderHighLightColor : guiSettings.borderColor
    property int maxHeight: guiSettings.maxImageHeight
    property bool isFullViewMode: false
    readonly property bool isFullVideoFeedViewMode: isFullViewMode && swipeMode
    readonly property bool isPlaying: videoPlayer.playing
    property var userSettings: root.getSkywalker().getUserSettings()
    readonly property bool isGif: videoView.presentation === QEnums.VIDEO_PRESENTATION_GIF

    // HACK:
    // Short video streams often do not loop well in the media player (< Qt6.11.2). GIFs are
    // often short. Their purpose is too loop. Therefore we do not stream GIF
    // video's. Instead we download and transcode them to MP4.

    property bool streamingEnabled: (utils.qtVersion() < utils.qtVersionCheck(6, 11, 2)) ?
                                        userSettings.videoStreamingEnabled && !isGif :
                                        userSettings.videoStreamingEnabled

    property string videoSource: streamingEnabled ? videoView.playlistUrl : ""
    property string transcodedSource

    readonly property bool videoAutoPlay: isGif ? userSettings.gifAutoPlay : userSettings.videoAutoPlay

    // Do not autoLoad when streaming is enabled. This saves memory (no preloading of the stream).
    property bool autoLoad: (videoAutoPlay || (userSettings.videoAutoLoad && !streamingEnabled)) && !swipeMode || isFullVideoFeedViewMode

    property bool autoPlay: (videoAutoPlay && !swipeMode) || isFullVideoFeedViewMode
    property bool loopPlay: userSettings.videoLoopPlay || isGif
    property double playbackRate: 1.0

    property int useIfNeededHeight: 0
    property bool tileMode: false
    readonly property int playControlsWidth: playControls.width
    readonly property int playControlsHeight: playControls.height
    readonly property bool showPlayControls: playControls.show
    readonly property bool videoPlayingOrPaused: videoPlayer.playbackState == MediaPlayer.PlayingState || videoPlayer.playbackState == MediaPlayer.PausedState || !videoPlayer.manualStop
    readonly property int extraInlineHeight: (playControls.visible ? playControls.height : 0) + (errorDisplay.visible ? errorDisplay.height : 0)

    // The meta information for video can be wrong.
    // I have seen 2160 x 3840 whereas the video and the thumbnail are 1080 x 1920
    // I have also seen a correct size for the video 1080 x 1920, but with a thumbnail image
    // having size 1080 x 1080
    // The meta information is most important for timeline views, to know the size of a
    // full post in advance. For full screen video, use as much of the screen and ignore
    // meta information.
    readonly property bool videoSizeIsKnown: videoView.width > 0 && videoView.height > 0 && !isFullViewMode

    // Move video to top in swipe mode if it is close to the top to avoid covering too much
    // by the post text
    readonly property bool moveToTop: isFullVideoFeedViewMode && thumbImg && (height - thumbImg.getHeight()) / 2 < useIfNeededHeight + playControlsHeight && height !== thumbImg.getHeight()

    property alias contentFilter: filter

    // Cache
    property var videoHandle

    signal thumbImageLoaded
    signal videoLoaded
    signal activateSwipe(int imgIndex, var previewImg)

    id: videoStack
    spacing: isFullViewMode ? -playControls.height - (swipeMode ? 0 : guiSettings.footerMargin) : 10

    Rectangle {
        property color canvasColor: guiSettings.postHighLightColor

        id: videoRect
        width: parent.width
        height: tileMode ? parent.height : videoColumn.height

        // The canvas color is visible when the thumbnail image is smaller than the
        // given aspect ratio size.
        color: isFullViewMode ? "transparent" : canvasColor
        visible: videoPlayer.hasVideo || videoPlayer.error == MediaPlayer.NoError

        FilteredImageWarning {
            id: filter
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 20
            contentVisibility: videoStack.contentVisibility
            contentWarning: videoStack.contentWarning
            contentLabeler: videoStack.contentLabeler
            imageUrl: videoView.thumbUrl
            isVideo: true
        }

        Column {
            id: videoColumn
            width: parent.width
            spacing: 3

            Item {
                width: parent.width
                height: filter.height > 0 ? filter.height + 20 : 0
            }

            Item {
                id: imgPreview
                width: parent.width
                height: tileMode ? videoStack.height : (defaultThumbImg.visible ? defaultThumbImg.height : thumbImg.getDisplayHeight())

                onWidthChanged: {
                    // Force image to resize
                    if (thumbImg.active) {
                        thumbImg.active = false
                        thumbImg.active = true
                    }
                }

                Loader {
                    readonly property int imgStatus: item ? item.status : Image.Null

                    id: thumbImg
                    x: (parent.width - getWidth()) / 2
                    y: moveToTop ? 0 : (parent.height - getHeight()) / 2
                    active: filter.imageVisible()
                    sourceComponent: videoSizeIsKnown ? knownSizeComp : (videoStack.isFullViewMode ? unknownSizeComp : fixedSizeComp)

                    onImgStatusChanged: {
                        if (imgStatus == Image.Ready && !isFullViewMode && item.paintedWidth < videoRect.width) {
                            console.debug("Thumb image is smaller the specified aspect ratio:", item.paintedWidth, item.paintedHeight)
                            imageUtils.setDominantColor(item, (color) => { videoRect.canvasColor = color })
                        }

                        if (imgStatus == Image.Ready || imgStatus == Image.Error)
                            thumbImageLoaded()
                    }

                    function getWidth() {
                        return item ? item.width : 0
                    }

                    function getHeight() {
                        return item ? item.height: 0
                    }

                    function getDisplayWidth() {
                        if (!filter.imageVisible())
                            return filter.width

                        if (isFullViewMode)
                            return videoStack.width - guiSettings.leftMargin - guiSettings.rightMargin

                        return item ? item.width : 0
                    }

                    function getDisplayHeight() {
                        if (isFullViewMode)
                            return videoStack.height

                        return item ? item.height : 0
                    }
                }

                Rectangle {
                    property double maxWidth: maxHeight * videoStack.getAspectRatio()

                    id: defaultThumbImg
                    x: (parent.width - width) / 2
                    width: tileMode ? parent.width : ((maxWidth > 0 && parent.width > maxWidth) ? maxWidth : parent.width)
                    height: tileMode ? videoStack.height : (width / videoStack.getAspectRatio())
                    color: guiSettings.avatarDefaultColor
                    visible: (videoView.imageView.isNull() || thumbImg.imgStatus === Image.Error && filter.imageVisible()) && !videoPlayer.playing

                    onHeightChanged: {
                        if (maxHeight && height > maxHeight && !tileMode)
                            Qt.callLater(setMaxHeight)
                    }

                    function setMaxHeight() {
                        const ratio = width / height
                        width = Math.floor(maxHeight * ratio)
                    }

                    SkySvg {
                        x: (parent.width - width) / 2
                        y: (parent.height - height) / 2 + height
                        width: Math.min(parent.width, 150)
                        height: width
                        color: "white"
                        svg: SvgFilled.film
                    }
                }

                SkyLabel {
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 5
                    backgroundColor: "black"
                    backgroundOpacity: 0.6
                    color: "white"
                    text: guiSettings.videoDurationToString(videoPlayer.getDuration())
                    visible: !isGif && !isFullViewMode && !tileMode && filter.imageVisible()
                }
            }
        }

        SvgButton {
            id: playButton
            x: (parent.width - width) / 2
            y: (parent.height - height) / 2
            width: 50
            height: width
            opacity: 0.5
            accessibleName: qsTr("play video")
            svg: SvgFilled.play
            visible: filter.imageVisible() && !videoPlayer.playing && (videoPlayer.hasVideo || !autoLoad)
            enabled: (videoPlayer.hasVideo && videoPlayer.error == MediaPlayer.NoError) || !autoLoad

            onClicked: {
                if (swipeMode && !isFullViewMode) {
                    fullImageLoader.show(0, true)
                    return
                }

                if (transcodedSource) {
                    videoPlayer.start()
                    return
                }

                videoHandle = videoUtils.getVideoFromCache(videoView.playlistUrl)

                if (videoHandle.isValid()) {
                    videoSource = videoView.playlistUrl
                    transcodedSource = "file://" + videoHandle.fileName
                    videoPlayer.start()
                    return;
                }

                if (!autoLoad) {
                    if (streamingEnabled) {
                        transcodedSource = videoSource
                        videoPlayer.start()
                    }
                    else {
                        m3u8Reader.loadStream()
                    }
                }
            }
        }

        BusyIndicator {
            anchors.fill: playButton
            running: !playButton.enabled
        }

        Item {
            id: player
            width: parent.width
            height: parent.height
            visible: !swipeMode || isFullViewMode

            MediaPlayer {
                property int m3u8DurationMs: 0
                property var keepScreenOnHandle
                property bool manualStop: true

                id: videoPlayer
                source: transcodedSource

                // Video looping is broken for HLS before Qt6.11.1.
                // The first 2-3 scd econds get skipped on subsequent loops
                loops: (utils.qtVersion() < utils.qtVersionCheck(6, 11, 2)) ?
                           ((loopPlay && !streamingEnabled) ? MediaPlayer.Infinite : 1) :
                           (loopPlay ? MediaPlayer.Infinite : 1)

                videoOutput: videoOutput
                audioOutput: audioOutput
                playbackRate: videoStack.playbackRate

                onMediaStatusChanged: console.debug("MEDIA STATUS:", mediaStatus)

                onPlayingChanged: {
                    if (videoPlayer.playing) {
                        manualStop = false
                        keepScreenOnHandle = displayUtils.keepScreenOn()
                    } else {
                        keepScreenOnHandle.destroy()
                    }
                }

                onPlaybackStateChanged: {
                    if (playbackState != MediaPlayer.StoppedState)
                        return

                    if (!streamingEnabled)
                        return

                    // HACK: reload HLS stream to overcome loop/replay bug (< Qt6.11.2)
                    if (utils.qtVersion() < utils.qtVersionCheck(6, 11, 2)) {
                        source = ""
                        source = transcodedSource

                        if (loopPlay && !manualStop) {
                            console.debug("Loop video")
                            start()
                        }
                    }
                }

                onErrorOccurred: (error, errorString) => {
                    if (error === MediaPlayer.ResourceError &&
                        videoUtils.isTempVideoSource(transcodedSource) &&
                        !videoUtils.videoSourceExists(transcodedSource))
                    {
                        console.debug("Video error:", source, error, errorString)
                        console.debug("Reload video")
                        transcodedSource = ""
                        videoHandle.destroy()
                        setVideoSource()
                    }
                }

                function getDuration() {
                    return duration === 0 ? m3u8DurationMs : duration
                }

                function playPause() {
                    if (playbackState == MediaPlayer.PausedState)
                        play()
                    else
                        pause()
                }

                function start() {
                    if (!filter.imageVisible())
                        return

                    if (!transcodedSource) {
                        console.warn("No transcoded source:", videoView.playlistUrl)
                        setVideoSource()
                    }

                    play()
                }

                function stopPlaying() {
                    manualStop = true
                    stop()
                }

                function isLoading() {
                    return mediaStatus === MediaPlayer.LoadingMedia
                }
            }
            VideoOutput {
                id: videoOutput
                y: moveToTop ? -contentRect.y : 0
                width: parent.width
                height: parent.height

                // Avoid flicker when video is moved to top
                visible: !moveToTop || contentRect.y > 0
            }
            MediaDevices {
                id: mediaDevices
            }
            AudioOutput {
                id: audioOutput
                device: mediaDevices.defaultAudioOutput
                muted: !userSettings.videoSound || (autoPlay && !isFullViewMode)

                function toggleSound() {
                    if (autoPlay)
                        muted = !muted
                    else
                        userSettings.videoSound = !userSettings.videoSound
                }
            }

            // Adding the condition on transcoding to the first busy indicator
            // did not work as there is short moment when loading has stopped
            // and transcoding not started yet. Whem transcoding starts the busy
            // inidcator will not restart anymore.
            BusyIndicator {
                anchors.centerIn: parent
                running: (videoPlayer.isLoading()) ||
                         (m3u8Reader.loading && !autoLoad)
            }
            BusyIndicator {
                anchors.centerIn: parent
                running: videoUtils.transcoding && !autoLoad
            }

            AltLabel {
                backgroundColor: videoView.hasHtmlAlt() ? guiSettings.hideReasonLabelColor : "black"
                visible: videoView.alt && !isFullViewMode
            }

            Loader {
                active: videoView.hasEditedAltText() && !isFullViewMode

                sourceComponent: SkyLabel {
                    text: qsTr("ALT text edited")
                }
            }

            SkyLabel {
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 5
                backgroundColor: "black"
                backgroundOpacity: 0.6
                color: "white"
                text: "GIF"
                visible: isGif && !gifUtils.isGifLink(videoView.playlistUrl) && !isFullViewMode && !tileMode && filter.imageVisible()
            }

            GifAttribution {
                anchors.right: parent.right
                anchors.rightMargin: 5
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 5
                gifUri: videoView.playlistUrl
                show: gifUtils.isGifLink(videoView.playlistUrl) && !isFullViewMode && !tileMode && filter.imageVisible()
            }
        }

        SkyMouseArea {
            width: parent.width
            height: parent.height
            z: -1
            enabled: filter.imageVisible()

            onClicked: {
                if (isFullViewMode)
                    playControls.show = !playControls.show
                else if (thumbImg.imgStatus !== Image.Ready)
                    root.viewFullVideo(videoView)
                else
                    fullImageLoader.show(0, swipeMode)
            }
        }

        RoundCornerMask {
            width: parent.width
            height: parent.height
            maskColor: videoStack.backgroundColor == "transparent" ? guiSettings.backgroundColor : videoStack.backgroundColor
            visible: !isFullViewMode && !swipeMode && !tileMode
        }
    }

    FullImageViewLoader {
        id: fullImageLoader
        thumbImageViewList: [thumbImg.item]
        images: [videoStack.videoView.imageView]
        videoView: videoStack.videoView

        onActivateSwipe: (imgIndex, previewImg) => videoStack.activateSwipe(imgIndex, previewImg)
    }

    Item {
        property bool show: true

        id: playControls
        x: (parent.width - width) / 2
        width: 2 + (defaultThumbImg.visible ? defaultThumbImg.width : thumbImg.getDisplayWidth())
        height: visible ? playPauseButton.height : 0
        visible: show && videoPlayingOrPaused && !isGif

        Loader {
            anchors.fill: parent
            active: isFullViewMode

            sourceComponent: Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: swipeMode ? "#D0000000" : "#00000000" }
                    GradientStop { position: 1.0; color: swipeMode ? "#FF000000" : "#5F000000" }
                }
            }
        }

        SvgTransparentButton {
            id: playPauseButton
            x: isFullViewMode ? 10 : 0
            width: 32
            height: width
            svg: videoPlayer.playing ? SvgFilled.pause : SvgFilled.play
            accessibleName: videoPlayer.playing ? qsTr("pause video") : qsTr("continue playing video")
            color: controlColor

            containmentMask: Item {
                y: -10
                width: playPauseButton.width
                height: playPauseButton.height + 20
            }

            onClicked: videoPlayer.playPause()
        }

        SvgTransparentButton {
            id: stopButton
            anchors.left: playPauseButton.right
            anchors.leftMargin: 10
            width: 32
            height: width
            svg: SvgFilled.stop
            accessibleName: qsTr("stop video")
            color: controlColor

            containmentMask: Item {
                y: -10
                width: stopButton.width
                height: stopButton.height + 20
            }

            onClicked: videoPlayer.stopPlaying()
        }

        ProgressBar {
            id: playProgress
            anchors.left: stopButton.right
            anchors.leftMargin: 15
            anchors.right: remainingTimeText.left
            anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            from: 0
            to: videoPlayer.duration
            value: videoPlayer.position

            background: Rectangle {
                implicitWidth: parent.width
                implicitHeight: 4
                color: disabledColor
            }

            contentItem: Item {
                implicitWidth: parent.width
                implicitHeight: 4

                Rectangle {
                    width: playProgress.visualPosition * parent.width
                    height: parent.height
                    color: controlColor
                }
            }

            Rectangle {
                x: playProgress.visualPosition * playProgress.availableWidth
                y: playProgress.topPadding + playProgress.availableHeight / 2 - height / 2

                width: 10
                height: width
                radius: width / 2
                color: controlColor
            }
        }

        MouseArea {
            x: playProgress.x
            y: -10
            width: playProgress.width
            height: playControls.height + 20
            preventStealing: true

            onClicked: (event) => {
                videoPlayer.position = (videoPlayer.duration / width) * event.x
            }
            onPositionChanged: (event) => {
                videoPlayer.position = (videoPlayer.duration / width) * event.x
            }
        }

        AccessibleText {
            id: remainingTimeText
            anchors.right: speedComboBox.left
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            font.pointSize: guiSettings.scaledFont(6/8)
            color: controlColor
            text: guiSettings.videoDurationToString(videoPlayer.duration - videoPlayer.position)
        }

        ComboBox {
            id: speedComboBox
            anchors.right: soundButton.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: contentItem.implicitWidth
            height: 32
            popup.x: speedComboBox.width - popup.width
            popup.width: guiSettings.scaleWidthToFont(60)
            popup.topMargin: guiSettings.headerMargin
            popup.bottomMargin: guiSettings.footerMargin
            popup.background: Rectangle {
                radius: guiSettings.radius
                color: videoStack.backgroundColor
                opacity: 0.9
            }

            model: [0.25, 0.5, 0.75, 1, 1.25, 1.5, 1.75, 2]
            currentIndex: model.indexOf(playbackRate)

            onCurrentIndexChanged: {
                if (currentIndex >= 0)
                    playbackRate = model[currentIndex]
            }

            indicator: Item {}

            background: Item {
                implicitWidth: speedComboBox.contentItem.implicitWidth
                implicitHeight: speedComboBox.height
            }

            contentItem: AccessibleText {
                leftPadding: 4
                rightPadding: 4
                verticalAlignment: Text.AlignVCenter
                color: controlColor
                font.pointSize: guiSettings.scaledFont(6/8)
                font.bold: true
                text: `${speedComboBox.displayText}x`
            }

            containmentMask: Item {
                y: -10
                width: speedComboBox.width
                height: speedComboBox.height + 20
            }

            delegate: ItemDelegate {
                required property int index
                required property var modelData

                id: delegate
                width: speedComboBox.popup.width

                contentItem: AccessibleText {
                    width: delegate.width
                    verticalAlignment: Text.AlignVCenter
                    color: controlColor
                    font.pointSize: guiSettings.scaledFont(6/8)
                    font.bold: delegate.index === speedComboBox.currentIndex
                    text: `${delegate.modelData}x`
                }
            }
        }

        SvgTransparentButton {
            id: soundButton
            anchors.right: parent.right
            anchors.rightMargin: isFullViewMode ? 10 : 0
            width: visible ? 32 : 0
            height: width
            svg: audioOutput.muted ? SvgOutline.soundOff : SvgOutline.soundOn
            accessibleName: audioOutput.muted ? qsTr("turn sound on") : qsTr("turn sound off")
            color: controlColor
            visible: videoPlayer.hasAudio

            containmentMask: Item {
                y: -10
                width: soundButton.width
                height: soundButton.height + 20
            }

            onClicked: audioOutput.toggleSound()
        }
    }

    Rectangle {
        id: errorDisplay
        width: parent.width
        height: errorText.height
        radius: guiSettings.radius
        border.width: 1
        border.color: videoStack.borderColor
        color: "transparent"
        visible: !videoPlayer.hasVideo && videoPlayer.error != MediaPlayer.NoError

        AccessibleText {
            id: errorText
            padding: 10
            text: qsTr(`⚠️ Video error: ${videoPlayer.errorString}`)
        }
    }

    M3U8Reader {
        id: m3u8Reader
        videoQuality: userSettings.videoQuality // qmllint disable missing-type

        onGetVideoStreamOk: (durationMs) => {
            videoPlayer.m3u8DurationMs = durationMs

            if (autoLoad)
                loadStream()
        }

        onGetVideoStreamError: {
            videoSource = videoView.playlistUrl
            transcodedSource = videoSource

            if (autoPlay)
                videoPlayer.start()
        }

        onLoadStreamOk: (videoStream) => {
            videoSource = videoStream

            // TS streams do not loop well in the media player, also seeking works mediocre.
            // Therefore we transcode to MP4
            if (videoStream.endsWith(".ts")) {
                console.debug("Transcode to MP4:", videoStream)
                videoUtils.transcodeVideo(videoStream.slice(7), -1, -1, -1, false)
            }
            else if (!autoLoad || autoPlay) {
                transcodedSource = videoSource
                videoPlayer.start()
            }
            else {
                videoLoaded()
            }
        }

        onLoadStreamError: {
            console.warn("Could not load stream")
        }
    }

    VideoUtils {
        id: videoUtils

        onTranscodingOk: (inputFileName, outputFileName, outputWidth, outputHeight, durationMs) => {
            console.debug("Set MP4 source:", outputFileName)
            videoHandle = videoUtils.cacheVideo(videoView.playlistUrl, outputFileName)
            transcodedSource = "file://" + videoHandle.fileName
            m3u8Reader.resetStream()
            videoSource = ""

            if (!autoLoad || autoPlay)
                videoPlayer.start()
            else
                videoLoaded()
        }

        onTranscodingFailed: (inputFileName, errorMsg) => {
            console.debug("Could not transcode to MP4:", inputFileName, "error:", errorMsg)
            transcodedSource = videoSource

            if (!autoLoad || autoPlay)
                videoPlayer.start()
            else
                videoLoaded()
        }
    }

    GifUtils {
        id: gifUtils
    }

    SkyImageUtils {
        id: imageUtils
    }

    Component {
        id: unknownSizeComp

        ThumbImageUnknownSizeView {
            maxWidth: imgPreview.width
            maxHeight: videoStack.tileMode ? imgPreview.height : videoStack.maxHeight
            image: videoView.imageView
            indicateLoading: false
            tileMode: videoStack.tileMode
            noCrop: true
        }
    }

    Component {
        id: fixedSizeComp

        ThumbImageFixedSizeView {
            width: Math.min(imgPreview.width, videoStack.maxHeight / guiSettings.videoPreviewRatio)
            height: videoStack.tileMode ? imgPreview.height : (width * guiSettings.videoPreviewRatio)
            image: videoView.imageView
            indicateLoading: false
        }
    }

    Component {
        id: knownSizeComp

        ThumbImageKnownSizeView {
            maxWidth: imgPreview.width
            maxHeight: videoStack.tileMode ? imgPreview.height : videoStack.maxHeight
            image: videoView.imageView
            indicateLoading: false
            tileMode: videoStack.tileMode
            noCrop: true
        }
    }

    function pause() {
        if (videoPlayer.playing || !videoPlayer.manualStop)
        {
            if (!autoPlay) {
                // Stopping when the video presentation is GIF makes sure, the
                // Still image with the play-button will be shown. For a GIF the
                // full video controls are not shown.
                // A GIF only gets paused when another screen gets on top.

                if (isGif)
                    videoPlayer.stopPlaying()
                else
                    videoPlayer.pause()
            } else {
                audioOutput.muted = true
            }
        }
    }

    function play() {
        if (!videoPlayer.playing)
            videoPlayer.start()
    }

    function getAspectRatio() {
        if (videoSizeIsKnown)
            return videoView.width / videoView.height
        else
            return videoStack.width / videoStack.height
    }

    function getDurationMs() {
        return videoPlayer.getDuration()
    }

    function setVideoSource() {
        console.debug("Set video source for:", videoView.playlistUrl)

        if (streamingEnabled) {
            console.debug("Streaming enabled, autoLoad:", autoLoad, "autoPlay:", autoPlay, "videoSource:", videoSource)

            if (autoLoad) {
                transcodedSource = videoSource
            }
            else if (videoView.playlistUrl.endsWith(".m3u8")) {
                m3u8Reader.getVideoStream(videoView.playlistUrl) // set duration
            }
            else {
                videoSource = videoView.playlistUrl
                transcodedSource = videoSource
            }

            if (autoPlay)
                videoPlayer.start()
        }
        else if (videoView.playlistUrl.endsWith(".m3u8")) {
            videoHandle = videoUtils.getVideoFromCache(videoView.playlistUrl)

            if (videoHandle.isValid()) {
                videoSource = videoView.playlistUrl
                transcodedSource = "file://" + videoHandle.fileName

                if (autoPlay)
                    videoPlayer.start()
            }
            else {
                m3u8Reader.getVideoStream(videoView.playlistUrl)
            }
        }
        else {
            videoSource = videoView.playlistUrl
            transcodedSource = videoSource

            if (autoPlay)
                videoPlayer.start()
        }
    }

    function getFilter() {
        return filter
    }

    function clearCache() {
        console.debug("Clear cache:", videoView.playlistUrl)

        if (transcodedSource && videoUtils.isTempVideoSource(transcodedSource))
            transcodedSource = ""

        if (videoHandle)
            videoHandle.destroy()
    }

    function closeMedia(mediaIndex, closeCb) {
        if (mediaIndex < 1)
            fullImageLoader.hide(mediaIndex, swipeMode, closeCb)
        else
            closeCb()
    }

    Component.onDestruction: {
        console.debug("Destruct VideoView:", videoView.playlistUrl)
        clearCache()
    }

    Component.onCompleted: {
        if (!transcodedSource)
            setVideoSource()
        else if (autoPlay)
            videoPlayer.start()
    }
}
