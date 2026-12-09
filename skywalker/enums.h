// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#pragma once
#include <atproto/lib/lexicon/app_bsky_actor.h>
#include <atproto/lib/lexicon/app_bsky_graph.h>
#include <atproto/lib/lexicon/app_bsky_notification.h>
#include <atproto/lib/lexicon/app_bsky_unspecced.h>
#include <atproto/lib/lexicon/chat_bsky_convo.h>
#include <atproto/lib/lexicon/com_atproto_moderation.h>
#include <atproto/lib/lexicon/tools_ozone_inbox.h>
#include <QObject>
#include <QtQmlIntegration>

namespace Skywalker {

// enums that can be used in QML
class QEnums : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum DisplayMode
    {
        DISPLAY_MODE_SYSTEM = 0,
        DISPLAY_MODE_LIGHT = 1,
        DISPLAY_MODE_DARK = 2
    };
    Q_ENUM(DisplayMode)

    enum SideBarType
    {
        SIDE_BAR_OFF = 0,
        SIDE_BAR_LANDSCAPE,
        SIDE_BAR_PORTRAIT,
        SIDE_BAR_BOTH,

        SIDE_BAR_LAST = SIDE_BAR_BOTH
    };
    Q_ENUM(SideBarType)

    enum SideBarPosition
    {
        SIDE_BAR_POSITION_LEFT = 0,
        SIDE_BAR_POSITION_RIGHT,

        SIDE_BAR_POSITION_LAST = SIDE_BAR_POSITION_RIGHT
    };
    Q_ENUM(SideBarPosition)

    enum UiPage
    {
        UI_PAGE_NONE = 0,
        UI_PAGE_HOME,
        UI_PAGE_NOTIFICATIONS,
        UI_PAGE_SEARCH,
        UI_PAGE_MESSAGES
    };
    Q_ENUM(UiPage)

    enum PostType
    {
        POST_STANDALONE = 0,
        POST_ROOT,
        POST_REPLY,
        POST_LAST_REPLY,
        POST_THREAD // only in thread model
    };
    Q_ENUM(PostType)

    static QString postTypeToString(PostType postType);
    static PostType stringToPostType(const QString& str);

    // A sequence of thread posts can be folded up in the timeline.
    enum FoldedPostType
    {
        FOLDED_POST_NONE,
        FOLDED_POST_FIRST,
        FOLDED_POST_SUBSEQUENT
    };
    Q_ENUM(FoldedPostType)

    static QString foldedPostTypeToString(FoldedPostType foldedPostType);
    static FoldedPostType stringToFoldedPostType(const QString& str);

    enum ThreadPostType
    {
        THREAD_NONE = 0,
        THREAD_TOP = 1,
        THREAD_PARENT = 2,
        THREAD_ENTRY = 4, // Post that was selected to retrieve the thread
        THREAD_FIRST_DIRECT_CHILD = 8,
        THREAD_DIRECT_CHILD = 16,
        THREAD_CHILD = 32,
        THREAD_LEAF = 64
    };
    Q_ENUM(ThreadPostType);

    enum ReplyRestriction
    {
        REPLY_RESTRICTION_NONE = 0,
        REPLY_RESTRICTION_UNKNOWN = 1,
        REPLY_RESTRICTION_NOBODY = 2,
        REPLY_RESTRICTION_MENTIONED = 4,
        REPLY_RESTRICTION_FOLLOWING = 8,
        REPLY_RESTRICTION_LIST = 16,
        REPLY_RESTRICTION_FOLLOWER = 32
    };
    Q_ENUM(ReplyRestriction)

    enum StatusLevel
    {
        STATUS_LEVEL_INFO = 0,
        STATUS_LEVEL_ERROR
    };
    Q_ENUM(StatusLevel)

    enum NotificationReason
    {
        // Must match ATProto::AppBskyNotification::NotificationReason
        NOTIFICATION_REASON_LIKE = int(ATProto::AppBskyNotification::NotificationReason::LIKE),
        NOTIFICATION_REASON_REPOST = int(ATProto::AppBskyNotification::NotificationReason::REPOST),
        NOTIFICATION_REASON_FOLLOW = int(ATProto::AppBskyNotification::NotificationReason::FOLLOW),
        NOTIFICATION_REASON_MENTION = int(ATProto::AppBskyNotification::NotificationReason::MENTION),
        NOTIFICATION_REASON_REPLY = int(ATProto::AppBskyNotification::NotificationReason::REPLY),
        NOTIFICATION_REASON_QUOTE = int(ATProto::AppBskyNotification::NotificationReason::QUOTE),
        NOTIFICATION_REASON_STARTERPACK_JOINED = int(ATProto::AppBskyNotification::NotificationReason::STARTERPACK_JOINED),
        NOTIFICATION_REASON_VERIFIED = int(ATProto::AppBskyNotification::NotificationReason::VERIFIED),
        NOTIFICATION_REASON_UNVERIFIED = int(ATProto::AppBskyNotification::NotificationReason::UNVERIFIED),
        NOTIFICATION_REASON_LIKE_VIA_REPOST = int(ATProto::AppBskyNotification::NotificationReason::LIKE_VIA_REPOST),
        NOTIFICATION_REASON_REPOST_VIA_REPOST = int(ATProto::AppBskyNotification::NotificationReason::REPOST_VIA_REPOST),
        NOTIFICATION_REASON_SUBSCRIBED_POST = int(ATProto::AppBskyNotification::NotificationReason::SUBSCRIBED_POST),
        NOTIFICATION_REASON_UNKNOWN = int(ATProto::AppBskyNotification::NotificationReason::UNKNOWN),

