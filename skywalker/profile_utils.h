// Copyright (C) 2024 Michel de Boer
// License: GPLv3
#pragma once
#include "labeler.h"
#include <sky_tools/presence.h>
#include "profile.h"
#include <sky_bsky/strong_ref.h>
#include "wrapped_skywalker.h"
#include <atproto/lib/post_master.h>
#include <atproto/lib/profile_master.h>

namespace Skywalker {

class ImageReader;

class ProfileUtils : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    Q_PROPERTY(int MAX_PROFILE_LINKS MEMBER MAX_PROFILE_LINKS CONSTANT)
    QML_ELEMENT

public:
    static constexpr int MAX_PROFILE_LINKS = ATProto::AppBskyActor::Profile::MAX_LINKS;

    explicit ProfileUtils(QObject* parent = nullptr);

    Q_INVOKABLE BasicProfile makeBasicProfile(const QString& did, const QString& handle,
                                              const QString& name, const QString& avatar);
    Q_INVOKABLE void getBasicProfile(const QString& did);
    Q_INVOKABLE void getBasicProfileList(const QStringList& dids);

    // The token will be returned in the emitted signal
    // atId is handle or did.
    Q_INVOKABLE void getProfileView(const QString& atId, const QString& token);

    // ImgSource must be a 'file://' or 'image://' reference.
    Q_INVOKABLE void updateProfile(const QString& did, const QString& name, const QString& description,
                                   const QString& avatarImgSource, bool updateAvatar,
                                   const QString& bannerImgSource, bool updateBanner,
                                   const QString& pronouns);

    Q_INVOKABLE void updateProfileLinks(const QString& did, const ProfileLinkView::List& links);

    Q_INVOKABLE void getLabelerViewDetailed(const QString& did);
    Q_INVOKABLE void likeLabeler(const QString& uri, const QString& cid);
    Q_INVOKABLE void undoLikeLabeler(const QString& likeUri);
    Q_INVOKABLE void getFirstAppearance(const QString& did);
    Q_INVOKABLE void getPds(const QString& did);
    Q_INVOKABLE void setPinnedPost(const QString& did, const QString& uri, const QString& cid);
    Q_INVOKABLE void clearPinnedPost(const QString& did, const QString& cid);
    Q_INVOKABLE void updateStatus(const QString& did, const QString& uri, const QString& title,
                                  const QString& description, const QString& thumb, int durationMinutes);
    Q_INVOKABLE void deleteStatus(const QString& did);
    Q_INVOKABLE void getStatus(const QString& did);
    Q_INVOKABLE ActorStatusView getNullStatus();
    Q_INVOKABLE void getContentVisibilityDeclaration(const QString& did);
    Q_INVOKABLE void updateContentVisibilityDeclaration(const QString& did, bool hideFromAlgorithmicRecommendations, const QJsonObject& json);

signals:
    void basicProfileOk(BasicProfile profile);
    void basicProfileListOk(BasicProfile::List profiles);
    void profileViewOk(Profile profile, const QString& token);
    void profileViewFailed(QString error);
    void updateProfileProgress(QString msg);
    void updateProfileOk();
    void updateProfileFailed(QString error);
    void updateProfileLinksOk(bool partial, StrongRef::List refs);
    void updateProfileLinksFailed(QString error);
    void getLabelerViewDetailedOk(LabelerViewDetailed);
    void getLabelerViewDetailedFailed(QString error);
    void likeLabelerOk(QString likeUri);
    void likeLabelerFailed(QString error);
    void undoLikeLabelerOk();
    void undoLikeLabelerFailed(QString error);
    void firstAppearanceOk(QString did, QDateTime appearance);
    void pdsOk(QString did, QString pds);
    void setPinnedPostOk(QString uri, QString cid);
    void setPinnedPostFailed(QString error);
    void clearPinnedPostOk();
    void clearPinnedPostFailed(QString error);
    void updateStatusOk(ActorStatusView view);
    void updateStatusFailed(QString error);
    void deleteStatusOk();
    void deleteStatusFailed(QString error);
    void getStatusOk(QString uri, int durationMinutes);
    void getContentVisibilityDeclarationOk(bool hideFromAlgorithmicRecommendations, QJsonObject json);
    void getContentVisibilityDeclarationFailed(QString error);
    void updateContentVisibilityDeclarationOk(bool hideFromAlgorithmicRecommendations, QJsonObject json);
    void updateContentVisibilityDeclarationFailed(QString error);

private:
    void continueUpdateProfile(const QString& did, const QString& name, const QString& description,
                               ATProto::Blob::SharedPtr avatarBlob, bool updateAvatar,
                               const QString& bannerImgSource, bool updateBanner,
                               const QString& pronouns);
    void continueUpdateProfile(const QString& did, const QString& name, const QString& description,
                               ATProto::Blob::SharedPtr avatarBlob, bool updateAvatar,
                               ATProto::Blob::SharedPtr bannerBlob, bool updateBanner,
                               const QString& pronouns);
    void continueUpdateProfileLinks(const QString& did, const ProfileLinkView::List& links,
                                    std::unordered_map<QString, QString> uploadLinkUrlIconMap,
                                    std::unordered_map<QString, ATProto::Blob::SharedPtr> linkUrlIconBlobMap = {});
    void continueUpdateProfileLinks(const QString& did, const ProfileLinkView::List& links,
                                    const std::unordered_map<QString, ATProto::Blob::SharedPtr>& linkUrlIconBlobMap);
    void continueSetPinnedPost(const QString& did, const QString& uri, const QString& cid);
    void continueUpdateStatus(const QString& did, const QString& uri, const QString& title,
                              const QString& description, QImage thumb, const QString& thumbUri, int durationMinutes);
    void continueUpdateStatus(const QString& did, const QString& uri, const QString& title,
                              const QString& description, ATProto::Blob::SharedPtr thumb, const QString& thumbUri, int durationMinutes);

    ATProto::ProfileMaster* profileMaster();
    ATProto::PostMaster* postMaster();
    ImageReader* imageReader();

    std::unique_ptr<ATProto::ProfileMaster> mProfileMaster;
    std::unique_ptr<ATProto::PostMaster> mPostMaster;
    std::unique_ptr<ImageReader> mImageReader;
    std::unordered_map<QString, ATProto::Blob::SharedPtr> mDidAvatarBlobMap;
};

}
