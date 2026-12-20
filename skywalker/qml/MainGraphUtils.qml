import QtQuick
import skywalker

GraphUtils {
    id: graphUtils

    onGetListOk: (did, list, viewPosts) => { // qmllint disable signal-handler-parameters
        if (viewPosts)
            root.viewList(list, did)
        else
            root.viewListFeedDescription(list, did)
    }
    onGetListFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

    onBlockOk: (uri, expiresAt) => {
        if (!TimeUtils.isValidDateTime(expiresAt))
            skywalker.showStatusMessage(qsTr("Blocked"), QEnums.STATUS_LEVEL_INFO, 2)
        else
            skywalker.showStatusMessage(qsTr(`Blocked till ${guiSettings.expiresIndication(expiresAt)}`), QEnums.STATUS_LEVEL_INFO, 2)
    }

    onBlockFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

    onUnblockOk: skywalker.showStatusMessage(qsTr("Unblocked"), QEnums.STATUS_LEVEL_INFO, 2)
    onUnblockFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

    onFollowOk: (uri, profile) => { skywalker.showStatusMessage(qsTr(`You now follow ${profile.name}`), QEnums.STATUS_LEVEL_INFO) }
    onFollowFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

    onUnfollowOk: skywalker.showStatusMessage(qsTr("Unfollowed"), QEnums.STATUS_LEVEL_INFO, 2)
    onUnfollowFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

    onMuteOk: (expiresAt) => {
        if (!TimeUtils.isValidDateTime(expiresAt))
            skywalker.showStatusMessage(qsTr("Muted"), QEnums.STATUS_LEVEL_INFO, 2)
        else
            skywalker.showStatusMessage(qsTr(`Muted till ${guiSettings.expiresIndication(expiresAt)}`), QEnums.STATUS_LEVEL_INFO, 2)
    }

    onMuteFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

    onUnmuteOk: skywalker.showStatusMessage(qsTr("Unmuted"), QEnums.STATUS_LEVEL_INFO, 2)
    onUnmuteFailed: (error) => { skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR) }

    onReferenceListOptOutOk: (uri) => {
        skywalker.showStatusMessage(qsTr("Opted out"), QEnums.STATUS_LEVEL_INFO)
    }

    onReferenceListOptOutFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)

    onUndoReferenceListOptOutOk: {
        skywalker.showStatusMessage(qsTr("Opt-out undone"), QEnums.STATUS_LEVEL_INFO)
    }
    onUndoReferenceListOptOutFailed: (error) => skywalker.showStatusMessage(error, QEnums.STATUS_LEVEL_ERROR)
}