        // Additional reasons
        NOTIFICATION_REASON_INVITE_CODE_USED,
        NOTIFICATION_REASON_DIRECT_MESSAGE,
        NOTIFICATION_REASON_DIRECT_MESSAGE_REACTION,
        NOTIFICATION_REASON_CHAT_JOIN_REQUEST,
        NOTIFICATION_REASON_NEW_LABELS
    };
    Q_ENUM(NotificationReason)

    enum NotifcationFilterIncludeType
    {
        NOTIFICATION_FILTER_INCLUDE_ALL = int (ATProto::AppBskyNotification::FilterablePreference::IncludeType::ALL),
        NOTIFICATION_FILTER_INCLUDE_FOLLOWS = int (ATProto::AppBskyNotification::FilterablePreference::IncludeType::FOLLOWS),
        NOTIFICATION_FILTER_INCLUDE_UNKNOWN = int (ATProto::AppBskyNotification::FilterablePreference::IncludeType::UNKNOWN)
    };
    Q_ENUM(NotifcationFilterIncludeType)

    enum AllowActivitySubscriptionsType
    {
        ALLOW_ACTIVITY_SUBSCRIPTIONS_FOLLOWERS = int (ATProto::AppBskyActor::AllowSubscriptionsType::FOLLOWERS),
        ALLOW_ACTIVITY_SUBSCRIPTIONS_MUTUALS = int (ATProto::AppBskyActor::AllowSubscriptionsType::MUTUALS),
        ALLOW_ACTIVITY_SUBSCRIPTIONS_NONE = int (ATProto::AppBskyActor::AllowSubscriptionsType::NONE)
    };
    Q_ENUM(AllowActivitySubscriptionsType)

    enum ShowButtonToType
    {
        SHOW_BUTTON_TO_USERS_I_FOLLOW = int(ATProto::AppBskyActor::ShowButtonToEnum::USERS_I_FOLLOW),
        SHOW_BUTTON_TO_EVERYONE = int(ATProto::AppBskyActor::ShowButtonToEnum::EVERYONE),
        SHOW_BUTTON_TO_NONE = int(ATProto::AppBskyActor::ShowButtonToEnum::NONE),
        SHOW_BUTTON_TO_UNKNOWN = int(ATProto::AppBskyActor::ShowButtonToEnum::UNKNOWN)
    };
    Q_ENUM(ShowButtonToType)

    enum AuthorListType
    {
        AUTHOR_LIST_FOLLOWS = 0,
        AUTHOR_LIST_FOLLOWERS,
        AUTHOR_LIST_KNOWN_FOLLOWERS,
        AUTHOR_LIST_BLOCKS,
        AUTHOR_LIST_MUTES,
        AUTHOR_LIST_LIKES,
        AUTHOR_LIST_REPOSTS,
        AUTHOR_LIST_SEARCH_RESULTS,
        AUTHOR_LIST_LIST_MEMBERS,
        AUTHOR_LIST_TRUSTED_VERIFIERS,
        AUTHOR_LIST_SUGGESTIONS,
        AUTHOR_LIST_LABELERS,
        AUTHOR_LIST_ACTIVITY_SUBSCRIPTIONS,
        AUTHOR_LIST_ACTIVE_FOLLOWS,
        AUTHOR_LIST_VERIFICATIONS,
        AUTHOR_LIST_BLOCKED_BY,
        AUTHOR_LIST_VERIFIED_BY,
        AUTHOR_LIST_RSVP_GOING
    };
    Q_ENUM(AuthorListType)

    enum ChatAuthorListType
    {
        CHAT_AUTHOR_LIST_MEMBERS = 0,
        CHAT_AUTHOR_LIST_JOIN_REQUESTS
    };
    Q_ENUM(ChatAuthorListType)

    enum ContentVisibility
    {
        CONTENT_VISIBILITY_SHOW = 0,
        CONTENT_VISIBILITY_WARN_MEDIA = 1,
        CONTENT_VISIBILITY_WARN_POST = 2,
        CONTENT_VISIBILITY_HIDE_MEDIA = 3,
        CONTENT_VISIBILITY_HIDE_POST = 4,

        CONTENT_VISIBILITY_LAST = CONTENT_VISIBILITY_HIDE_POST
    };
    Q_ENUM(ContentVisibility)

    enum ContentPrefVisibility
    {
        CONTENT_PREF_VISIBILITY_SHOW = (int)ATProto::AppBskyActor::ContentLabelPref::Visibility::SHOW,
        CONTENT_PREF_VISIBILITY_WARN = (int)ATProto::AppBskyActor::ContentLabelPref::Visibility::WARN,
        CONTENT_PREF_VISIBILITY_HIDE = (int)ATProto::AppBskyActor::ContentLabelPref::Visibility::HIDE,
        CONTENT_PREF_VISIBILITY_UNKNOWN = (int)ATProto::AppBskyActor::ContentLabelPref::Visibility::UNKNOWN,

        CONTENT_PREF_VISIBILITY_LAST = CONTENT_PREF_VISIBILITY_UNKNOWN
    };
    Q_ENUM(ContentPrefVisibility)

