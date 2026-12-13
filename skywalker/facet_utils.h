// Copyright (C) 2025 Michel de Boer
// License: GPLv3
#pragma once
#include "facet_highlighter.h"
#include "text_differ.h"
#include <sky_tools/presence.h>
#include "enums.h"
#include "wrapped_skywalker.h"
#include "named_link.h"

namespace Skywalker {

class FacetUtils : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    Q_PROPERTY(QString textWithoutLinks READ getTextWithoutLinks WRITE setTextWithoutLinks NOTIFY textWithoutLinksChanged FINAL)
    Q_PROPERTY(QString editMention READ getEditMention WRITE setEditMention NOTIFY editMentionChanged FINAL)
    Q_PROPERTY(QString editTag READ getEditTag WRITE setEditTag NOTIFY editTagChanged FINAL)
    Q_PROPERTY(QString editCashtag READ getEditCashtag WRITE setEditCashtag NOTIFY editCashtagChanged FINAL)
    Q_PROPERTY(QString firstWebLink READ getFirstWebLink WRITE setFirstWebLink NOTIFY firstWebLinkChanged FINAL)
    Q_PROPERTY(bool cursorInFirstWebLink READ isCursorInFirstWebLink WRITE setCursorInFirstWebLink NOTIFY cursorInFirstWebLinkChanged FINAL)
    Q_PROPERTY(QString firstPostLink READ getFirstPostLink WRITE setFirstPostLink NOTIFY firstPostLinkChanged FINAL)
    Q_PROPERTY(bool cursorInFirstPostLink READ isCursorInFirstPostLink WRITE setCursorInFirstPostLink NOTIFY cursorInFirstPostLinkChanged FINAL)
    Q_PROPERTY(QString firstFeedLink READ getFirstFeedLink WRITE setFirstFeedLink NOTIFY firstFeedLinkChanged FINAL)
    Q_PROPERTY(bool cursorInFirstFeedLink READ isCursorInFirstFeedLink WRITE setCursorInFirstFeedLink NOTIFY cursorInFirstFeedLinkChanged FINAL)
    Q_PROPERTY(QString firstListLink READ getFirstListLink WRITE setFirstListLink NOTIFY firstListLinkChanged FINAL)
    Q_PROPERTY(bool cursorInFirstListLink READ isCursorInFirstListLink WRITE setCursorInFirstListLink NOTIFY cursorInFirstListLinkChanged FINAL)
    Q_PROPERTY(NamedLink::List mentions READ getMentions WRITE setMentions NOTIFY mentionsChanged FINAL)
    Q_PROPERTY(int cursorInMention READ getCursorInMention WRITE setCursorInMention NOTIFY cursorInMentionChanged FINAL)
    Q_PROPERTY(NamedLink::List webLinks READ getWebLinks WRITE setWebLinks NOTIFY webLinksChanged FINAL)
    Q_PROPERTY(int cursorInWebLink READ getCursorInWebLink WRITE setCursorInWebLink NOTIFY cursorInWebLinkChanged FINAL)
    Q_PROPERTY(NamedLink::List embeddedLinks READ getEmbeddedLinks WRITE setEmbeddedLinks NOTIFY embeddedLinksChanged FINAL)
    Q_PROPERTY(int cursorInEmbeddedLink READ getCursorInEmbeddedLink WRITE setCursorInEmbeddedLink NOTIFY cursorInEmbeddedLinkChanged FINAL)
    QML_ELEMENT

public:
    explicit FacetUtils(QObject* parent = nullptr);

    Q_INVOKABLE void setHighlightDocument(QQuickTextDocument* doc, const QString& highlightColor,
                                          const QString& errorColor,
                                          int maxLength = -1, const QString& lengthExceededColor = {});
    Q_INVOKABLE void setHighLightMaxLength(int maxLength);
    Q_INVOKABLE void extractMentionsAndLinks(const QString& text,const QString& preeditText, int cursor);
    Q_INVOKABLE bool checkMisleadingEmbeddedLinks() const;
    Q_INVOKABLE NamedLink makeNamedLink(QEnums::LinkType linkType, const QString& name, const QString& link, int startIndex, int endIndex) const;
    Q_INVOKABLE void addEmbeddedLink(const NamedLink& link);
    Q_INVOKABLE void updatedEmbeddedLink(int linkIndex, const NamedLink& link);
    Q_INVOKABLE void removeEmbeddedLink(int linkIndex);

    // Make updates due to cursor moving to a new position
    Q_INVOKABLE void updateCursor(int cursor);

    // Make updates due to changed text
    Q_INVOKABLE void updateText(const QString& prevText, const QString& text);

    // Returns a new text up to cursor with the last type char transformed into font.
    // Returns null string if last typed char was not a transformable char.
    Q_INVOKABLE QString applyFontToLastTypedChars(const QString& text,const QString& preeditText,
                                                  int cursor, int numChars, QEnums::FontType font);

    Q_INVOKABLE int getEditMentionIndex() const { return mEditMentionIndex; }
    Q_INVOKABLE int getEditTagIndex() const { return mEditTagIndex; }
    Q_INVOKABLE int getEditCashtagIndex() const { return mEditCashtagIndex; }
    Q_INVOKABLE int getLinkShorteningReduction() const { return mLinkShorteningReduction; }

