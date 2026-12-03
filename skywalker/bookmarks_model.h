// Copyright (C) 2025 Michel de Boer
// License: GPLv3
#pragma once
#include "abstract_post_feed_model.h"
#include "muted_words.h"
#include <atproto/lib/lexicon/app_bsky_bookmark.h>

namespace Skywalker {

class BookmarksModel : public AbstractPostFeedModel
{
public:
    using Ptr = std::unique_ptr<BookmarksModel>;

    explicit BookmarksModel(const QString& userDid,
                            const ContentFilter& contentFilter,
                            const MutedWords& mutedWords, const FocusHashtags& focusHashtags,
                            HashtagIndex& hashtags,
                            UserSettings* userSettings,
                            QObject* parent = nullptr);

    void clear() override;
    QString getFeedName() const override { return "bookmarks"; }
    void addBookmarks(const ATProto::AppBskyBookmark::GetBookmarksOutput& output);

private:
    void addHydratedBookmarks(std::vector<Post> posts);
    void addPost(const ATProto::AppBskyFeed::PostView::SharedPtr& post, const ATProto::ComATProtoRepo::StrongRef::SharedPtr& subject);
    void addPost(const ATProto::AppBskyFeed::NotFoundPost::SharedPtr& post, const ATProto::ComATProtoRepo::StrongRef::SharedPtr& subject);
    void addPost(const ATProto::AppBskyFeed::BlockedPost::SharedPtr& post, const ATProto::ComATProtoRepo::StrongRef::SharedPtr& subject);
};

}