    static ContentPrefVisibility toContentPrefVisibility(ContentVisibility);

    enum LabelTarget
    {
        LABEL_TARGET_CONTENT,
        LABEL_TARGET_MEDIA
    };
    Q_ENUM(LabelTarget)

    enum LabelSeverity
    {
        LABEL_SEVERITY_NONE,
        LABEL_SEVERITY_INFO,
        LABEL_SEVERITY_ALERT
    };
    Q_ENUM(LabelSeverity)

    enum ReportCategoryType
    {
        REPORT_CATEGORY_TYPE_NULL = -1,

        REPORT_CATEGORY_OZONE_VIOLENCE = (int)ATProto::ComATProtoModeration::CategoryType::OZONE_VIOLENCE,
        REPORT_CATEGORY_TYPE_OZONE_SEXUAL = (int)ATProto::ComATProtoModeration::CategoryType::OZONE_SEXUAL,
        REPORT_CATEGORY_TYPE_OZONE_CHILD = (int)ATProto::ComATProtoModeration::CategoryType::OZONE_CHILD,
        REPORT_CATEGORY_TYPE_OZONE_HARASSMENT = (int)ATProto::ComATProtoModeration::CategoryType::OZONE_HARASSMENT,
        REPORT_CATEGORY_TYPE_OZONE_MISLEADING = (int)ATProto::ComATProtoModeration::CategoryType::OZONE_MISLEADING,
        REPORT_CATEGORY_TYPE_OZONE_RULE = (int)ATProto::ComATProtoModeration::CategoryType::OZONE_RULE,
        REPORT_CATEGORY_TYPE_OZONE_SELF_HARM = (int)ATProto::ComATProtoModeration::CategoryType::OZONE_SELF_HARM,
        REPORT_CATEGORY_TYPE_OZONE_OTHER = (int)ATProto::ComATProtoModeration::CategoryType::OZONE_OTHER,

        REPORT_CATEGORY_FIRST = REPORT_CATEGORY_OZONE_VIOLENCE,
        REPORT_CATEGORY_LAST = REPORT_CATEGORY_TYPE_OZONE_OTHER
    };
    Q_ENUM(ReportCategoryType)

    enum ReportReasonType
    {
        REPORT_REASON_TYPE_NULL = -1,

        /* DEPRECATED
        REPORT_REASON_TYPE_SPAM = (int)ATProto::ComATProtoModeration::ReasonType::SPAM,
        REPORT_REASON_TYPE_VIOLATION = (int)ATProto::ComATProtoModeration::ReasonType::VIOLATION,
        REPORT_REASON_TYPE_MISLEADING = (int)ATProto::ComATProtoModeration::ReasonType::MISLEADING,
        REPORT_REASON_TYPE_SEXUAL = (int)ATProto::ComATProtoModeration::ReasonType::SEXUAL,
        REPORT_REASON_TYPE_RUDE = (int)ATProto::ComATProtoModeration::ReasonType::RUDE,
        REPORT_REASON_TYPE_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OTHER,
        REPORT_REASON_TYPE_APPEAL = (int)ATProto::ComATProtoModeration::ReasonType::APPEAL
        */

        REPORT_REASON_TYPE_OZONE_APPEAL = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_APPEAL,
        REPORT_REASON_TYPE_OZONE_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_OTHER,

        REPORT_REASON_TYPE_OZONE_VIOLENCE_ANIMAL = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_VIOLENCE_ANIMAL,
        REPORT_REASON_TYPE_OZONE_VIOLENCE_THREATS = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_VIOLENCE_THREATS,
        REPORT_REASON_TYPE_OZONE_VIOLENCE_GRAPHIC_CONTENT = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_VIOLENCE_GRAPHIC_CONTENT,
        REPORT_REASON_TYPE_OZONE_VIOLENCE_GLORIFICATION = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_VIOLENCE_GLORIFICATION,
        REPORT_REASON_TYPE_OZONE_VIOLENCE_EXTREMIST_CONTENT = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_VIOLENCE_EXTREMIST_CONTENT,
        REPORT_REASON_TYPE_OZONE_VIOLENCE_TRAFFICKING = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_VIOLENCE_TRAFFICKING,
        REPORT_REASON_TYPE_OZONE_VIOLENCE_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_VIOLENCE_OTHER,

        REPORT_REASON_TYPE_OZONE_SEXUAL_ABUSE_CONTENT = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SEXUAL_ABUSE_CONTENT,
        REPORT_REASON_TYPE_OZONE_SEXUAL_NCII = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SEXUAL_NCII,
        REPORT_REASON_TYPE_OZONE_SEXUAL_DEEP_FAKE = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SEXUAL_DEEP_FAKE,
        REPORT_REASON_TYPE_OZONE_SEXUAL_ANIMAL = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SEXUAL_ANIMAL,
        REPORT_REASON_TYPE_OZONE_SEXUAL_UNLABELED = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SEXUAL_UNLABELED,
        REPORT_REASON_TYPE_OZONE_SEXUAL_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SEXUAL_OTHER,

        REPORT_REASON_TYPE_OZONE_CHILD_SAFETY_CSAM = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_CHILD_SAFETY_CSAM,
        REPORT_REASON_TYPE_OZONE_CHILD_SAFETY_GROOM = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_CHILD_SAFETY_GROOM,
        REPORT_REASON_TYPE_OZONE_CHILD_SAFETY_PRIVACY = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_CHILD_SAFETY_PRIVACY,
        REPORT_REASON_TYPE_OZONE_CHILD_SAFETY_HARASSMENT = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_CHILD_SAFETY_HARASSMENT,
        REPORT_REASON_TYPE_OZONE_CHILD_SAFETY_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_CHILD_SAFETY_OTHER,

