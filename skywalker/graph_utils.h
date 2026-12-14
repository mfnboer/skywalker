// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "list_view.h"
#include "enums.h"
#include "named_link.h"
#include <sky_tools/presence.h>
#include "starter_pack.h"
#include <sky_bsky/strong_ref.h>
#include "wrapped_skywalker.h"
#include <atproto/lib/graph_master.h>
#include <QTimer>

namespace Skywalker {

class GraphUtils : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    Q_PROPERTY(bool blockBusy READ isBlockBusy NOTIFY blockBusyChanged FINAL)
    Q_PROPERTY(bool muteBusy READ isMuteBusy NOTIFY muteBusyChanged FINAL)
    Q_PROPERTY(bool referenceListOptOutBusy READ isReferenceListOptOutBusy NOTIFY referenceListOptOutBusyChanged FINAL)
    QML_ELEMENT

public:
    using FollowAllSuccessCb = std::function<void(const StrongRef::List& refs)>;
    using ListSuccessCb = std::function<void(const QString& uri, const QString& cid)>;
    using ErrorCb = std::function<void(const QString& error, const QString& message)>;

    explicit GraphUtils(QObject* parent = nullptr);

    Q_INVOKABLE void follow(const BasicProfile& profile, const QString& feedPostUri = {},
                            const QString& feedDid = {}, const QString& feedContext = {});
    Q_INVOKABLE void unfollow(const QString& did, const QString& followingUri,
                              const QString& feedPostUri = {}, const QString& feedDid = {});
    Q_INVOKABLE void followAll(const std::vector<QString> dids, const std::optional<StrongRef>& via);
    void followAll(const std::vector<QString> dids, const std::optional<StrongRef>& via,
                   const FollowAllSuccessCb& successCb, const ErrorCb& errorCb);
    Q_INVOKABLE void followStarterPack(const StarterPackView& starterPack);

    Q_INVOKABLE void block(const QString& did, QDateTime expiresAt = QDateTime{});
    void unblock(const QString& blockingUri);
    Q_INVOKABLE void unblock(const QString& did, const QString& blockingUri);
    bool isBlockBusy() const { return mBlockBusy; }
    void setBlockBusy(bool busy);

    Q_INVOKABLE void mute(const BasicProfile& profile, QDateTime expiresAt = QDateTime{});
    Q_INVOKABLE void unmute(const QString& did, bool unmuteRepostsQuotes = false);
    bool isMuteBusy() const { return mMuteBusy; }
    void setMuteBusy(bool busy);

    Q_INVOKABLE void referenceListOptOut(const QString& listUri);
    Q_INVOKABLE void undoReferenceListOptOut(const QString& listUri, const QString& optOutUri);
    bool isReferenceListOptOutBusy() const { return mReferenceListOptOutBusy; }
    void setReferenceListOptOutBusy(bool busy);

    // avatarImgSource must be a 'file://' or 'image://' reference.
    Q_INVOKABLE void createList(const QEnums::ListPurpose purpose, const QString& name,
                                const QString& description, const NamedLink::List& embeddedLinks,
                                const QString& avatarImgSource);
    Q_INVOKABLE void updateList(const QString& listUri, const QString& name,
                                const QString& description, const NamedLink::List& embeddedLinks,
                                const QString& avatarImgSource, bool updateAvatar);
    Q_INVOKABLE void deleteList(const QString& listUri);
    Q_INVOKABLE ListViewBasic getCachedListView(const QString& listUri);
    Q_INVOKABLE void getListView(const QString& listUri, bool viewPosts = false);
    Q_INVOKABLE void addListUser(const QString& listUri, const BasicProfile& profile);
    Q_INVOKABLE void removeListUser(const QString& listUri, const QString& listItemUri, const QString& listItemDid = {});

    Q_INVOKABLE void createListFromStarterPack(const StarterPackView& starterPack);

    Q_INVOKABLE ListView makeListView(const QString& uri, const QString& cid, const QString& name,
                    QEnums::ListPurpose purpose, const QString& avatar, const Profile& creator,
                    const QString& description, const NamedLink::List& embeddedLinks);

    Q_INVOKABLE void blockList(const QString& listUri);
    Q_INVOKABLE void unblockList(const QString& listUri, const QString& blockingUri);
    Q_INVOKABLE void muteList(const QString& listUri);
    Q_INVOKABLE void unmuteList(const QString& listUri);
    Q_INVOKABLE void hideList(const QString& listUri);
    Q_INVOKABLE void unhideList(const QString& listUri);
    Q_INVOKABLE void syncList(const QString& listUri, bool sync);
    Q_INVOKABLE void hideReplies(const QString& listUri, bool hide);
    Q_INVOKABLE void hideFollowing(const QString& listUri, bool hide);

    Q_INVOKABLE void muteRepostsQuotes(const QString& did, bool reposts, bool quotes);
    bool migrateMutedRepostsToBsky(const std::function<void()>& doneCb);

    Q_INVOKABLE void addTrustedVerifier(const BasicProfile& profile);
    Q_INVOKABLE void removeTrustedVerifier(const QString& did);

    void findMutedRepostsList(const ListSuccessCb& successCb, const ErrorCb& errorCb);
    void findTrustedVerifiersList(const ListSuccessCb& successCb, const ErrorCb& errorCb);

    // Check if a list is a list internally used by Skywalker
    static bool isInternalList(const ATProto::AppBskyGraph::ListView& listView);

