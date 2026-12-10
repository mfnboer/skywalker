import QtQuick
import QtQuick.Controls
import skywalker

SkyDrawer {
    property basicprofile user
    property int inviteCodeCount: 0
    property Skywalker skywalker: root.getSkywalker()
    property UserSettings userSettings: skywalker.getUserSettings()
    readonly property OzoneInbox ozoneInbox: skywalker.ozoneInbox
    property basicprofile moderationProfile
    readonly property int iconSize: 30
    readonly property real menuFontSize: guiSettings.scaledFont(10/8)

    signal profile()
    signal contentFiltering()
    signal moderationInbox()
    signal userStandingClicked()
    signal blockedAccounts()
    signal mutedAccounts()
    signal modLists()
    signal userLists()
    signal webTiles()
    signal mutedWords()
    signal focusHashtags()
    signal verifiers()
    signal settings()
    signal switchAccount()
    signal inviteCodes()
    signal bookmarks()
    signal activeFollows()
    signal backup()
    signal restore()
    signal backupHelp()
    signal signOut()
    signal about()
    signal buyCoffee()

    id: drawer
    width: guiSettings.scaleWidthToFont(250)
    topPadding: guiSettings.headerMargin + 10
    bottomPadding: guiSettings.footerMargin + 10
    leftPadding: Math.max(20, guiSettings.leftMargin)
    rightPadding: Math.max(20, guiSettings.rightMargin)

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: userColumn.height
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: userColumn
            width: parent.width
            spacing: 10

            Column {
                width: parent.width
                spacing: 3

                Accessible.role: Accessible.StaticText
                Accessible.name: `${user.name} @${user.handle}`

                AvatarWithStanding {
                    id: avatar
                    width: 60
                    author: user
                    onClicked: profile()

                    Accessible.ignored: true
                }

                AuthorNameAndStatus {
                    id: nameText
                    width: parent.width
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    author: user
                }

                AccessibleText {
                    id: handleText
                    width: parent.width
                    font.pointSize: guiSettings.scaledFont(7/8)
                    color: guiSettings.handleColor
                    text: `@${user.handle}`

                    Accessible.ignored: true
                }

                AccessibleText {
                    width: parent.width
                    topPadding: 5
                    text: moderationProfile.name
                    visible: !ozoneInbox.userAccountStatus.isNull() &&
                             (ozoneInbox.userAccountStatus.standing !== QEnums.OZONE_ACCOUNT_STANDING_GOOD || ozoneInbox.unreadReports + ozoneInbox.unreadSubjects > 0)

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            if (ozoneInbox.userAccountStatus.standing !== QEnums.OZONE_ACCOUNT_STANDING_GOOD)
                                userStandingClicked()
                            else
                                moderationInbox()
                        }
                    }
                }

                AccessibleText {
                    width: parent.width
                    color: guiSettings.linkColor
                    text: qsTr(`${ozoneInbox.userAccountStatus.standingSymbol} ${QEnums.ozoneAccountStandingToString(ozoneInbox.userAccountStatus.standing, ozoneInbox.userAccountStatus.rawStanding)}`)
                    visible: !ozoneInbox.userAccountStatus.isNull() && ozoneInbox.userAccountStatus.standing !== QEnums.OZONE_ACCOUNT_STANDING_GOOD

                    MouseArea {
                        anchors.fill: parent
                        onClicked: userStandingClicked()
                    }
                }

                AccessibleText {
                    width: parent.width
                    color: guiSettings.linkColor
                    text: qsTr(`${ozoneInbox.unreadReports + ozoneInbox.unreadSubjects} unread items`)
                    visible: ozoneInbox.unreadReports + ozoneInbox.unreadSubjects > 0

                    MouseArea {
                        anchors.fill: parent
                        onClicked: moderationInbox()
                    }
                }
            }

            SkyMenuItem {
                id: profileItem
                icon: SvgOutline.user
                text: qsTr("Profile")
                onClicked: profile()
            }

            // Bluesky does not use invite codes anymore. New atproto providers may
            // SkyMenuItem {
            //     id: inviteCodesItem
            //     icon: SvgOutline.inviteCode
            //     text: qsTr("Invite Codes") + ` (${inviteCodeCount})`
            //     onClicked: inviteCodes()
            // }

            SkyMenuItem {
                id: bookmarksItem
                icon: SvgOutline.bookmark
                text: qsTr("Bookmarks")
                onClicked: bookmarks()
            }

            SkyMenuItem {
                id: moderationItem
                icon: SvgOutline.moderation
                text: qsTr("Moderation")
                onClicked: moderationMenu.open()

                SkyMenu {
                    id: moderationMenu

                    SkyMenuButton {
                        text: qsTr("Moderation Inbox")
                        svg: SvgOutline.inbox
                        popup: moderationMenu
                        onClicked: moderationInbox()
                    }
                    SkyMenuButton {
                        text: qsTr("Content Filtering")
                        svg: SvgOutline.visibility
                        popup: moderationMenu
                        onClicked: contentFiltering()
                    }
                    SkyMenuButton {
                        text: qsTr("Blocked Accounts")
                        svg: SvgOutline.block
                        popup: moderationMenu
                        onClicked: blockedAccounts()
                    }
                    SkyMenuButton {
                        text: qsTr("Muted Accounts")
                        svg: SvgOutline.mute
                        popup: moderationMenu
                        onClicked: mutedAccounts()
                    }
                    SkyMenuButton {
                        text: qsTr("Moderation Lists")
                        svg: SvgOutline.list
                        popup: moderationMenu
                        onClicked: modLists()
                    }
                    SkyMenuButton {
                        text: qsTr("Muted Words")
                        svg: SvgOutline.mutedWords
                        popup: moderationMenu
                        onClicked: mutedWords()
                    }
                    SkyMenuButton {
                        text: qsTr("Focus Hashtags")
                        svg: SvgOutline.focusHashtag
                        popup: moderationMenu
                        onClicked: focusHashtags()
                    }
                    SkyMenuButton {
                        text: qsTr("Trusted Verifiers")
                        svg: SvgOutline.verifier
                        popup: moderationMenu
                        onClicked: verifiers()
                    }
                    MenuSeparator {}
                    AccessibleMenuItem {
                        text: qsTr("Track filtered posts")
                        checkable: true
                        checked: userSettings.contentFilterStatsEnabled
                        onCheckedChanged: userSettings.contentFilterStatsEnabled = checked
                    }
                }
            }

            SkyMenuItem {
                id: userListsItem
                icon: SvgOutline.list
                text: qsTr("Lists, Feeds, Starter packs")
                onClicked: userLists()
            }

            SkyMenuItem {
                id: webTilesItem
                icon: SvgOutline.webTiles
                text: qsTr("Minis")
                onClicked: webTiles()
            }

            SkyMenuItem {
                id: settingsItem
                icon: SvgOutline.settings
                text: qsTr("Settings")
                onClicked: settings()
            }

            SkyMenuItem {
                id: activeFollowsItem
                icon: SvgOutline.onlineUsers
                text: qsTr("Now Online")
                onClicked: activeFollows()
            }

            SkyMenuItem {
                icon: SvgOutline.group
                text: qsTr("Accounts")
                onClicked: accountsMenu.open()

                SkyMenu {
                    id: accountsMenu

                    SkyMenuButton {
                        svg: SvgOutline.group
                        text: qsTr("Switch Account")
                        popup: accountsMenu
                        onClicked: switchAccount()
                    }
                    SkyMenuButton {
                        svg: SvgOutline.signOut
                        text: qsTr("Sign Out")
                        popup: accountsMenu
                        onClicked: signOut()
                    }
                }
            }

            SkyMenuItem {
                id: backupItem
                icon: SvgOutline.save
                text: qsTr("Backup")
                onClicked: backupMenu.open()

                SkyMenu {
                    id: backupMenu

                    SkyMenuButton {
                        text: qsTr("Backup settings")
                        svg: SvgOutline.upload
                        popup: backupMenu
                        onClicked: backup()
                    }
                    SkyMenuButton {
                        text: qsTr("Restore settings")
                        svg: SvgOutline.download
                        popup: backupMenu
                        onClicked: restore()
                    }
                    SkyMenuButton {
                        text: qsTr("Help")
                        svg: SvgOutline.help
                        popup: backupMenu
                        onClicked: backupHelp()
                    }
                }
            }

            SkyMenuItem {
                id: aboutItem
                icon: SvgOutline.info
                text: qsTr("About")
                onClicked: about()
            }

            Rectangle {
                width: 10
                height: width
                color: "transparent"
            }

            Image {
                id: buyMeCoffeeButton
                x: 30
                width: parent.width - 60
                fillMode: Image.PreserveAspectFit
                source: "/images/buycoffee.png"
                sourceSize.width: width * Screen.devicePixelRatio
                sourceSize.height: height * Screen.devicePixelRatio
                asynchronous: true

                SkyMouseArea {
                    anchors.fill: parent
                    onClicked: buyCoffee()
                }
            }
        }
    }

    ProfileUtils {
        id: profileUtils
        skywalker: drawer.skywalker

        onBasicProfileOk: (profile) => moderationProfile = profile
    }

    Component.onCompleted: {
        profileUtils.getBasicProfile(ozoneInbox.userAccountStatus.source)
    }
}