        REPORT_REASON_TYPE_OZONE_HARASSMENT_TROLL = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_HARASSMENT_TROLL,
        REPORT_REASON_TYPE_OZONE_HARASSMENT_TARGETED = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_HARASSMENT_TARGETED,
        REPORT_REASON_TYPE_OZONE_HARASSMENT_HATE_SPEECH = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_HARASSMENT_HATE_SPEECH,
        REPORT_REASON_TYPE_OZONE_HARASSMENT_DOXXING = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_HARASSMENT_DOXXING,
        REPORT_REASON_TYPE_OZONE_HARASSMENT_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_HARASSMENT_OTHER,

        REPORT_REASON_TYPE_OZONE_MISLEADING_BOT = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_MISLEADING_BOT,
        REPORT_REASON_TYPE_OZONE_MISLEADING_IMPERSONATION = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_MISLEADING_IMPERSONATION,
        REPORT_REASON_TYPE_OZONE_MISLEADING_SPAM = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_MISLEADING_SPAM,
        REPORT_REASON_TYPE_OZONE_MISLEADING_SCAM = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_MISLEADING_SCAM,
        REPORT_REASON_TYPE_OZONE_MISLEADING_ELECTIONS = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_MISLEADING_ELECTIONS,
        REPORT_REASON_TYPE_OZONE_MISLEADING_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_MISLEADING_OTHER,

        REPORT_REASON_TYPE_OZONE_RULE_SITE_SECURITY = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_RULE_SITE_SECURITY,
        REPORT_REASON_TYPE_OZONE_RULE_PROHIBITED_SALES = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_RULE_PROHIBITED_SALES,
        REPORT_REASON_TYPE_OZONE_RULE_BAN_EVASION = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_RULE_BAN_EVASION,
        REPORT_REASON_TYPE_OZONE_RULE_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_RULE_OTHER,

        REPORT_REASON_TYPE_OZONE_SELF_HARM_CONTENT = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SELF_HARM_CONTENT,
        REPORT_REASON_TYPE_OZONE_SELF_HARM_ED = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SELF_HARM_ED,
        REPORT_REASON_TYPE_OZONE_SELF_HARM_STUNTS = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SELF_HARM_STUNTS,
        REPORT_REASON_TYPE_OZONE_SELF_HARM_SUBSTANCES = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SELF_HARM_SUBSTANCES,
        REPORT_REASON_TYPE_OZONE_SELF_HARM_OTHER = (int)ATProto::ComATProtoModeration::ReasonType::OZONE_SELF_HARM_OTHER
    };
    Q_ENUM(ReportReasonType)

    enum MutedPostReason
    {
        MUTED_POST_NONE = 0,
        MUTED_POST_AUTHOR,
        MUTED_POST_WORDS
    };
    Q_ENUM(MutedPostReason)

    enum ListPurpose
    {
        LIST_PURPOSE_MOD = (int)ATProto::AppBskyGraph::ListPurpose::MOD_LIST,
        LIST_PURPOSE_CURATE = (int)ATProto::AppBskyGraph::ListPurpose::CURATE_LIST,
        LIST_PURPOSE_REFERENCE = (int)ATProto::AppBskyGraph::ListPurpose::REFERENCE_LIST,
        LIST_PURPOSE_UNKNOWN = (int)ATProto::AppBskyGraph::ListPurpose::UNKNOWN
    };
    Q_ENUM(ListPurpose)

    enum ListType
    {
        LIST_TYPE_ALL,
        LIST_TYPE_BLOCKS,
        LIST_TYPE_MUTES,
        LIST_TYPE_SAVED,
        LIST_TYPE_MEMBER_OF_LIST
    };
    Q_ENUM(ListType)

    enum StarterPackType
    {
        STARTER_PACK_TYPE_AUTHOR,
        STARTER_PACK_TYPE_SEARCH,
        STARTER_PACK_TYPE_MEMBER_OF
    };
    Q_ENUM(StarterPackType)

    enum WebTileType
    {
        WEB_TILE_TYPE_INSTALLED
    };
    Q_ENUM(WebTileType)

    enum TripleBool
    {
        TRIPLE_BOOL_UNKNOWN,
        TRIPLE_BOOL_NO,
        TRIPLE_BOOL_YES
    };
    Q_ENUM(TripleBool)

    enum AuthorFeedFilter
    {
        AUTHOR_FEED_FILTER_NONE,
        AUTHOR_FEED_FILTER_POSTS,
        AUTHOR_FEED_FILTER_REPLIES,
        AUTHOR_FEED_FILTER_MEDIA,
        AUTHOR_FEED_FILTER_VIDEO,
        AUTHOR_FEED_FILTER_REPOSTS
    };
    Q_ENUM(AuthorFeedFilter)

    enum PhotoType {
        PHOTO_TYPE_AVATAR,
        PHOTO_TYPE_BANNER
    };
    Q_ENUM(PhotoType)

