// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "post_feed_model.h"
#include "post_edit_history.h"

namespace Skywalker {

class PostVersionsFeedModel : public PostFeedModel
{
    Q_OBJECT

public:
    PostVersionsFeedModel(const QString& feedName, const FeedVariant* feedVariant,
                          const QString& userDid,
                          const IListStore& feedHide,
                          const IContentFilter& contentFilter,
                          const IMatchWords& mutedWords,
                          const FocusHashtags& focusHashtags,
                          HashtagIndex& hashtags,
                          const ATProto::UserPreferences& userPrefs,
                          UserSettings& userSettings,
                          FollowsActivityStore& followsActivityStore,
                          ATProto::Client::SharedPtr bsky,
                          QObject* parent = nullptr);

    Q_INVOKABLE void setRemovedColor(const QString& color) { mRemovedColor = color; }
    Q_INVOKABLE void setInsertedColor(const QString& color) { mInsertedColor = color; }
    Q_INVOKABLE void setAltRemovedColor(const QString& color) { mAltRemovedColor = color; }
    Q_INVOKABLE void setAltInsertedColor(const QString& color) { mAltInsertedColor = color; }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

private:
    void diffPostText() const;
    void diffImageAlt(int imgIndex) const;
    void diffVideoAlt() const;
    void processDiffPostText(QString orig, QString edited);
    void processDiffImageAlt(int imgIndex, QString orig, QString edited);
    void processDiffVideoAlt(QString orig, QString edited);
    void changeDataDiff();
    void setImagesDiff(int index, QList<ImageView>& images) const;
    void setVideoDiff(int index, VideoView& video) const;
    PostEditHistory* postEditHistory() const;

    QString mRemovedColor = "palevioletred";
    QString mInsertedColor = "lightblue";
    QString mAltRemovedColor = "palevioletred";
    QString mAltInsertedColor = "lightblue";

    std::unique_ptr<PostEditHistory> mPostEditHistory;
    std::optional<QString> mOrigPostDiffText;
    std::optional<QString> mEditedPostDiffText;
    std::unordered_map<int, QString> mImageAltOrigDiff; // index -> alt
    std::unordered_map<int, QString> mImageAltEditedDiff; // index -> alt
    std::optional<QString> mVideoAltOrigDiff;
    std::optional<QString> mVideoAltEditedDiff;
    bool mDiffInProgress = false;
};

}