    const QString& getTextWithoutLinks() const { return mTextWithoutLinks; }
    void setTextWithoutLinks(const QString& text);
    const QString& getEditMention() const { return mEditMention; }
    void setEditMention(const QString& mention);
    const QString& getEditTag() const { return mEditTag; }
    void setEditTag(const QString& tag);
    const QString& getEditCashtag() const { return mEditCashtag; }
    void setEditCashtag(const QString& tag);
    const QString& getFirstWebLink() const { return mFirstWebLink; }
    void setFirstWebLink(const QString& link);
    void setFirstWebLink(const ATProto::RichTextMaster::ParsedMatch& linkMatch, int cursor);
    bool isCursorInFirstWebLink() const { return mCursorInFirstWebLink; }
    void setCursorInFirstWebLink(bool inLink);
    const QString& getFirstPostLink() const { return mFirstPostLink; }
    void setFirstPostLink(const QString& link);
    void setFirstPostLink(const ATProto::RichTextMaster::ParsedMatch& linkMatch, int cursor);
    bool isCursorInFirstPostLink() const { return mCursorInFirstPostLink; }
    void setCursorInFirstPostLink(bool inLink);
    const QString& getFirstFeedLink() const { return mFirstFeedLink; }
    void setFirstFeedLink(const QString& link);
    void setFirstFeedLink(const ATProto::RichTextMaster::ParsedMatch& linkMatch, int cursor);
    bool isCursorInFirstFeedLink() const { return mCursorInFirstFeedLink; }
    void setCursorInFirstFeedLink(bool inLink);
    const QString& getFirstListLink() const { return mFirstListLink; }
    void setFirstListLink(const QString& link);
    void setFirstListLink(const ATProto::RichTextMaster::ParsedMatch& linkMatch, int cursor);
    bool isCursorInFirstListLink() const { return mCursorInFirstListLink; }
    void setCursorInFirstListLink(bool inLink);
    const NamedLink::List& getMentions() const { return mMentions; }
    void setMentions(const NamedLink::List& mentions);
    int getCursorInMention() const { return mCursorInMention; }
    void setCursorInMention(int index);
    const NamedLink::List& getWebLinks() const { return mWebLinks; }
    void setWebLinks(const NamedLink::List& webLinks);
    int getCursorInWebLink() const { return mCursorInWebLink; }
    void setCursorInWebLink(int index);
    const NamedLink::List& getEmbeddedLinks() const { return mEmbeddedLinks; }
    void setEmbeddedLinks(const NamedLink::List& embeddedLinks);
    int getCursorInEmbeddedLink() const { return mCursorInEmbeddedLink; }
    void setCursorInEmbeddedLink(int index);

    static int getLinkIndexForCursor(const NamedLink::List& links, int cursor);

signals:
    void textWithoutLinksChanged();
    void editMentionChanged();
    void editTagChanged();
    void editCashtagChanged();
    void firstWebLinkChanged();
    void cursorInFirstWebLinkChanged();
    void firstPostLinkChanged();
    void cursorInFirstPostLinkChanged();
    void firstFeedLinkChanged();
    void cursorInFirstFeedLinkChanged();
    void firstListLinkChanged();
    void cursorInFirstListLinkChanged();
    void mentionsChanged();
    void cursorInMentionChanged();
    void webLinksChanged();
    void cursorInWebLinkChanged();
    void embeddedLinksChanged();
    void cursorInEmbeddedLinkChanged();

private:
    void signalEmbeddedLinksUpdated();
    void verifyEmbeddedLinks();
    void updateEmbeddedLinksInsertedText(const TextDiffer::Result& diff, const QString& text);
    void updateEmbeddedLinksDeletedText(const TextDiffer::Result& diff);
    void updateEmbeddedLinksUpdatedText(const TextDiffer::Result& diff, const QString& text);
    void removeEmbeddedLinkNoSignal(int linkIndex);
    bool facetOverlapsWithEmbeddedLink(const ATProto::RichTextMaster::ParsedMatch& facet) const;

    QString mEditMention; // Mention currently being edited (without @-symbol)
    int mEditMentionIndex = 0;
    QString mEditTag; // Tag currently being edited (without #-symbol)
    int mEditTagIndex = 0;
    QString mEditCashtag; // Cashtag currently being edited (without $-symbol)
    int mEditCashtagIndex = 0;
    QString mFirstPostLink; // HTTPS link to a post
    bool mCursorInFirstPostLink = false;
    QString mFirstFeedLink; // HTTPS link to feed generator
    bool mCursorInFirstFeedLink = false;
    QString mFirstListLink; // HTTPS link to list ivew
    bool mCursorInFirstListLink = false;
    QString mFirstWebLink;
    bool mCursorInFirstWebLink = false;
    int mLinkShorteningReduction = 0;
    QString mTextWithoutLinks;
    // QStringList mMentions; // handles without leading @
    NamedLink::List mMentions;
    int mCursorInMention = -1;
    NamedLink::List mWebLinks;
    int mCursorInWebLink = -1;
    NamedLink::List mEmbeddedLinks;
    int mCursorInEmbeddedLink = -1;

    FacetHighlighter mFacetHighlighter;
};

}