    enum FontType
    {
        FONT_NORMAL,
        FONT_BOLD,
        FONT_ITALIC,
        FONT_BOLD_ITALIC,
        FONT_STRIKETHROUGH,
        FONT_MONOSPACE,
        FONT_SMALL_CAPS,
        FONT_CURSIVE,
        FONT_FULLWIDTH,
        FONT_DOUBLE_STRUCK,
        FONT_BUBBLE,
        FONT_SQUARE
    };
    Q_ENUM(FontType)

    enum AllowIncomingChat
    {
        ALLOW_INCOMING_CHAT_ALL = (int)ATProto::AppBskyActor::AllowIncomingType::ALL,
        ALLOW_INCOMING_CHAT_NONE = (int)ATProto::AppBskyActor::AllowIncomingType::NONE,
        ALLOW_INCOMING_CHAT_FOLLOWING = (int)ATProto::AppBskyActor::AllowIncomingType::FOLLOWING
    };
    Q_ENUM(AllowIncomingChat)

    enum ConvoStatus
    {
        CONVO_STATUS_REQUEST = (int)ATProto::ChatBskyConvo::ConvoStatus::REQUEST,
        CONVO_STATUS_ACCEPTED = (int)ATProto::ChatBskyConvo::ConvoStatus::ACCEPTED,
        CONVO_STATUS_UNKNOWN = (int)ATProto::ChatBskyConvo::ConvoStatus::UNKNOWN
    };
    Q_ENUM(ConvoStatus)

    enum ConvoLockStatus
    {
        CONVO_LOCK_STATUS_UNLOCKED = (int)ATProto::ChatBskyConvo::ConvoLockStatus::UNLOCKED,
        CONVO_LOCK_STATUS_LOCKED = (int)ATProto::ChatBskyConvo::ConvoLockStatus::LOCKED,
        CONVO_LOCK_STATUS_LOCKED_PERMANENTLY = (int)ATProto::ChatBskyConvo::ConvoLockStatus::LOCKED_PERMANENTLY,
        CONVO_LOCK_STATUS_UNKNOWN = (int)ATProto::ChatBskyConvo::ConvoLockStatus::UNKNOWN,
    };
    Q_ENUM(ConvoLockStatus)

    enum ConvoKind
    {
        CONVO_KIND_DIRECT,
        CONVO_KIND_GROUP
    };
    Q_ENUM(ConvoKind)

    enum ConvoMemberKind
    {
        CONVO_MEMBER_KIND_DIRECT,
        CONVO_MEMBER_KIND_GROUP,
        CONVO_MEMBER_KIND_PAST_GROUP,
        CONVO_MEMBER_KIND_UNKNOWN
    };
    Q_ENUM(ConvoMemberKind)

    enum ConvoMemberRole
    {
        CONVO_MEMBER_ROLE_OWNER = (int)ATProto::ChatBskyActor::MemberRole::OWNER,
        CONVO_MEMBER_ROLE_STANDARD = (int)ATProto::ChatBskyActor::MemberRole::STANDARD,
        CONVO_MEMBER_ROLE_UNKNOWN = (int)ATProto::ChatBskyActor::MemberRole::UNKNOWN
    };
    Q_ENUM(ConvoMemberRole)

    enum JoinLinkEnabledStatus
    {
        JOIN_LINK_ENABLED_STATUS_ENABLED = (int)ATProto::ChatBskyGroup::LinkEnabledStatus::ENABLED,
        JOIN_LINK_ENABLED_STATUS_DISABLED = (int)ATProto::ChatBskyGroup::LinkEnabledStatus::DISABLED,
        JOIN_LINK_ENABLED_STATUS_UKNOWN = (int)ATProto::ChatBskyGroup::LinkEnabledStatus::UNKNOWN
    };
    Q_ENUM(JoinLinkEnabledStatus)

    enum JoinRule
    {
        JOIN_RULE_ANYONE = (int)ATProto::ChatBskyGroup::JoinRule::ANYONE,
        JOIN_RULE_FOLLOWED_BY_OWNER = (int)ATProto::ChatBskyGroup::JoinRule::FOLLOWED_BY_OWNER,
        JOIN_RULE_UNKNOWN = (int)ATProto::ChatBskyGroup::JoinRule::UNKNOWN
    };
    Q_ENUM(JoinRule)

    enum MessageEmbedType
    {
        MESSAGE_EMBED_NONE,
        MESSAGE_EMBED_RECORD,
        MESSAGE_EMBED_JOIN_LINK
    };
    Q_ENUM(MessageEmbedType)

    enum ThreadStyle
    {
        THREAD_STYLE_BAR,
        THREAD_STYLE_LINE
    };
    Q_ENUM(ThreadStyle)

    enum Script
    {
        SCRIPT_LATIN = 0,
        SCRIPT_CHINESE = 1,
        SCRIPT_DEVANAGARI = 2,
        SCRIPT_JAPANESE = 3,
        SCRIPT_KOREAN = 4,

        SCRIPT_LAST = SCRIPT_KOREAN
    };
    Q_ENUM(Script)
    Q_INVOKABLE static QString scriptToString(Script script);

    enum LanguageSource
    {
        LANGUAGE_SOURCE_NONE,
        LANGUAGE_SOURCE_USER,
        LANGUAGE_SOURCE_AUTO
    };
    Q_ENUM(LanguageSource)


    enum FavoriteType
    {
        FAVORITE_FEED,
        FAVORITE_LIST,
        FAVORITE_SEARCH
    };
    Q_ENUM(FavoriteType)

