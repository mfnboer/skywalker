import QtQuick
import QtQuick.Controls
import sky_web_tiles
import skywalker

SkyPage {
    required property string userDid
    property Skywalker skywalker: root.getSkywalker(userDid)
    readonly property string sideBarTitle: qsTr("Minis")
    readonly property SvgImage sideBarSvg: SvgOutline.webTiles

    signal closed

    id: page

    header: SimpleHeader {
        text: sideBarTitle
        visible: !root.showSideBar
        onBack: page.closed()
    }

    WebTileUtils {
        id: webTileUtils
        userDid: page.userDid
        bskyClient: skywalker.getBskyClientHolder()

        onFailure: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
    }

    SkyTabBar {
        id: tabBar
        width: parent.width

        AccessibleTabButton {
            text: qsTr("By category")
        }

        AccessibleTabButton {
            text: qsTr("Search")
        }

        AccessibleTabButton {
            text: qsTr("Installed minis")
        }
    }

    SwipeView {
        anchors.top: tabBar.bottom
        anchors.bottom: parent.bottom
        width: parent.width
        currentIndex: tabBar.currentIndex

        onCurrentIndexChanged: tabBar.setCurrentIndex(currentIndex)

        Rectangle {
            color: guiSettings.backgroundColor

            EditComboBox {
                property string otherCategory

                id: categoryComboBox
                x: 10
                y: 10
                width: parent.width - 20
                textRole: "label"
                valueRole: "value"
                model: ListModel {
                    ListElement { label: qsTr("All"); value: "all" }
                    ListElement { label: qsTr("Art"); value: "art" }
                    ListElement { label: qsTr("Entertainment"); value: "entertainment" }
                    ListElement { label: qsTr("Games"); value: "games" }
                    ListElement { label: qsTr("Music"); value: "music" }
                    ListElement { label: qsTr("News"); value: "news" }
                    ListElement { label: qsTr("Other..."); value: "other" }
                }

                editableIndex: model.count - 1
                initialEditValue: otherCategory
                placeHolderText: qsTr("Enter category")
                enterKeyType: Qt.EnterKeySearch
                restoreIndexAfterEdit: false

                onCurrentIndexChanged: {
                    if (currentIndex !== editableIndex && currentIndex > 0)
                        otherCategory = ""
                }

                onCurrentValueChanged: {
                    if (currentValue !== "other")
                        categoryView.search(getCategory())
                }

                onEditingFinished: (text) => {
                    if (text === "all")
                        otherCategory = ""
                    else
                        otherCategory = text

                    categoryView.search(otherCategory.toLowerCase())
                    tabBar.forceActiveFocus()
                }

                function getCategory() {
                    if (currentValue === "all")
                        return ""

                    if (currentValue === "other")
                        return otherCategory.toLowerCase()

                    return currentValue
                }
            }

            WebTileListView {
                id: categoryView
                width: parent.width
                anchors.top: categoryComboBox.bottom
                anchors.bottom: parent.bottom
                userDid: page.userDid
                webTileUtils: page.getWebTileUtils()

                onSearchCategory: (category) => page.searchCategory(category)

                function search(category) {
                    if (modelId < 0)
                        return

                    if (model.getAtId() === category)
                        return

                    model.reset(WebTileEnums.WEB_TILE_TYPE_CATEGORY, category)
                    categoryView.refresh()
                }
            }

            SwipeView.onIsCurrentItemChanged: {
                if (SwipeView.isCurrentItem && categoryView.modelId < 0) {
                    categoryView.modelId = webTileUtils.createWebTileListModel(WebTileEnums.WEB_TILE_TYPE_CATEGORY, "")
                    categoryView.refresh()
                }
            }
        }

        Rectangle {
            color: guiSettings.backgroundColor

            SearchInput {
                id: searchInput
                x: 10
                y: 10
                width: parent.width - 20
                placeHolderText: qsTr("Search title, description, author")

                onSearch: (text) => {
                    searchView.search(text)
                    tabBar.forceActiveFocus()
                }
            }

            WebTileListView {
                id: searchView
                width: parent.width
                anchors.top: searchInput.bottom
                anchors.bottom: parent.bottom
                userDid: page.userDid
                webTileUtils: page.getWebTileUtils()

                onSearchCategory: (category) => page.searchCategory(category)

                function search(text) {
                    if (modelId < 0)
                        return

                    if (model.getAtId() === text)
                        return

                    model.reset(WebTileEnums.WEB_TILE_TYPE_SEARCH, text)

                    if (text)
                        searchView.refresh()
                }
            }

            SwipeView.onIsCurrentItemChanged: {
                if (SwipeView.isCurrentItem && searchView.modelId < 0)
                    searchView.modelId = webTileUtils.createWebTileListModel(WebTileEnums.WEB_TILE_TYPE_SEARCH, "")

                if (SwipeView.isCurrentItem && searchView.count === 0)
                    searchInput.forceFocus()
            }
        }

        WebTileListView {
            id: installedView
            userDid: page.userDid
            webTileUtils: page.getWebTileUtils()

            onSearchCategory: (category) => page.searchCategory(category)

            SwipeView.onIsCurrentItemChanged: {
                if (SwipeView.isCurrentItem && modelId < 0) {
                    modelId = webTileUtils.createWebTileListModel(WebTileEnums.WEB_TILE_TYPE_INSTALLED, userDid)
                    webTileUtils.getWebTileList(modelId)
                }
            }
        }
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: webTileUtils.installing
    }

    function searchCategory(category) {
        tabBar.setCurrentIndex(0)
        categoryComboBox.setSelection(category)

        if (categoryComboBox.currentIndex === categoryComboBox.editableIndex)
            categoryComboBox.setEditText(category)
    }

    function getWebTileUtils() {
        return webTileUtils
    }

    Component.onCompleted: {
        webTileUtils.loadInstalledWebTiles()
        categoryComboBox.setSelection("all")
    }
}
