// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include "abstract_post_feed_model.h"
#include "muted_words.h"

namespace Skywalker {

class PostThreadModel : public AbstractPostFeedModel
{
    Q_OBJECT
    Q_PROPERTY(bool unrollThread READ isUnrollThread CONSTANT FINAL)
    Q_PROPERTY(QEnums::ReplyRestriction replyRestriction READ getReplyRestriction NOTIFY threadReplyRestrictionChanged FINAL)
    Q_PROPERTY(BasicProfile replyRestrictionAuthor READ getReplyRestrictionAuthor NOTIFY threadReplyRestrictionChanged FINAL)
    Q_PROPERTY(ListViewBasicList replyRestrictionLists READ getReplyRestrictionLists NOTIFY threadReplyRestrictionListsChanged FINAL)

public:
    using Ptr = std::unique_ptr<PostThreadModel>;
    using PostThreadSetCb = std::function<void(int indexEntryPost)>;
    using AddedMoreCb = std::function<void(bool added)>;
    using AddedCb = std::function<void(void)>;

    explicit PostThreadModel(const QString& threadEntryUri, QEnums::PostThreadType postThreadType,
                             QEnums::ReplyOrder replyOrder,
                             bool threadFirst,
                             const QString& userDid,
                             const ContentFilter& contentFilter,
                             const MutedWords& mutedWords, const FocusHashtags& focusHashtags,
                             HashtagIndex& hashtags,
                             UserSettings* userSettings,
                             QObject* parent = nullptr);

    QString getFeedName() const override { return "Post thread"; }
    Q_INVOKABLE QEnums::ReplyOrder getReplyOrder();
    Q_INVOKABLE void setReplyOrder(QEnums::ReplyOrder replyOrder);

    Q_INVOKABLE bool getReplyOrderThreadFirst();
    Q_INVOKABLE void setReplyOrderThreadFirst(bool threadFirst);

    // Returns index of the entry post
    void setPostThread(const ATProto::AppBskyFeed::PostThread::SharedPtr& thread,
                       const PostThreadSetCb& postThreadSetCb = {}, bool hydrate = true);

    // The entry post of the thread must be an existing leaf node
    void addMorePosts(const ATProto::AppBskyFeed::PostThread::SharedPtr& thread, const AddedMoreCb& addedCb = {});

    // The root post of the model must be the leaf of the added thread.
    void addOlderPosts(const ATProto::AppBskyFeed::PostThread::SharedPtr& thread, const AddedCb& addedCb = {});

    // Get URI of post to which more posts for the natural thread can be attached.
    // The natural thread is a chain of posts from the original author.
    QString getPostToAttachMore() const;

    QEnums::PostThreadType getPostThreadType() const { return mPostThreadType; }
    QString getRootUri() const;
    bool isUnrollThread() const { return mUnrollThread; }
    Q_INVOKABLE QString getThreadEntryUri() const { return mThreadEntryUri; }
    Q_INVOKABLE void showHiddenReplies();

    void unrollThread();
    Q_INVOKABLE QString getFirstUnrolledPostText() const;
    Q_INVOKABLE QString getFirstUnrolledPostPlainText() const;
    Q_INVOKABLE QString getFullThreadPlainText() const;

    // May return UNKNOWN if there are reply restrictions. This will happen
    // if the root is not in the thread, but the first post has replies disabled.
    QEnums::ReplyRestriction getReplyRestriction() const;
    BasicProfile getReplyRestrictionAuthor() const;
    ListViewBasicList getReplyRestrictionLists() const;

    Q_INVOKABLE QVariant getData(int row, AbstractPostFeedModel::Role role);

signals:
    void threadReplyRestrictionChanged();
    void threadReplyRestrictionListsChanged();

protected:
    virtual void replyRestrictionChanged() override;
    virtual void replyRestrictionListsChanged() override;

private:
    struct Page
    {
        using SharedPtr = std::shared_ptr<Page>;

        explicit Page(PostThreadModel& postFeedModel) : mPostFeedModel(postFeedModel) {}

        std::deque<Post> mFeed;
        ATProto::AppBskyFeed::PostThread::SharedPtr mRawThread;
        int mEntryPostIndex = 0;
        int mFirstHiddenReplyIndex = -1;
        PostThreadModel& mPostFeedModel;

        void setPosts(std::vector<Post> posts);
        Post& addPost(const Post& post);
        Post& prependPost(const Post& post);
        void addReplyThread(const ATProto::AppBskyFeed::ThreadElementType& reply, bool directReply, bool firstDirectReply, int indentLevel);
    };

    void clear() override;
    void sortReplies(ATProto::AppBskyFeed::ThreadViewPost* viewPost) const;
    bool smartLessThan(ATProto::AppBskyFeed::ThreadViewPost* viewPost,
                       const ATProto::AppBskyFeed::PostView& lhsReply,
                       const ATProto::AppBskyFeed::PostView& rhsReply) const;
    bool newerLessThan(ATProto::AppBskyFeed::ThreadViewPost* viewPost,
                       const ATProto::AppBskyFeed::PostView& lhsReply,
                       const ATProto::AppBskyFeed::PostView& rhsReply) const;
    bool olderLessThan(ATProto::AppBskyFeed::ThreadViewPost* viewPost,
                       const ATProto::AppBskyFeed::PostView& lhsReply,
                       const ATProto::AppBskyFeed::PostView& rhsReply) const;
    bool mostPopularLessThan(ATProto::AppBskyFeed::ThreadViewPost* viewPost,
                             const ATProto::AppBskyFeed::PostView& lhsReply,
                             const ATProto::AppBskyFeed::PostView& rhsReply) const;
    bool engagementLessThan(ATProto::AppBskyFeed::ThreadViewPost* viewPost,
                            const ATProto::AppBskyFeed::PostView& lhsReply,
                            const ATProto::AppBskyFeed::PostView& rhsReply) const;

    using PageCreatedCb = std::function<void(Page::SharedPtr)>;
    void createPage(const ATProto::AppBskyFeed::PostThread::SharedPtr& thread, bool addMore,
                    const PageCreatedCb& pageCreatedCb, bool hydrate);
    void hydratePage(Page::SharedPtr page, const PageCreatedCb& pageCreatedCb);

    void insertPage(const TimelineFeed::iterator& feedInsertIt, const Page& page, int pageSize);
    void setThreadgateView(const ATProto::AppBskyFeed::ThreadgateView::SharedPtr& threadgateView);
    bool isHiddenReply(const QString& uri) const;
    bool isHiddenReply(const ATProto::AppBskyFeed::ThreadElementType& reply) const;
    bool isPinPost(const ATProto::AppBskyFeed::PostView& post) const;
    void setThreadPostCounters();

    ATProto::AppBskyFeed::ThreadgateView::SharedPtr mThreadgateView;
    std::deque<Post> mHiddenRepliesFeed;
    QString mThreadEntryUri;
    bool mUnrollThread = false;
    bool mOnlyEntryAuthorPosts = false;
    QEnums::PostThreadType mPostThreadType;
    std::optional<Post> mFirstPostFromUnrolledThread;
    QEnums::ReplyOrder mReplyOrder = QEnums::REPLY_ORDER_SMART;
    bool mThreadFirst = true;
    ATProto::AppBskyFeed::PostThread::SharedPtr mRawPostThread;
};

}