    enum ActorTarget
    {
        ACTOR_TARGET_ALL = (int)ATProto::AppBskyActor::ActorTarget::ALL,
        ACTOR_TARGET_EXCLUDE_FOLLOWING = (int)ATProto::AppBskyActor::ActorTarget::EXCLUDE_FOLLOWING,
        ACTOR_TARGET_UNKNOWN = (int)ATProto::AppBskyActor::ActorTarget::UNKNOWN
    };
    Q_ENUM(ActorTarget)

    enum ContentMode
    {
        CONTENT_MODE_UNSPECIFIED = (int)ATProto::AppBskyFeed::ContentMode::UNSPECIFIED,
        CONTENT_MODE_VIDEO = (int)ATProto::AppBskyFeed::ContentMode::VIDEO,
        CONTENT_MODE_UNKNOWN = (int)ATProto::AppBskyFeed::ContentMode::UNKNOWN,

        // Not defined by ATProto
        CONTENT_MODE_MEDIA = 100,
        CONTENT_MODE_MEDIA_TILES = 101,
        CONTENT_MODE_VIDEO_TILES = 102,

        CONTENT_MODE_LAST = CONTENT_MODE_VIDEO_TILES
    };
    Q_ENUM(ContentMode)
    static ContentMode contentModeToFilterMode(ContentMode contentMode);

    enum FeedType
    {
        FEED_GENERIC,
        FEED_GENERATOR,
        FEED_LIST,
        FEED_AUTHOR,
        FEED_SEARCH
    };
    Q_ENUM(FeedType)

    enum VideoQuality
    {
        VIDEO_QUALITY_HD,
        VIDEO_QUALITY_HD_WIFI,
        VIDEO_QUALITY_SD,

        VIDEO_QUALITY_LAST = VIDEO_QUALITY_SD
    };
    Q_ENUM(VideoQuality)

    enum VideoPresentation
    {
        VIDEO_PRESENTATION_DEFAULT = (int)ATProto::AppBskyEmbed::VideoPresentation::DEFAULT,
        VIDEO_PRESENTATION_GIF = (int)ATProto::AppBskyEmbed::VideoPresentation::GIF,
        VIDEO_PRESENTATION_UNKNOWN = (int)ATProto::AppBskyEmbed::VideoPresentation::UNKNOWN
    };
    Q_ENUM(VideoPresentation)

    enum FavoritesBarPosition
    {
        FAVORITES_BAR_POSITION_TOP,
        FAVORITES_BAR_POSITION_BOTTOM,
        FAVORITES_BAR_POSITION_NONE,

        FAVORITES_BAR_POSITION_LAST = FAVORITES_BAR_POSITION_NONE
    };
    Q_ENUM(FavoritesBarPosition)

    enum ImagePreview
    {
        IMAGE_PREVIEW_GRID_AND_CAROUSEL,
        IMAGE_PREVIEW_GRID_PAGES,
        IMAGE_PREVIEW_CAROUSEL,

        IMAGE_PREVIEW_LAST = IMAGE_PREVIEW_CAROUSEL
    };
    Q_ENUM(ImagePreview)

    enum VerifiedStatus
    {
        VERIFIED_STATUS_VALID = (int)ATProto::AppBskyActor::VerifiedStatusEnum::VALID,
        VERIFIED_STATUS_INVALID = (int)ATProto::AppBskyActor::VerifiedStatusEnum::INVALID,
        VERIFIED_STATUS_NONE = (int)ATProto::AppBskyActor::VerifiedStatusEnum::NONE,
        VERIFIED_STATUS_UNKNOWN = (int)ATProto::AppBskyActor::VerifiedStatusEnum::UNKNOWN
    };
    Q_ENUM(VerifiedStatus)

    enum ActorStatus
    {
        ACTOR_STATUS_LIVE = (int)ATProto::AppBskyActor::ActorStatus::LIVE,
        ACTOR_STATUS_UNKNOWN = (int)ATProto::AppBskyActor::ActorStatus::UNKNOWN
    };
    Q_ENUM(ActorStatus)

    enum TrendStatus
    {
        TREND_STATUS_HOT = (int)ATProto::AppBskyUnspecced::TrendStatus::HOT,
        TREND_STATUS_UNKNOWN = (int)ATProto::AppBskyUnspecced::TrendStatus::UNKNOWN
    };
    Q_ENUM(TrendStatus)

    enum NonActiveUserAction
    {
        NON_ACTIVE_USER_LIKE,
        NON_ACTIVE_USER_BOOKMARK,
        NON_ACTIVE_USER_REPLY,
        NON_ACTIVE_USER_REPOST,
        NON_ACTIVE_USER_FOLLOW
    };
    Q_ENUM(NonActiveUserAction)

    enum PostThreadType
    {
        POST_THREAD_NORMAL,
        POST_THREAD_UNROLLED,
        POST_THREAD_ENTRY_AUTHOR_POSTS
    };
    Q_ENUM(PostThreadType)

    enum FeedbackType
    {
        FEEDBACK_NONE,
        FEEDBACK_MORE_LIKE_THIS,
        FEEDBACK_LESS_LIKE_THIS
    };
    Q_ENUM(FeedbackType)