    Q_INVOKABLE void createStarterPack(const QString& name,
                                       const QString& description,
                                       const NamedLink::List& embeddedLinks);
    Q_INVOKABLE void updateStarterPack(const QString& starterPackUri, const QString& name,
                                       const QString& description, const NamedLink::List& embeddedLinks);
    Q_INVOKABLE void deleteStarterPack(const QString& starterPackUri);
    Q_INVOKABLE void addStarterPackFeed(const QString& starterPackUri, const QString& feedUri);
    Q_INVOKABLE void removeStarterPackFeed(const QString& starterPackUri, const QString& feedUri);
    Q_INVOKABLE StarterPackViewBasic makeStarterPackViewBasic(const QString& uri, const QString& cid,
                                                    const QString& name, const Profile& creator,
                                                    const QString& description,
                                                    const NamedLink::List& embeddedLinks);

    void startExpiryCheckTimer();
    void stopExpiryCheckTimer();

    ATProto::GraphMaster* graphMaster();

signals:
    void followOk(QString uri, BasicProfile profile);
    void followFailed(QString error);
    void unfollowOk();
    void unfollowFailed(QString error);
    void followAllOk(StrongRef::List refs);
    void followAllFailed(QString error);
    void followStarterPackOk();
    void followStarterPackFailed(QString error);
    void blockOk(QString uri, QDateTime expiresAt);
    void blockFailed(QString error);
    void unblockOk();
    void unblockFailed(QString error);
    void blockBusyChanged();
    void muteOk(QDateTime expiresAt);
    void muteFailed(QString error);
    void unmuteOk(bool onlyReposts, bool onlyQuotes);
    void unmuteFailed(QString error);
    void muteBusyChanged();
    void referenceListOptOutOk(QString uri);
    void referenceListOptOutFailed(QString error);
    void undoReferenceListOptOutOk();
    void undoReferenceListOptOutFailed(QString error);
    void referenceListOptOutBusyChanged();
    void createListProgress(QString msg);
    void createListOk(QString uri, QString cid);
    void createListFailed(QString error);
    void updateListProgress(QString msg);
    void updateListOk(QString uri, QString cid);
    void updateListFailed(QString error);
    void deleteListOk();
    void deleteListFailed(QString error);
    void createdListFromStarterPackOk(StarterPackView starterPack, QString listUri, QString listCid);
    void createdListFromStarterPackFailed(QString error);
    void getListOk(QString userDid, ListView list, bool viewPosts);
    void getListFailed(QString error);
    void addListUserOk(QString did, QString itemUri, QString itemCid);
    void addListUserFailed(QString error);
    void removeListUserOk();
    void removeListUserFailed(QString error);
    void blockListOk(QString uri);
    void blockListFailed(QString error);
    void unblockListOk();
    void unblockListFailed(QString error);
    void muteListOk();
    void muteListFailed(QString error);
    void unmuteListOk();
    void unmuteListFailed(QString error);
    void muteRepostsQuotesOk(QString did, bool reposts, bool quotePosts);
    void muteRepostsQuotesFailed(QString did, QString error);
    void createdTrustedVerifierList(QString uri);
    void addTrustedVerifierOk(BasicProfile profile, QString itemUri);
    void addTrustedVerifierFailed(QString error);
    void removeTrustedVerifierOk();
    void removeTrustedVerifierFailed(QString error);
    void hideListOk();
    void hideListFailed(QString error);
    void cachedList(ListViewBasic list);
    void createStarterPackOk(QString starterPackUri, QString starterPackCid, QString listUri, QString listCid);
    void createStarterPackFailed(QString error);
    void updateStarterPackOk(QString uri, QString cid);
    void updateStarterPackFailed(QString error);
    void deleteStarterPackOk();
    void deleteStarterPackFailed(QString error);
    void addStarterPackFeedOk(QString starterPackUri, QString feedUri);
    void addStarterPackFeedFailed(QString error);
    void removeStarterPackFeedOk(QString starterPackUri, QString feedUri);
    void removeStarterPackFeedFailed(QString error);

private:
    void migrateMutedRepostsToBskyContinue(const std::vector<BasicProfile>& profiles, const std::function<void()>& doneCb, int index = 0, bool hasError = false);
    void migrateMutedRepostsToBskyDeleteList(const std::function<void()>& doneCb);
    void incrementMigrateMutedRepostsFailed();
    void continueCreateList(const QEnums::ListPurpose purpose, const QString& name,
                            const QString& description, const NamedLink::List& embeddedLinks,
                            ATProto::Blob::SharedPtr blob);
    void continueUpdateList(const QString& listUri, const QString& name,
                            const QString& description, const NamedLink::List& embeddedLinks,
                            ATProto::Blob::SharedPtr blob, bool updateAvatar);
    void continueCreateListFromStarterPack(const StarterPackView& starterPack, const QString &listUri, const QString& listCid, int maxPages = 3, const std::optional<QString> cursor = {});
    void followStarterPackContinue(const StarterPackView& starterPack, const QString& listUri, int maxPages = 5, const std::optional<QString>& cursor = {});
    void expireBlocks();
    void expireMutes();
    void checkExpiry();

    std::unique_ptr<ATProto::GraphMaster> mGraphMaster;
    QTimer mExpiryCheckTimer;
    bool mBlockBusy = false;
    bool mMuteBusy = false;
    bool mReferenceListOptOutBusy = false;
};

}
