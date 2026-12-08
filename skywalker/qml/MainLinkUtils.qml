import QtQuick
import skywalker

LinkUtils {
    id: linkUtils

    function openInBrowser(link, forceBrowser = false) {
        if (Qt.platform.os === "android") {
            const userSettings = skywalker.getUserSettings()

            if (userSettings.inAppBrowserEnabled) {
                if (openInAppBrowser(link, forceBrowser))
                    return
            }
        }

        Qt.openUrlExternally(link)
    }

    onWebLink: (link, containingText, hostPresent, warning, forceBrowser) => {
        if ((!containingText || hostPresent) && !warning) {
            openInBrowser(link, forceBrowser)
            return
        }

        const linkText = `<a href="l" style="color: ${guiSettings.linkColor}; text-decoration: none">${link}</a>`
        const warnText = warning ? "<br><br>⚠️ " + warning : ""

        guiSettings.noticeOkCancel(rootContent,
            qsTr("This link will open the following website:") + "<br><br>" + linkText + warnText,
            () => openInBrowser(link, forceBrowser),
            () => {},
            (l) => openInBrowser(link, forceBrowser))
    }

    onPostLink: (atUri) => skywalker.getPostThread(atUri)
    onFeedLink: (atUri) => skywalker.getFeedGenerator(atUri, true)
    onListLink: (atUri) => root.viewListByUri(atUri, true)
    onStarterPackLink: (atUri) => skywalker.getStarterPackView(atUri)
    onAuthorLink: (handle) => skywalker.getDetailedProfile(handle)
    onSearchLink: (searchFeed) => root.viewSearchViewFeed(searchFeed)
    onWebTileLink: (tileRef) => root.viewFullWebTile(tileRef)
}