    enum HideReasonType
    {
        HIDE_REASON_NONE = 0,
        HIDE_REASON_MUTED_AUTHOR,
        HIDE_REASON_HIDE_FROM_FOLLOWING_FEED,
        HIDE_REASON_LABEL,
        HIDE_REASON_MUTED_WORD,
        HIDE_REASON_HIDE_FOLLOWING_FROM_FEED,
        HIDE_REASON_LANGUAGE,
        HIDE_REASON_QUOTE_BLOCKED_POST,
        HIDE_REASON_REPLY_TO_UNFOLLOWED,
        HIDE_REASON_REPLY_THREAD_UNFOLLOWED,
        HIDE_REASON_SELF_REPOST,
        HIDE_REASON_FOLLOWING_REPOST,
        HIDE_REASON_REPLY,
        HIDE_REASON_REPOST,
        HIDE_REASON_QUOTE,
        HIDE_REASON_CONTENT_MODE,
        HIDE_REASON_ANY
    };
    Q_ENUM(HideReasonType)
    Q_INVOKABLE static QString hideReasonToString(HideReasonType reason);

    enum ValueType
    {
        VALUE_TYPE_INT,
        VALUE_TYPE_STRING,
        VALUE_TYPE_BASIC_PROFILE,
        VALUE_TYPE_MUTED_WORD_ENTRY,
        VALUE_TYPE_LABELER_DID,
        VALUE_TYPE_LIST_VIEW_BASIC
    };
    Q_ENUM(ValueType)

    enum ReplyOrder
    {
        REPLY_ORDER_SMART,
        REPLY_ORDER_OLDEST_FIRST,
        REPLY_ORDER_NEWEST_FIRST,
        REPLY_ORDER_POPULARITY,
        REPLY_ORDER_ENGAGEMENT,

        REPLY_ORDER_LAST = REPLY_ORDER_ENGAGEMENT
    };
    Q_ENUM(ReplyOrder)
    Q_INVOKABLE static QString replyOrderToString(ReplyOrder replyOrder);

    enum FeedOrder
    {
        FEED_ORDER_PER_FEED,
        FEED_ORDER_NEW_TO_OLD,
        FEED_ORDER_OLD_TO_NEW,

        FEED_ORDER_LAST = FEED_ORDER_OLD_TO_NEW
    };
    Q_ENUM(FeedOrder)

    enum GifProvider
    {
        GIF_PROVIDER_KLIPY,
        GIF_PROVIDER_GIPHY,
        GIF_PROVIDER_TENOR
    };
    Q_ENUM(GifProvider)

    enum LinkType
    {
        LINK_TYPE_WEB = 0,
        LINK_TYPE_MENTION = 1,
    };
    Q_ENUM(LinkType)

    enum AuthorSearchFilter
    {
        AUTHOR_SEARCH_FILTER_NONE,
        AUTHOR_SEARCH_FILTER_CHAT_ONLY,
        AUTHOR_SEARCH_FILTER_GROUP_CHAT_ONLY
    };
    Q_ENUM(AuthorSearchFilter)

    enum TranslateApp
    {
        TRANSLATE_APP_GOOGLE = 0,
        TRANSLATE_APP_DEEPL,
        TRANSLATE_APP_OTHER,

        TRANSLATE_APP_LAST = TRANSLATE_APP_OTHER
    };
    Q_ENUM(TranslateApp)

    enum LanguageDetectionMethod
    {
        LANGUAGE_DETECTION_TAG = 0,
        LANGUAGE_DETECTION_AUTO,
        LANGUAGE_DETECTION_TAG_AUTO,

        LANGUAGE_DETECTION_LAST = LANGUAGE_DETECTION_TAG_AUTO
    };
    Q_ENUM(LanguageDetectionMethod)

    enum OzoneReportSubjectType
    {
        OZONE_REPORT_SUBJECT_REPO_REF,
        OZONE_REPORT_SUBJECT_STRONG_REF,
        OZONE_REPORT_SUBJECT_CONVO_REF,
        OZONE_REPORT_SUBJECT_MESSAGE_REF,
        OZONE_REPORT_SUBJECT_UNKNOWN
    };
    Q_ENUM(OzoneReportSubjectType)

    enum OzoneReportStatus
    {
        OZONE_REPORT_STATUS_PENDING = (int)ATProto::ToolsOzoneInbox::ReportStatusEnum::PENDING,
        OZONE_REPORT_STATUS_RESOLVED = (int)ATProto::ToolsOzoneInbox::ReportStatusEnum::RESOLVED,
        OZONE_REPORT_STATUS_UNKNOWN = (int)ATProto::ToolsOzoneInbox::ReportStatusEnum::UNKNOWN
    };
    Q_ENUM(OzoneReportStatus)

    enum OzoneResolutionOutcome
    {
        OZONE_RESOLUTION_OUTCOME_ACTION_TAKEN = (int)ATProto::ToolsOzoneInbox::ResolutionOutcomeEnum::ACTION_TAKEN,
        OZONE_RESOLUTION_OUTCOME_NO_ACTION = (int)ATProto::ToolsOzoneInbox::ResolutionOutcomeEnum::NO_ACTION,
        OZONE_RESOLUTION_OUTCOME_OTHER = (int)ATProto::ToolsOzoneInbox::ResolutionOutcomeEnum::OTHER,
        OZONE_RESOLUTION_OUTCOME_UNKNOWN = (int)ATProto::ToolsOzoneInbox::ResolutionOutcomeEnum::UNKNOWN
    };
    Q_ENUM(OzoneResolutionOutcome)

    enum OzoneEnforcementState
    {
        OZONE_ENFORCEMENT_STATE_NONE = (int)ATProto::ToolsOzoneInbox::EnforcementStateEnum::NONE,
        OZONE_ENFORCEMENT_STATE_LABELED = (int)ATProto::ToolsOzoneInbox::EnforcementStateEnum::LABELED,
        OZONE_ENFORCEMENT_STATE_REMOVED = (int)ATProto::ToolsOzoneInbox::EnforcementStateEnum::REMOVED,
        OZONE_ENFORCEMENT_STATE_SUSPENDED = (int)ATProto::ToolsOzoneInbox::EnforcementStateEnum::SUSPENDED,
        OZONE_ENFORCEMENT_STATE_TAKENDOWN = (int)ATProto::ToolsOzoneInbox::EnforcementStateEnum::TAKENDOWN,
        OZONE_ENFORCEMENT_STATE_UNKNOWN = (int)ATProto::ToolsOzoneInbox::EnforcementStateEnum::UNKNOWN,
    };
    Q_ENUM(OzoneEnforcementState)

    enum OzoneAppealState
    {
        OZONE_APPEAL_STATE_NONE = (int)ATProto::ToolsOzoneInbox::AppealStateEnum::NONE,
        OZONE_APPEAL_STATE_PENDING = (int)ATProto::ToolsOzoneInbox::AppealStateEnum::PENDING,
        OZONE_APPEAL_STATE_RESOLVED = (int)ATProto::ToolsOzoneInbox::AppealStateEnum::RESOLVED,
        OZONE_APPEAL_STATE_SUPERSEDED = (int)ATProto::ToolsOzoneInbox::AppealStateEnum::SUPERSEDED,
        OZONE_APPEAL_STATE_EXPIRED = (int)ATProto::ToolsOzoneInbox::AppealStateEnum::EXPIRED,
        OZONE_APPEAL_STATE_UNKNOWN = (int)ATProto::ToolsOzoneInbox::AppealStateEnum::UNKNOWN
    };
    Q_ENUM(OzoneAppealState)

    enum OzoneAppealOutcome
    {
        OZONE_APPEAL_OUTCOME_APPROVED = (int)ATProto::ToolsOzoneInbox::AppealOutcomeEnum::APPROVED,
        OZONE_APPEAL_OUTCOME_DENIED = (int)ATProto::ToolsOzoneInbox::AppealOutcomeEnum::DENIED,
        OZONE_APPEAL_OUTCOME_UNKNOWN = (int)ATProto::ToolsOzoneInbox::AppealOutcomeEnum::UNKNOWN
    };
    Q_ENUM(OzoneAppealOutcome)

    enum OzoneSubjectAction
    {
        OZONE_SUBJECT_ACTION_APPEAL = (int)ATProto::ToolsOzoneInbox::SubjectActionEnum::APPEAL,
        OZONE_SUBJECT_ACTION_UNKNOWN = (int)ATProto::ToolsOzoneInbox::SubjectActionEnum::UNKNOWN
    };
    Q_ENUM(OzoneSubjectAction)

    enum OzoneAction
    {
        OZONE_ACTION_CONTENT_REMOVED,
        OZONE_ACTION_CONTENT_RESTORED,
        OZONE_ACTION_ACCOUNT_SUSPENDED,
        OZONE_ACTION_ACCOUNT_TAKEDOWN,
        OZONE_ACTION_ACCOUNT_RESTORED,
        OZONE_ACTION_LABEL_APPLIED,
        OZONE_ACTION_LABEL_REMOVED,
        OZONE_ACTION_COMMUNICATION_SENT,
        OZONE_ACTION_REPORTING_RESTRICTED,
        OZONE_ACTION_CREDENTIALS_REVOKED,
        OZONE_ACTION_UNKNOWN
    };
    Q_ENUM(OzoneAction)
    static OzoneAction labelToOzoneAction(const QString& str);

    enum OzoneAccountStanding
    {
        OZONE_ACCOUNT_STANDING_GOOD = (int)ATProto::ToolsOzoneInbox::AccountStandingEnum::GOOD,
        OZONE_ACCOUNT_STANDING_WARNING = (int)ATProto::ToolsOzoneInbox::AccountStandingEnum::WARNING,
        OZONE_ACCOUNT_STANDING_AT_RISK = (int)ATProto::ToolsOzoneInbox::AccountStandingEnum::AT_RISK,
        OZONE_ACCOUNT_STANDING_UNKNOWN = (int)ATProto::ToolsOzoneInbox::AccountStandingEnum::UNKNOWN
    };
    Q_ENUM(OzoneAccountStanding)
    Q_INVOKABLE static QString ozoneAccountStandingToString(OzoneAccountStanding standing, const QString& unknown = {});
    Q_INVOKABLE static QString ozoneAccountStandingToSymbol(OzoneAccountStanding standing);

    enum RefType
    {
        REF_TYPE_POST,
        REF_TYPE_LIST,
        REF_TYPE_FEED,
        REF_TYPE_STARTER_PACK,
        REF_TYPE_ACTOR_STATUS,
        REF_TYPE_ACTOR_LINK,
        REF_TYPE_UNKNOWN
    };
    Q_ENUM(RefType)
    static QString refTypeToString(RefType ref);

    static QString atprotoErrorToDescription(const QString& error);
};

}
