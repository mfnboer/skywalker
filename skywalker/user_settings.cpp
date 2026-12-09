// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "user_settings.h"
#include "activity_status.h"
#include "definitions.h"
#include "file_utils.h"
#include "font_downloader.h"
#include "oauth_controller.h"
#include "unicode_fonts.h"
#include <atproto/lib/at_uri.h>
#include <atproto/lib/client.h>
#include <QUuid>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <qt6keychain/keychain.h>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#endif

// NOTE: do not store user defined types (Q_DECLARE_METATYPE) in settings.
// This will break OffLineMessageChecker. This runs in an Android background process.
// For some reason these types are not available in such a process.

namespace Skywalker {

using namespace std::chrono_literals;

#if defined(Q_OS_ANDROID)
static constexpr char const* KEY_ALIAS_PASSWORD = "SkywalkerPass";
#else
static constexpr char const* KEYCHAIN_SERVICE = "Skywalker";
#endif

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
static QString tokensKeychainKey(const QString& did)
{
    return did + "/tokens";
}
#endif

static constexpr double DEFAULT_FONT_SCALE = 1.0;

static constexpr char const* VALUE_TYPE_NULL = "Null";
static constexpr char const* VALUE_TYPE_DATE = "Date";
static constexpr char const* VALUE_TYPE_DATE_TIME = "DateTime";
static constexpr char const* VALUE_TYPE_BOOL = "Bool";
static constexpr char const* VALUE_TYPE_INT = "Int";
static constexpr char const* VALUE_TYPE_DOUBLE = "Double";
static constexpr char const* VALUE_TYPE_STRING = "String";
static constexpr char const* VALUE_TYPE_STRING_LIST = "StringList";
static constexpr char const* VALUE_TYPE_JSON_DOCUMENT = "JsonDocument";
static constexpr char const* VALUE_TYPE_JSON_ARRAY = "JsonArray";
static constexpr char const* VALUE_TYPE_JSON_OBJECT = "JsonObject";

QEnums::DisplayMode UserSettings::sActiveDisplayMode(QEnums::DISPLAY_MODE_LIGHT);
QString UserSettings::sDefaultBackgroundColor("white");
QString UserSettings::sDefaultTextColor("black");
QString UserSettings::sCurrentLinkColor("blue");

int UserSettings::getActiveOnlineIntervalMins()
{
    return ActivityStatus::ACTIVE_INTERVAL / 1min;
}

UserSettings::UserSettings(QObject* parent) :
    QObject(parent)
{
    qDebug() << "Settings:" << mSettings.fileName();
    mSettings.setObjectName("UserSettings");
#if defined(Q_OS_ANDROID)
    mEncryption.init(KEY_ALIAS_PASSWORD);
#endif
    cleanup();
}

UserSettings::UserSettings(const QString& fileName, QObject* parent) :
    QObject(parent),
    mSettings(fileName, QSettings::defaultFormat())
{
    qDebug() << "Settings:" << mSettings.fileName();
    mSettings.setObjectName("UserSettings");
#if defined(Q_OS_ANDROID)
    mEncryption.init(KEY_ALIAS_PASSWORD);
#endif
    cleanup();
}

std::function<void(const QString& access, const QString& refresh)> UserSettings::getTokenSetter(const QString& did)
{
    return [this, did](const QString& access, const QString& refresh) {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        // Called from the network thread. The keyring jobs and token cache must be used
        // from the thread that owns this object.
        QMetaObject::invokeMethod(this, [this, did, access, refresh]{ saveTokens(did, access, refresh); });
#else
        saveTokens(did, access, refresh);
#endif
    };
}

bool UserSettings::isValidKeyPart(const QString& keyPart) const
{
    if (keyPart.indexOf('/') != -1)
    {
        qWarning() << "Invalid key part:" << keyPart;
        return false;
    }

    return true;
}

QString UserSettings::key(const QString& did, const QString& subkey) const
{
    return QString("%1/%2").arg(did, subkey);
}

QString UserSettings::key(const QString& did, const QString& subkey1, const QString& subkey2) const
{
    return QString("%1/%2/%3").arg(did, subkey1, subkey2);
}

static QString& uriToKey(QString& uri)
{
    Q_ASSERT(uri.indexOf('|') == -1);
    return uri.replace('/', '|');
}

static QString& keyToUri(QString& uri)
{
    return uri.replace('|', '/');
}

QString UserSettings::uriKey(const QString& did, const QString& subkey, QString uri) const
{
    return QString("%1/%2/%3").arg(did, subkey, uriToKey(uri));
}

QString UserSettings::displayKey(const QString& key) const
{
    const auto display = getActiveDisplayMode() == QEnums::DISPLAY_MODE_DARK ? "dark" : "light";
    return QString("%1/%2").arg(key, display);
}

QString UserSettings::labelsKey(const QString& did, const QString& labelerDid) const
{
    return QString("%1/labels/%2").arg(did, labelerDid);
}

QString UserSettings::fixedLabelerKey(const QString& did, const QString& labelerDid) const
{
    return QString("%1/fixedLabeler/%2").arg(did, labelerDid);
}

QString UserSettings::labelPolicyKey(const QString& did, QString listUri, const QString& labelerDid,
                     const QString& labelId) const
{
    const QString labeler = labelerDid.isEmpty() ? "global" : labelerDid;
    return QString("%1/labelpolicy/%2/%3/%4").arg(did, uriToKey(listUri), labeler, labelId);
}

void UserSettings::reset()
{
    mSyncFeeds.reset();
    mSyncSearchFeeds.reset();
    mBlocksWithExpiry = nullptr;
    mMutesWithExpiry = nullptr;

    mHideRepliesInThreadFromUnfollowed.reset();
    mShowSelfReposts.reset();
    mShowFollowedReposts.reset();
    mShowUnknownContentLanguage.reset();
    mContentLanguages.reset();
    mShowQuotesWithBlockedPost.reset();
    mAssembleThreads.reset();

    setActiveUserDid({});
}

template<typename T>
static QJsonObject valueToJson(const QString& type, const T& value)
{
    QJsonObject json;
    json.insert("$type", type);
    json.insert("value", value);
    return json;
}

QJsonObject UserSettings::toJson() const
{
    QJsonObject json;
    const QStringList keys = mSettings.allKeys();

    for (const QString& key : keys)
    {
        qDebug() << "Key:" << key;

        if (key.endsWith("/password") ||
            key.endsWith("/rememberPassword") ||
            key.endsWith("/access") ||
            key.endsWith("/refresh") ||
            key.endsWith("/oauthDpopKeyAlias") ||
            key.endsWith("/pdsDpopNonce") ||
            key.endsWith("/authDpopNonce") ||
            key == "activeUser")
        {
            continue;
        }

        const QVariant value = mSettings.value(key);

        if (value.isNull() || !value.isValid())
            json[key] = valueToJson(VALUE_TYPE_NULL, QString(""));
        else if (value.userType() == QMetaType::QDate)
        {
            const QDate date = value.toDate();

            if (date.isValid())
                json[key] = valueToJson(VALUE_TYPE_DATE, date.toString(Qt::ISODate));
            else
                json[key] = valueToJson(VALUE_TYPE_NULL, QString(""));
        }
        else if (value.userType() == QMetaType::QDateTime)
        {
            const QDateTime dateTime = value.toDateTime();

            if (dateTime.isValid())
                json[key] = valueToJson(VALUE_TYPE_DATE_TIME, dateTime.toUTC().toString(Qt::ISODateWithMs));
            else
                json[key] = valueToJson(VALUE_TYPE_NULL, QString(""));
        }
        else if (value.userType() == QMetaType::Bool)
            json[key] = valueToJson(VALUE_TYPE_BOOL, value.toBool());
        else if (value.userType() == QMetaType::Int)
            json[key] = valueToJson(VALUE_TYPE_INT, value.toInt());
        else if (value.userType() == QMetaType::Double)
            json[key] = valueToJson(VALUE_TYPE_DOUBLE, value.toDouble());
        else if (value.userType() == QMetaType::QString)
            json[key] = valueToJson(VALUE_TYPE_STRING, value.toString());
        else if (value.canConvert<QStringList>())
            json[key] = valueToJson(VALUE_TYPE_STRING_LIST, QJsonArray::fromStringList(value.toStringList()));
        else if (value.canConvert<QJsonDocument>())
            json[key] = valueToJson(VALUE_TYPE_JSON_DOCUMENT, value.toJsonDocument().array());
        else if (value.canConvert<QJsonArray>())
            json[key] = valueToJson(VALUE_TYPE_JSON_ARRAY, value.toJsonArray());
        else if (value.canConvert<QJsonObject>())
            json[key] = valueToJson(VALUE_TYPE_JSON_OBJECT, value.toJsonObject());
        else
            qWarning() << "Cannot convert key:" << key << "value:" << value << "type:" << value.userType();
    }

    return json;
}

void UserSettings::fromJson(const QJsonObject& json)
{
    const ATProto::XJsonObject xjson(json);
    const QStringList keys = json.keys();

    for (const QString& key : keys)
    {
        qDebug() << "Key:" << key;
        const QJsonObject value = xjson.getRequiredJsonObject(key);
        const ATProto::XJsonObject xjsonValue(value);
        const QString type = xjsonValue.getRequiredString("$type");

        if (type == VALUE_TYPE_NULL)
            mSettings.remove(key);
        else if (type == VALUE_TYPE_DATE_TIME)
            mSettings.setValue(key, xjsonValue.getRequiredDateTime("value"));
        else if (type == VALUE_TYPE_DATE)
            mSettings.setValue(key, xjsonValue.getRequiredDate("value"));
        else if (type == VALUE_TYPE_BOOL)
            mSettings.setValue(key, xjsonValue.getRequiredBool("value"));
        else if (type == VALUE_TYPE_INT)
            mSettings.setValue(key, xjsonValue.getRequiredInt("value"));
        else if (type == VALUE_TYPE_DOUBLE)
            mSettings.setValue(key, xjsonValue.getRequiredDouble("value"));
        else if (type == VALUE_TYPE_STRING)
            mSettings.setValue(key, xjsonValue.getRequiredString("value"));
        else if (type == VALUE_TYPE_STRING_LIST)
        {
            const auto strings = xjsonValue.getRequiredStringVector("value");
            const QStringList stringList(strings.begin(), strings.end());
            mSettings.setValue(key, stringList);
        }
        else if (type == VALUE_TYPE_JSON_DOCUMENT)
        {
            const auto array = xjsonValue.getRequiredArray("value");
            const QJsonDocument jsonDoc(array);
            mSettings.setValue(key, jsonDoc);
        }
        else if (type == VALUE_TYPE_JSON_ARRAY)
            mSettings.setValue(key, xjsonValue.getRequiredArray("value"));
        else if (type == VALUE_TYPE_JSON_OBJECT)
            mSettings.setValue(key, xjsonValue.getRequiredJsonObject("value"));
        else
            qWarning() << "Unknown type:" << type << "key:" << key << "value:" << json[key];
    }
}

QString UserSettings::save(const QUrl& fileUri) const
{
    auto file = FileUtils::openFile(fileUri, FileUtils::FileMode::WRITE_ONLY);

    if (!file)
    {
        qWarning() << "Cannot create file:" << fileUri;
        return tr("Cannot create settings file");
    }

    const auto json = QJsonDocument(toJson());
    const QByteArray data = json.toJson(QJsonDocument::Compact);

    if (file->write(data) == -1)
    {
        qWarning() << "Failed to write:" << fileUri;
        return tr("Failed to save settings");
    }

    file->close();
    qDebug() << "Saved settings to:" << fileUri;
    return {};
}

QString UserSettings::load(const QUrl& fileUri)
{
    auto file = FileUtils::openFile(fileUri, FileUtils::FileMode::READ_ONLY);

    if (!file)
    {
        qWarning() << "Cannot open file:" << fileUri;
        return tr("Cannot open settings file");
    }

    const QByteArray data = file->readAll();
    QJsonDocument jsonDoc = QJsonDocument::fromJson(data);

    if (jsonDoc.isNull())
    {
        qWarning() << "Not valid JSON:" << fileUri;
        return tr("Cannot read settings file");
    }

    QJsonObject json = jsonDoc.object();

    if (json.isEmpty())
    {
        qWarning() << "JSON object is missing:" << fileUri;
        return tr("Not a valid settings file: JSON object missing");
    }

    try {
        fromJson(json);
    } catch (ATProto::InvalidJsonException& e) {
        qWarning() << "Invalid JSON:" << e.msg();
        return tr("Not a valid settings file: %1").arg(e.msg());
    }

    qDebug() << "Loaded settings from:" << fileUri;

    emit contentLanguageFilterChanged();
    emit backgroundColorChanged();
    emit textColorChanged();
    emit accentColorChanged();
    emit linkColorChanged();
    emit threadStyleChanged();
    emit threadColorChanged();
    emit fontScaleChanged();
    emit favoritesBarPositionChanged();
    emit giantEmojisChanged();
    emit songlinkEnabledChanged();
    emit wrapLabelsChanged();
    emit showFollowsStatusChanged();
    emit showFollowsActiveStatusChanged();
    emit showFeedbackButtonsChanged();
    emit sideBarTypeChanged();
    emit gifAutoPlayChanged();
    emit videoSoundChanged();
    emit videoAutoPlayChanged();
    emit videoAutoLoadChanged();
    emit videoLoopPlayChanged();
    emit videoQualityChanged();
    emit videoStreamingEnabledChanged();
    emit scriptRecognitionChanged();
    emit showTrendingTopicsChanged();
    emit showSuggestedFeedsChanged();
    emit showSuggestedUsersChanged();
    emit showSuggestedStarterPacksChanged();
    emit blocksWithExpiryChanged();
    emit mutesWithExpiryChanged();
    emit notificationsForAllAccountsChanged();
    emit globalFeedOrderChanged();

    return {};
}

void UserSettings::setActiveDisplayMode(QEnums::DisplayMode mode)
{
    sActiveDisplayMode = mode;
    emit threadColorChanged();
    emit backgroundColorChanged();
    emit textColorChanged();
    emit accentColorChanged();
    emit linkColorChanged();
}

void UserSettings::setDefaultBackgroundColor(const QString& color)
{
    qDebug() << "Default background color:" << color;
    sDefaultBackgroundColor = color;
}

QList<BasicProfile> UserSettings::getUserList() const
{
    const auto didList = getUserDidList();
    QList<BasicProfile> userList;

    for (const auto& did : didList)
    {
        BasicProfile profile(
            did,
            getHandle(did),
            getDisplayName(did),
            getAvatar(did));

        userList.append(profile);
    }

    return userList;
}

QList<BasicProfile> UserSettings::getUserListWithAddAccount() const
{
    auto userList = getUserList();
    const BasicProfile addAccount("", "", tr("Add other account"), "");
    userList.append(addAccount);
    return userList;
}

QStringList UserSettings::getUserDidList() const
{
    return mSettings.value("users").toStringList();
}

BasicProfile UserSettings::getUser(const QString& did) const
{
    BasicProfile profile(
        did,
        getHandle(did),
        getDisplayName(did),
        getAvatar(did));

    return profile;
}

void UserSettings::setActiveUserDid(const QString& did)
{
    mSettings.setValue("activeUser", did);
}

QString UserSettings::getActiveUserDid() const
{
    return mSettings.value("activeUser").toString();
}

void UserSettings::addUser(const QString& did, const QString& host)
{
    // Host may have been changed for an existing user.
    if (!host.isEmpty())
        mSettings.setValue(key(did, "host"), host);

    auto users = getUserDidList();

    if (users.contains(did))
    {
        qDebug() << "User already added:" << did;
        return;
    }

    users.append(did);
    users.sort();
    mSettings.setValue("users", users);
}

void UserSettings::removeUser(const QString& did)
{
    auto users = getUserDidList();
    users.removeOne(did);
    mSettings.setValue("users", users);
    clearCredentials(did);

    const auto activeUser = getActiveUserDid();

    if (did == activeUser)
        setActiveUserDid({});
}

QString UserSettings::getHost(const QString& did) const
{
    return mSettings.value(key(did, "host")).toString();
}

void UserSettings::setRememberPassword(const QString& did, bool enable)
{
    mSettings.setValue(key(did, "rememberPassword"), enable);

    if (!enable)
    {
        mSettings.remove(key(did, "password"));
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        deletePassword(did);
#endif
    }

    sync();
}

bool UserSettings::getRememberPassword(const QString& did) const
{
    return mSettings.value(key(did, "rememberPassword"), false).toBool();
}

void UserSettings::savePassword(const QString& did, const QString& password)
{
    if (!getRememberPassword(did))
    {
        qWarning() << "Password saving is not enabled";
        return;
    }

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    mSettings.remove(key(did, "password"));
    auto* job = new QKeychain::WritePasswordJob(KEYCHAIN_SERVICE, this);
    job->setKey(did);
    job->setTextData(password);
    connect(job, &QKeychain::Job::finished, this, [this, did](QKeychain::Job* finishedJob) {
        if (finishedJob->error() != QKeychain::NoError)
        {
            const QString error = tr("Could not save password to the system keyring: %1")
                .arg(finishedJob->errorString());
            qWarning() << error;
            emit passwordStorageError(did, error);
        }
        else if (!getRememberPassword(did))
        {
            deletePassword(did);
        }
    });
    job->start();
#else
    const QByteArray encryptedPassword = mEncryption.encrypt(password, KEY_ALIAS_PASSWORD);
    mSettings.setValue(key(did, "password"), encryptedPassword);
#endif
}

void UserSettings::getPasswordAsync(const QString& did, PasswordCallback callback)
{
    if (!getRememberPassword(did))
    {
        qWarning() << "Password saving is not enabled";
        callback({}, tr("Password saving is not enabled"));
        return;
    }

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    readPassword(did, std::move(callback));
#else
    const QByteArray encryptedPassword = mSettings.value(key(did, "password")).toByteArray();

    if (encryptedPassword.isEmpty())
    {
        callback({}, tr("No saved password is available"));
        return;
    }

    callback(mEncryption.decrypt(encryptedPassword, KEY_ALIAS_PASSWORD), {});
#endif
}

void UserSettings::requestPassword(const QString& did)
{
    getPasswordAsync(did, [this, did](const QString& password, const QString& error) {
        emit passwordRetrieved(did, password, error);
    });
}

void UserSettings::deletePassword(const QString& did)
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    auto* job = new QKeychain::DeletePasswordJob(KEYCHAIN_SERVICE, this);
    job->setKey(did);
    connect(job, &QKeychain::Job::finished, this, [this, did](QKeychain::Job* finishedJob) {
        if (finishedJob->error() != QKeychain::NoError &&
            finishedJob->error() != QKeychain::EntryNotFound)
        {
            const QString error = tr("Could not remove password from the system keyring: %1")
                .arg(finishedJob->errorString());
            qWarning() << error;
            emit passwordStorageError(did, error);
        }
    });
    job->start();
#else
    Q_UNUSED(did);
#endif
}

void UserSettings::readPassword(const QString& did, PasswordCallback callback)
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    mSettings.remove(key(did, "password"));
    auto* job = new QKeychain::ReadPasswordJob(KEYCHAIN_SERVICE, this);
    job->setKey(did);
    connect(job, &QKeychain::Job::finished, this,
            [this, did, callback=std::move(callback)](QKeychain::Job* finishedJob) {
        if (!getRememberPassword(did))
        {
            callback({}, tr("Password saving is not enabled"));
            return;
        }

        if (finishedJob->error() == QKeychain::NoError)
        {
            callback(static_cast<QKeychain::ReadPasswordJob*>(finishedJob)->textData(), {});
        }
        else
        {
            const QString error = finishedJob->error() == QKeychain::EntryNotFound
                ? tr("No saved password is available")
                : tr("Could not read password from the system keyring: %1")
                    .arg(finishedJob->errorString());
            if (finishedJob->error() != QKeychain::EntryNotFound)
                qWarning() << error;
            callback({}, error);
        }
    });
    job->start();
#else
    Q_UNUSED(did);
    callback({}, tr("Password keyring is unavailable"));
#endif
}

void UserSettings::setOAuthEnabled(const QString& did, bool enable)
{
    mSettings.setValue(key(did, "oauthEnabled"), enable);

    if (enable)
    {
        setRememberPassword(did, false);
    }
    else
    {
#if defined(Q_OS_ANDROID)
        removeOAuthDpopKeyAlias(did);
#else
        const QString path = OAuthController::getKeyStorageFilename(did);
        ATProto::JsonWebKey::deleteKey(path);
#endif
    }
}

bool UserSettings::getOAuthEnabled(const QString& did) const
{
    return mSettings.value(key(did, "oauthEnabled"), false).toBool();
}

void UserSettings::setOAuthDpopKeyAlias(const QString& did, const QString& alias)
{
    mSettings.setValue(key(did, "oauthDpopKeyAlias"), alias);
}

QString UserSettings::getOAuthDpopKeyAlias(const QString& did) const
{
    return mSettings.value(key(did, "oauthDpopKeyAlias")).toString();
}

void UserSettings::removeOAuthDpopKeyAlias(const QString& did)
{
    const QString alias = getOAuthDpopKeyAlias(did);

    if (!alias.isEmpty())
    {
        ATProto::JsonWebKey::deleteKey(alias);
        mSettings.remove(key(did, "oauthDpopKeyAlias"));
    }
}

void UserSettings::setPdsDpopNonce(const QString& did, const QString& nonce)
{
    qDebug() << "nonce:" << nonce;
    mSettings.setValue(key(did, "pdsDpopNonce"), nonce);
}

QString UserSettings::getPdsDpopNonce(const QString& did) const
{
    return mSettings.value(key(did, "pdsDpopNonce")).toString();
}

void UserSettings::setAuthDpopNonce(const QString& did, const QString& nonce)
{
    mSettings.setValue(key(did, "authDpopNonce"), nonce);
}

QString UserSettings::getAuthDpopNonce(const QString& did) const
{
    return mSettings.value(key(did, "authDpopNonce")).toString();
}

QString UserSettings::getHandle(const QString& did) const
{
    return mSettings.value(key(did, "handle")).toString();
}

void UserSettings::saveDisplayName(const QString& did, const QString& displayName)
{
    mSettings.setValue(key(did, "displayName"), displayName);
}

QString UserSettings::getDisplayName(const QString& did) const
{
    return mSettings.value(key(did, "displayName")).toString();
}

void UserSettings::saveAvatar(const QString& did, const QString& avatar)
{
    mSettings.setValue(key(did, "avatar"), avatar);
}

QString UserSettings::getAvatar(const QString& did) const
{
    return mSettings.value(key(did, "avatar")).toString();
}

void UserSettings::setServiceAppView(const QString& did, const QString& service)
{
    if (service != getServiceAppView(did))
    {
        if (service == ATProto::Client::SERVICE_APP_VIEW)
            mSettings.remove(key(did, "serviceAppView"));
        else
            mSettings.setValue(key(did, "serviceAppView"), service);

        emit serviceAppViewChanged(did);
    }
}

QString UserSettings::getServiceAppView(const QString& did) const
{
    return mSettings.value(key(did, "serviceAppView"), ATProto::Client::SERVICE_APP_VIEW).toString();
}

QString UserSettings::getDefaultServiceAppView() const
{
    return ATProto::Client::SERVICE_APP_VIEW;
}

QList<ATProto::ServiceInfo> UserSettings::getServiceAppViewList() const
{
    QList<ATProto::ServiceInfo> appViewList{ATProto::Client::SERIVCE_APP_VIEW_LIST.begin(), ATProto::Client::SERIVCE_APP_VIEW_LIST.end()};
    appViewList.push_back(ATProto::ServiceInfo{ "Other", "other" });
    return appViewList;
}

void UserSettings::setServiceChat(const QString& did, const QString& service)
{
    if (service != getServiceChat(did))
    {
        if (service == ATProto::Client::SERVICE_CHAT)
            mSettings.remove(key(did, "serviceChat"));
        else
            mSettings.setValue(key(did, "serviceChat"), service);

        emit serviceChatChanged(did);
    }
}

QString UserSettings::getServiceChat(const QString& did) const
{
    return mSettings.value(key(did, "serviceChat"), ATProto::Client::SERVICE_CHAT).toString();
}

QString UserSettings::getDefaultServiceChat() const
{
    return ATProto::Client::SERVICE_CHAT;
}

void UserSettings::setServiceVideoHost(const QString& did, const QString& host)
{
    if (host != getServiceVideoHost(did))
    {
        if (host == ATProto::Client::SERVICE_VIDEO_HOST)
            mSettings.remove(key(did, "serviceVideoHost"));
        else
            mSettings.setValue(key(did, "serviceVideoHost"), host);

        emit serviceVideoHostChanged(did);
    }
}

QString UserSettings::getServiceVideoHost(const QString& did) const
{
    return mSettings.value(key(did, "serviceVideoHost"), ATProto::Client::SERVICE_VIDEO_HOST).toString();
}

QString UserSettings::getDefaultServiceVideoHost() const
{
    return ATProto::Client::SERVICE_VIDEO_HOST;
}

void UserSettings::setServiceVideoDid(const QString& did, const QString& serviceDid)
{
    if (serviceDid != getServiceVideoDid(did))
    {
        if (serviceDid == ATProto::Client::SERVICE_VIDEO_DID)
            mSettings.remove(key(did, "serviceVideoDid"));
        else
            mSettings.setValue(key(did, "serviceVideoDid"), serviceDid);

        emit serviceVideoDidChanged(did);
    }
}

QString UserSettings::getServiceVideoDid(const QString& did) const
{
    return mSettings.value(key(did, "serviceVideoDid"), ATProto::Client::SERVICE_VIDEO_DID).toString();
}

QString UserSettings::getDefaultServiceVideoDid() const
{
    return ATProto::Client::SERVICE_VIDEO_DID;
}

void UserSettings::setServiceModeration(const QString& did, const QString& service)
{
    if (service != getServiceModeration(did))
    {
        if (service == ATProto::Client::SERVICE_MODERATION)
            mSettings.remove(key(did, "serviceModeration"));
        else
            mSettings.setValue(key(did, "serviceModeration"), service);

        emit serviceModerationChanged(did);
    }
}

QString UserSettings::getServiceModeration(const QString& did) const
{
    return mSettings.value(key(did, "serviceModeration"), ATProto::Client::SERVICE_MODERATION).toString();
}

QString UserSettings::getDefaultServiceModeration() const
{
    return ATProto::Client::SERVICE_MODERATION;
}

UserSettings::Tokens UserSettings::getTokens(const QString& did) const
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    // Loading may migrate tokens, which modifies the settings.
    return const_cast<UserSettings*>(this)->loadTokens(did);
#else
    return { mSettings.value(key(did, "access")).toString(),
             mSettings.value(key(did, "refresh")).toString() };
#endif
}

void UserSettings::setTokens(const QString& did, const QString& access, const QString& refresh)
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    mTokenCache[did] = { access, refresh };

    if (mKeyringTokensUnavailable)
    {
        moveTokensToSettings(did);
        return;
    }

    if (mTokenWritesInFlight.contains(did))
        mTokenWritesDirty.insert(did);
    else
        writeTokensToKeyring(did);
#else
    mSettings.setValue(key(did, "access"), access);
    mSettings.setValue(key(did, "refresh"), refresh);
#endif
}

void UserSettings::removeTokens(const QString& did)
{
    mSettings.remove(key(did, "access"));
    mSettings.remove(key(did, "refresh"));

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    mTokenCache[did] = {};
    mTokenWritesDirty.erase(did);

    auto* job = new QKeychain::DeletePasswordJob(KEYCHAIN_SERVICE, this);
    job->setKey(tokensKeychainKey(did));
    connect(job, &QKeychain::Job::finished, this, [did](QKeychain::Job* finishedJob) {
        if (finishedJob->error() != QKeychain::NoError &&
            finishedJob->error() != QKeychain::EntryNotFound)
        {
            qWarning() << "Could not remove tokens from the system keyring:" << did
                       << finishedJob->errorString();
        }
    });
    job->start();
#endif
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
UserSettings::Tokens UserSettings::loadTokens(const QString& did)
{
    if (const auto it = mTokenCache.find(did); it != mTokenCache.end())
        return it->second;

    const Tokens settingsTokens{ mSettings.value(key(did, "access")).toString(),
                                 mSettings.value(key(did, "refresh")).toString() };

    if (mKeyringTokensUnavailable)
    {
        mTokenCache[did] = settingsTokens;
        return settingsTokens;
    }

    // Tokens are needed synchronously. Wait for the keyring at most once per account.
    // The job must live on the heap: the keychain job executor still uses it after
    // the finished signal and the job deletes itself afterwards.
    auto* job = new QKeychain::ReadPasswordJob(KEYCHAIN_SERVICE);
    job->setKey(tokensKeychainKey(did));
    QEventLoop loop;
    QKeychain::Error error = QKeychain::NoError;
    QString errorString;
    QString text;
    connect(job, &QKeychain::Job::finished, &loop, [&](QKeychain::Job* finishedJob) {
        error = finishedJob->error();
        errorString = finishedJob->errorString();
        text = static_cast<QKeychain::ReadPasswordJob*>(finishedJob)->textData();
        loop.quit();
    });
    job->start();
    loop.exec();

    if (error == QKeychain::NoError)
    {
        const auto json = QJsonDocument::fromJson(text.toUtf8()).object();
        Tokens tokens{ json["access"].toString(), json["refresh"].toString() };
        mTokenCache[did] = tokens;
        mSettings.remove(key(did, "access"));
        mSettings.remove(key(did, "refresh"));
        return tokens;
    }

    if (error != QKeychain::EntryNotFound)
    {
        qWarning() << "System keyring unavailable for tokens, using settings file:" << errorString;
        mKeyringTokensUnavailable = true;
        mTokenCache[did] = settingsTokens;
        return settingsTokens;
    }

    mTokenCache[did] = settingsTokens;

    // Migrate tokens from the settings file to the keyring
    if (!settingsTokens.mAccess.isEmpty() || !settingsTokens.mRefresh.isEmpty())
        writeTokensToKeyring(did);

    return settingsTokens;
}

void UserSettings::writeTokensToKeyring(const QString& did)
{
    const Tokens& tokens = mTokenCache[did];
    QJsonObject json;
    json["access"] = tokens.mAccess;
    json["refresh"] = tokens.mRefresh;

    mTokenWritesInFlight.insert(did);
    auto* job = new QKeychain::WritePasswordJob(KEYCHAIN_SERVICE, this);
    job->setKey(tokensKeychainKey(did));
    job->setTextData(QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact)));
    connect(job, &QKeychain::Job::finished, this, [this, did](QKeychain::Job* finishedJob) {
        mTokenWritesInFlight.erase(did);

        if (finishedJob->error() != QKeychain::NoError)
        {
            // Do not lose the session. Keep tokens in the settings file.
            qWarning() << "Could not save tokens to the system keyring:" << finishedJob->errorString();
            mKeyringTokensUnavailable = true;
            moveTokensToSettings(did);
        }
        else if (mTokenWritesDirty.erase(did))
        {
            writeTokensToKeyring(did);
            return;
        }
        else
        {
            const Tokens& tokens = mTokenCache[did];

            // Tokens were cleared while writing
            if (tokens.mAccess.isEmpty() && tokens.mRefresh.isEmpty())
                removeTokens(did);

            mSettings.remove(key(did, "access"));
            mSettings.remove(key(did, "refresh"));
            sync();
        }

        if (mTokenWritesInFlight.empty() && mFlushLoop)
            mFlushLoop->quit();
    });
    job->start();
}

void UserSettings::moveTokensToSettings(const QString& did)
{
    const Tokens& tokens = mTokenCache[did];
    mSettings.setValue(key(did, "access"), tokens.mAccess);
    mSettings.setValue(key(did, "refresh"), tokens.mRefresh);
}

void UserSettings::flushTokenWrites()
{
    if (mTokenWritesInFlight.empty())
        return;

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(5s);
    mFlushLoop = &loop;
    loop.exec();
    mFlushLoop = nullptr;
}
#endif

UserSettings::~UserSettings()
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    flushTokenWrites();
#endif
}

void UserSettings::saveSession(const ATProto::ComATProtoServer::Session& session)
{
    qDebug() << "Save session:" << session.mHandle;
    mSettings.setValue(key(session.mDid, "handle"), session.mHandle);
    setTokens(session.mDid, session.mAccessJwt, session.mRefreshJwt);
    mSettings.setValue(key(session.mDid, "2FA"), session.mEmailAuthFactor);
    qDebug() << "Session saved:" << session.mHandle << "access:" << session.mAccessJwt << "refresh:" << session.mRefreshJwt;
}

ATProto::ComATProtoServer::Session UserSettings::getSession(const QString& did) const
{
    ATProto::ComATProtoServer::Session session;
    session.mDid = did;
    session.mHandle = mSettings.value(key(did, "handle")).toString();
    const Tokens tokens = getTokens(did);
    session.mAccessJwt = tokens.mAccess;
    session.mRefreshJwt = tokens.mRefresh;
    session.mEmailAuthFactor = mSettings.value(key(did, "2FA"), false).toBool();
    return session;
}

std::optional<ATProto::ComATProtoServer::Session> UserSettings::getSavedSession(const QString& did) const
{
    if (did.isEmpty())
    {
        qWarning() << "Empty DID";
        return {};
    }

    const auto session = getSession(did);

    // The access token may have been invalidated before.
    if (session.mRefreshJwt.isEmpty())
    {
        qDebug() << "No JWT:" << did;
        return {};
    }

    return session;
}

void UserSettings::saveTokens(const QString& did, const QString& accessJwt, const QString& refreshJwt)
{
    qDebug() << "Set tokens:" << did << "access:" << accessJwt << "refresh:" << refreshJwt;
    setTokens(did, accessJwt, refreshJwt);
    sync();
}

void UserSettings::clearTokens(const QString& did)
{
    qDebug() << "Clear tokens:" << did;
    removeTokens(did);
    mSettings.remove(key(did, "pdsDpopNonce"));
    mSettings.remove(key(did, "authDpopNonce"));
    sync();
}

void UserSettings::clearCredentials(const QString& did)
{
    qDebug() << "Clear credentials:" << did;
    setRememberPassword(did, false);
    mSettings.remove(key(did, "password"));
    clearTokens(did);

#ifdef Q_OS_ANDROID
    removeOAuthDpopKeyAlias(did);
#else
    ATProto::JsonWebKey::deleteKey(OAuthController::getKeyStorageFilename(did));
#endif
}

void UserSettings::saveSyncTimestamp(const QString& did, QDateTime timestamp)
{
    mSettings.setValue(key(did, "syncTimestamp"), timestamp);
}

QDateTime UserSettings::getSyncTimestamp(const QString& did) const
{
    return mSettings.value(key(did, "syncTimestamp")).toDateTime();
}

void UserSettings::saveSyncCid(const QString& did, const QString& cid)
{
    mSettings.setValue(key(did, "syncCid"), cid);
}

QString UserSettings::getSyncCid(const QString& did) const
{
    return mSettings.value(key(did, "syncCid")).toString();
}

void UserSettings::saveSyncOffsetY(const QString& did, int offsetY)
{
    mSettings.setValue(key(did, "syncOffsetY"), offsetY);
}

int UserSettings::getSyncOffsetY(const QString& did) const
{
    return mSettings.value(key(did, "syncOffsetY"), 0).toInt();
}

void UserSettings::setMaxRewindPages(int maxPages)
{
    mSettings.setValue("maxRewindPages", maxPages);
}

int UserSettings::getMaxRewindPages() const
{
    return mSettings.value("maxRewindPages", 20).toInt();
}

void UserSettings::setTimelineViews(const QString& did, const QJsonObject postFilters)
{
    mSettings.setValue(key(did, "timelineViews"), postFilters);
}

QJsonObject UserSettings::getTimelineViews(const QString& did) const
{
    return mSettings.value(key(did, "timelineViews")).toJsonObject();
}

void UserSettings::saveFeedSyncTimestamp(const QString& did, const QString& feedUri, QDateTime timestamp)
{
    mSettings.setValue(uriKey(did, "syncFeedTimestamp", feedUri), timestamp);
}

QDateTime UserSettings::getFeedSyncTimestamp(const QString& did, const QString& feedUri) const
{
    return mSettings.value(uriKey(did, "syncFeedTimestamp", feedUri)).toDateTime();
}

void UserSettings::saveSearchFeedSyncTimestamp(const QString& did, const QString& searchKey, QDateTime timestamp)
{
    mSettings.setValue(uriKey(did, "syncSearchFeedTimestamp", searchKey), timestamp);
}

QDateTime UserSettings::getSearchFeedSyncTimestamp(const QString& did, const QString& searchKey) const
{
    return mSettings.value(uriKey(did, "syncSearchFeedTimestamp", searchKey)).toDateTime();
}

void UserSettings::saveFeedSyncCid(const QString& did, const QString& feedUri, const QString& cid)
{
    mSettings.setValue(uriKey(did, "syncFeedCid", feedUri), cid);
}

QString UserSettings::getFeedSyncCid(const QString& did, const QString& feedUri) const
{
    return mSettings.value(uriKey(did, "syncFeedCid", feedUri)).toString();
}

void UserSettings::saveSearchFeedSyncCid(const QString& did, const QString& searchKey, const QString& cid)
{
    mSettings.setValue(uriKey(did, "syncSearchFeedCid", searchKey), cid);
}

QString UserSettings::getSearchFeedSyncCid(const QString& did, const QString& searchKey) const
{
    return mSettings.value(uriKey(did, "syncSearchFeedCid", searchKey)).toString();
}

void UserSettings::saveFeedSyncOffsetY(const QString& did, const QString& feedUri, int offsetY)
{
    mSettings.setValue(uriKey(did, "syncFeedOffsetY", feedUri), offsetY);
}

int UserSettings::getFeedSyncOffsetY(const QString& did, const QString& feedUri) const
{
    return mSettings.value(uriKey(did, "syncFeedOffsetY", feedUri), 0).toInt();
}

void UserSettings::saveSearchFeedSyncOffsetY(const QString& did, const QString& searchKey, int offsetY)
{
    mSettings.setValue(uriKey(did, "syncSearchFeedOffsetY", searchKey), offsetY);
}

int UserSettings::getSearchFeedSyncOffsetY(const QString& did, const QString& searchKey) const
{
    return mSettings.value(uriKey(did, "syncSearchFeedOffsetY", searchKey), 0).toInt();
}

void UserSettings::addSyncFeed(const QString& did, const QString& feedUri)
{
    if (mustSyncFeed(did, feedUri))
        return;

    mSyncFeeds->insert(feedUri);
    const QStringList uris(mSyncFeeds->begin(), mSyncFeeds->end());
    mSettings.setValue(key(did, "syncFeeds"), uris);
    emit syncFeedChanged(did, feedUri);
}

void UserSettings::removeSyncFeed(const QString& did, const QString& feedUri)
{
    if (!mustSyncFeed(did, feedUri))
        return;

    mSyncFeeds->erase(feedUri);
    const QStringList uris(mSyncFeeds->begin(), mSyncFeeds->end());
    mSettings.setValue(key(did, "syncFeeds"), uris);

    mSettings.remove(uriKey(did, "syncFeedTimestamp", feedUri));
    mSettings.remove(uriKey(did, "syncFeedCid", feedUri));
    mSettings.remove(uriKey(did, "syncFeedOffsetY", feedUri));
    emit syncFeedChanged(did, feedUri);
}

const std::unordered_set<QString>& UserSettings::getSyncFeeds(const QString& did) const
{
    if (mSyncFeeds)
        return *mSyncFeeds;

    QStringList feeds = mSettings.value(key(did, "syncFeeds")).toStringList();
    const_cast<UserSettings*>(this)->mSyncFeeds = std::unordered_set<QString>(feeds.begin(), feeds.end());
    return *mSyncFeeds;
}

bool UserSettings::mustSyncFeed(const QString& did, const QString& feedUri) const
{
    const auto& feedUris = getSyncFeeds(did);
    return feedUris.contains(feedUri);
}

void UserSettings::addSyncSearchFeed(const QString& did, const QString& searchKey)
{
    if (mustSyncSearchFeed(did, searchKey))
        return;

    mSyncSearchFeeds->insert(searchKey);
    const QStringList queries(mSyncSearchFeeds->begin(), mSyncSearchFeeds->end());
    mSettings.setValue(key(did, "syncSearchFeeds"), queries);
    emit syncSearchFeedChanged(did, searchKey);
}

void UserSettings::removeSyncSearchFeed(const QString& did, const QString& searchKey)
{
    if (!mustSyncSearchFeed(did, searchKey))
        return;

    mSyncSearchFeeds->erase(searchKey);
    const QStringList queries(mSyncSearchFeeds->begin(), mSyncSearchFeeds->end());
    mSettings.setValue(key(did, "syncSearchFeeds"), queries);

    mSettings.remove(uriKey(did, "syncSearchFeedTimestamp", searchKey));
    mSettings.remove(uriKey(did, "syncSearchFeedCid", searchKey));
    mSettings.remove(uriKey(did, "syncSearchFeedOffsetY", searchKey));
    emit syncSearchFeedChanged(did, searchKey);
}

const std::unordered_set<QString>& UserSettings::getSyncSearchFeeds(const QString& did) const
{
    if (mSyncSearchFeeds)
        return *mSyncSearchFeeds;

    QStringList feeds = mSettings.value(key(did, "syncSearchFeeds")).toStringList();
    const_cast<UserSettings*>(this)->mSyncSearchFeeds = std::unordered_set<QString>(feeds.begin(), feeds.end());
    return *mSyncSearchFeeds;
}

bool UserSettings::mustSyncSearchFeed(const QString& did, const QString& searchKey) const
{
    const auto& queries = getSyncSearchFeeds(did);
    return queries.contains(searchKey);
}

void UserSettings::setFeedReverse(const QString& did, const QString& feedUri, bool reverse)
{
    if (reverse)
        mSettings.setValue(uriKey(did, "feedReverse", feedUri), reverse);
    else
        mSettings.remove(uriKey(did, "feedReverse", feedUri));
}

bool UserSettings::getFeedReverse(const QString& did, const QString& feedUri) const
{
    const auto order = getGlobalFeedOrder();

    if (order == QEnums::FEED_ORDER_PER_FEED)
        return mSettings.value(uriKey(did, "feedReverse", feedUri), false).toBool();

    return order == QEnums::FEED_ORDER_OLD_TO_NEW;
}

QStringList UserSettings::getFeedReverseUris(const QString& did) const
{
    return getFeedViewUris(did, "feedReverse");
}

void UserSettings::setSearchFeedReverse(const QString& did, const QString& searchKey, bool reverse)
{
    qDebug() << "Set search feed reverse:" << reverse << searchKey;

    if (reverse)
        mSettings.setValue(key(did, "searchFeedReverse", searchKey), reverse);
    else
        mSettings.remove(key(did, "searchFeedReverse", searchKey));
}

bool UserSettings::getSearchFeedReverse(const QString& did, const QString& searchKey) const
{
    const auto order = getGlobalFeedOrder();

    if (order == QEnums::FEED_ORDER_PER_FEED)
        return mSettings.value(key(did, "searchFeedReverse", searchKey), false).toBool();

    return order == QEnums::FEED_ORDER_OLD_TO_NEW;
}

QStringList UserSettings::getSearchFeedReverseKeys(const QString& did) const
{
    return getSearchFeedViewSearchKeys(did, "searchFeedReverse");
}

void UserSettings::setGlobalFeedOrder(QEnums::FeedOrder feedOrder)
{
    if (getGlobalFeedOrder() == feedOrder)
        return;

    if (feedOrder != QEnums::FEED_ORDER_PER_FEED)
        mSettings.setValue("globalFeedOrder", (int)feedOrder);
    else
        mSettings.remove("globalFeedOrder");

    emit globalFeedOrderChanged();
}

QEnums::FeedOrder UserSettings::getGlobalFeedOrder() const
{
    const int order = mSettings.value("globalFeedOrder", (int)QEnums::FEED_ORDER_PER_FEED).toInt();

    if (order < 0 || order > QEnums::FEED_ORDER_LAST)
        return QEnums::FEED_ORDER_PER_FEED;

    return QEnums::FeedOrder(order);
}

void UserSettings::setFeedViewMode(const QString& did, const QString& feedUri, QEnums::ContentMode mode)
{
    if (mode != QEnums::CONTENT_MODE_UNSPECIFIED)
        mSettings.setValue(uriKey(did, "feedViewMode", feedUri), (int)mode);
    else
        mSettings.remove(uriKey(did, "feedViewMode", feedUri));
}

static QEnums::ContentMode intToContentMode(int mode)
{
    if (mode < QEnums::CONTENT_MODE_UNSPECIFIED || mode > QEnums::CONTENT_MODE_LAST)
        return QEnums::CONTENT_MODE_UNSPECIFIED;

    if (mode >= QEnums::CONTENT_MODE_UNKNOWN && mode < QEnums::CONTENT_MODE_MEDIA)
        return QEnums::CONTENT_MODE_UNSPECIFIED;

    return QEnums::ContentMode(mode);
}

QEnums::ContentMode UserSettings::getFeedViewMode(const QString& did, const QString& feedUri) const
{
    const int mode = mSettings.value(uriKey(did, "feedViewMode", feedUri), (int)QEnums::CONTENT_MODE_UNSPECIFIED).toInt();
    return intToContentMode(mode);
}

QStringList UserSettings::getFeedViewUris(const QString& did, const QString& feedKey) const
{
    const_cast<QSettings&>(mSettings).beginGroup(key(did, feedKey));
    QStringList uris = mSettings.allKeys();
    const_cast<QSettings&>(mSettings).endGroup();

    for (auto& uri : uris)
        keyToUri(uri);

    return uris;
}

QStringList UserSettings::getFeedViewModeUris(const QString& did) const
{
    return getFeedViewUris(did, "feedViewMode");
}

void UserSettings::setSearchFeedViewMode(const QString& did, const QString& searchKey, QEnums::ContentMode mode)
{
    if (!isValidKeyPart(searchKey))
        return;

    if (mode != QEnums::CONTENT_MODE_UNSPECIFIED)
        mSettings.setValue(key(did, "searchFeedViewMode", searchKey), (int)mode);
    else
        mSettings.remove(key(did, "searchFeedViewMode", searchKey));
}

QEnums::ContentMode UserSettings::getSearchFeedViewMode(const QString& did, const QString& searchKey) const
{
    if (!isValidKeyPart(searchKey))
        return QEnums::CONTENT_MODE_UNSPECIFIED;

    const int mode = mSettings.value(key(did, "searchFeedViewMode", searchKey), (int)QEnums::CONTENT_MODE_UNSPECIFIED).toInt();
    return intToContentMode(mode);
}

QStringList UserSettings::getSearchFeedViewSearchKeys(const QString& did, const QString& feedKey) const
{
    const_cast<QSettings&>(mSettings).beginGroup(key(did, feedKey));
    QStringList searchKeys = mSettings.allKeys();
    const_cast<QSettings&>(mSettings).endGroup();

    return searchKeys;
}

QStringList UserSettings::getSearchFeedViewModeSearchKeys(const QString& did) const
{
    return getSearchFeedViewSearchKeys(did, "searchFeedViewMode");
}

Q_INVOKABLE void UserSettings::setFeedHideReplies(const QString& did, const QString& feedUri, bool hide)
{
    if (getFeedHideReplies(did, feedUri) == hide)
        return;

    if (hide)
        mSettings.setValue(uriKey(did, "feedhideReplies", feedUri), hide);
    else
        mSettings.remove(uriKey(did, "feedhideReplies", feedUri));

    emit feedHideRepliesChanged(did, feedUri);
}

Q_INVOKABLE bool UserSettings::getFeedHideReplies(const QString& did, const QString& feedUri) const
{
        return mSettings.value(uriKey(did, "feedhideReplies", feedUri), false).toBool();
}

QStringList UserSettings::getFeedHideRepliesUris(const QString& did) const
{
    return getFeedViewUris(did, "feedhideReplies");
}

Q_INVOKABLE void UserSettings::setFeedHideFollowing(const QString& did, const QString& feedUri, bool hide)
{
    if (getFeedHideFollowing(did, feedUri) == hide)
        return;

    if (hide)
        mSettings.setValue(uriKey(did, "feedhideFollowing", feedUri), hide);
    else
        mSettings.remove(uriKey(did, "feedhideFollowing", feedUri));

    emit feedHideFollowingChanged(did, feedUri);
}

Q_INVOKABLE bool UserSettings::getFeedHideFollowing(const QString& did, const QString& feedUri) const
{
        return mSettings.value(uriKey(did, "feedhideFollowing", feedUri), false).toBool();
}

QStringList UserSettings::getFeedHideFollowingUris(const QString& did) const
{
    return getFeedViewUris(did, "feedhideFollowing");
}

void UserSettings::setUserOrderedPinnedFeeds(const QString& did, QStringList favoriteKeys)
{
    mSettings.setValue(key(did, "userOrderedPinnedFeeds"), favoriteKeys);
}

QStringList UserSettings::getUserOrderedPinnedFeed(const QString& did) const
{
    return mSettings.value(key(did, "userOrderedPinnedFeeds")).toStringList();
}

void UserSettings::updateLastSignInTimestamp(const QString& did)
{
    mSettings.setValue(key(did, "lastSignInTimestamp"), QDateTime::currentDateTime());
}

QDateTime UserSettings::getLastSignInTimestamp(const QString& did) const
{
    return mSettings.value(key(did, "lastSignInTimestamp")).toDateTime();
}

void UserSettings::setLastViewedFeed(const QString& did, const QString& uri)
{
    mSettings.setValue(key(did, "lastViewedFeed"), uri);
}

QString UserSettings::getLastViewedFeed(const QString& did) const
{
    return mSettings.value(key(did, "lastViewedFeed"), HOME_FEED).toString();
}

void UserSettings::setStartLastViewedFeed(const QString& did, bool startLastViewedFeed)
{
    mSettings.setValue(key(did, "startLastViewedFeed"), startLastViewedFeed);
}

bool UserSettings::getStartLastViewedFeed(const QString& did) const
{
    return mSettings.value(key(did, "startLastViewedFeed"), true).toBool();
}

void UserSettings::setHomeFeedUri(const QString& did, const QString& uri)
{
    if (uri == getHomeFeedUri(did))
        return;

    qDebug() << "Set home feed uri:" << uri << "did:" << did;
    mSettings.setValue(key(did, "homeFeedUri"), uri);
    emit homeFeedUriChanged(did);
}

QString UserSettings::getHomeFeedUri(const QString& did) const
{
    return mSettings.value(key(did, "homeFeedUri"), HOME_FEED).toString();
}

void UserSettings::setHideLists(const QString& did, const QStringList& listUris)
{
    mSettings.setValue(key(did, "hideLists"), listUris);
}

QStringList UserSettings::getHideLists(const QString& did) const
{
    return mSettings.value(key(did, "hideLists")).toStringList();
}

void UserSettings::setContentLabelPref(
    const QString& did, const QString& listUri, const QString& labelerDid,
    const QString& labelId, QEnums::ContentPrefVisibility pref)
{
    mSettings.setValue(labelPolicyKey(did, listUri, labelerDid, labelId), (int)pref);
}

QEnums::ContentPrefVisibility UserSettings::getContentLabelPref(
    const QString& did, const QString& listUri,
    const QString& labelerDid, const QString& labelId) const
{
    const int pref = mSettings.value(labelPolicyKey(did, listUri, labelerDid, labelId), int(QEnums::CONTENT_PREF_VISIBILITY_UNKNOWN)).toInt();

    if (pref < 0 || pref > QEnums::CONTENT_PREF_VISIBILITY_LAST)
        return QEnums::CONTENT_PREF_VISIBILITY_UNKNOWN;

    return QEnums::ContentPrefVisibility(pref);
}

void UserSettings::removeContentLabelPref(const QString& did, const QString& listUri,
                                          const QString& labelerDid, const QString& labelId)
{
    mSettings.remove(labelPolicyKey(did, listUri, labelerDid, labelId));
}

void UserSettings::removeContentLabelPrefList(const QString& did, QString listUri)
{
    qDebug() << "Remove content label prefs list:" << listUri << "did:" << did;
    mSettings.remove(key(did, "labelpolicy", uriToKey(listUri)));
}

std::vector<std::tuple<QString, QString, QString>> UserSettings::getContentLabelPrefKeys(const QString& did) const
{
    const_cast<QSettings&>(mSettings).beginGroup(key(did, "labelpolicy"));
    const QStringList keys = mSettings.allKeys();
    const_cast<QSettings&>(mSettings).endGroup();

    std::vector<std::tuple<QString, QString, QString>> result;
    result.reserve(keys.size());

    for (const auto& key : keys)
    {
        auto subKeys = key.split('/');

        Q_ASSERT(!subKeys.empty());
        if (subKeys.size() != 3)
        {
            qWarning() << "Invalid key:" << key;
            continue;
        }

        const auto& listUri = keyToUri(subKeys[0]);
        const auto labelerDid = subKeys[1] == "global" ? "" : subKeys[1];
        const auto& labelId = subKeys[2];

        result.push_back({listUri, labelerDid, labelId});
    }

    return result;
}

QStringList UserSettings::getContentLabelPrefListUris(const QString& did) const
{
    std::unordered_set<QString> uriSet;
    auto keys = getContentLabelPrefKeys(did);

    for (auto& [listUri, _, __] : keys)
        uriSet.insert(keyToUri(listUri));

    return QStringList{uriSet.begin(), uriSet.end()};
}

void UserSettings::setContentFilterStatsEnabled(bool enabled)
{
    if (getContentFilterStatsEnabled() == enabled)
        return;

    mSettings.setValue("contentFilterStatsEnabled", enabled);
    emit contentFilterStatsEnabledChanged();
}

bool UserSettings::getContentFilterStatsEnabled()
{
    return mSettings.value("contentFilterStatsEnabled", false).toBool();
}

void UserSettings::setBookmarks(const QString& did, const QStringList& bookmarks)
{
    mSettings.setValue(key(did, "bookmarks"), bookmarks);
}

QStringList UserSettings::getBookmarks(const QString& did) const
{
    return mSettings.value(key(did, "bookmarks")).toStringList();
}

void UserSettings::setMutedRepostsMigrationAttempts(const QString& did, int attempts)
{
    mSettings.setValue(key(did, "mutedRepostsMigrationAttempts"), attempts);
}

int UserSettings::getMutedRepostsMigrationAttempts(const QString& did) const
{
    return mSettings.value(key(did, "mutedRepostsMigrationAttempts"), 0).toInt();
}

QStringList UserSettings::getMutedWords(const QString& did) const
{
    return mSettings.value(key(did, "mutedWords")).toStringList();
}

void UserSettings::removeMutedWords(const QString& did)
{
    qDebug() << "Remove locally stored muted words";
    mSettings.remove(key(did, "mutedWords"));
    mSettings.remove("mutedWordsNoticeSeen");
}

UriWithExpirySet* UserSettings::getBlocksWithExpiry()
{
    const auto did = getActiveUserDid();
    return getBlocksWithExpiry(did);
}

UriWithExpirySet* UserSettings::getBlocksWithExpiry(const QString& did)
{
    if (!mBlocksWithExpiry)
    {
        mBlocksWithExpiry.reset(new UriWithExpirySet(this));
        const auto jsonArray = mSettings.value(key(did, "blocksWithExpiry")).toJsonArray();
        mBlocksWithExpiry->fromJson(jsonArray);
    }

    return mBlocksWithExpiry.get();
}

void UserSettings::addBlockWithExpiry(const QString& did, const UriWithExpiry& block)
{
    qDebug() << "Add block:" << block.getUri() << block.getExpiry();
    auto* blocks = getBlocksWithExpiry(did);
    blocks->insert(block);
    mSettings.setValue(key(did, "blocksWithExpiry"), blocks->toJson());
    emit blocksWithExpiryChanged();
}

bool UserSettings::removeBlockWithExpiry(const QString& did, const QString& blockUri)
{
    qDebug() << "Remove block:" << blockUri;
    auto* blocks = getBlocksWithExpiry(did);
    const bool removed = blocks->remove(blockUri);
    mSettings.setValue(key(did, "blocksWithExpiry"), blocks->toJson());
    emit blocksWithExpiryChanged();
    return removed;
}

UriWithExpirySet* UserSettings::getMutesWithExpiry()
{
    const auto did = getActiveUserDid();
    return getMutesWithExpiry(did);
}

UriWithExpirySet* UserSettings::getMutesWithExpiry(const QString& did)
{
    if (!mMutesWithExpiry)
    {
        mMutesWithExpiry.reset(new UriWithExpirySet(this));
        const auto jsonArray = mSettings.value(key(did, "mutesWithExpiry")).toJsonArray();
        mMutesWithExpiry->fromJson(jsonArray);
    }

    return mMutesWithExpiry.get();
}

void UserSettings::addMuteWithExpiry(const QString& did, const UriWithExpiry& mute)
{
    qDebug() << "Add mute:" << mute.getUri() << mute.getExpiry();
    auto* mutes = getMutesWithExpiry(did);
    mutes->insert(mute);
    mSettings.setValue(key(did, "mutesWithExpiry"), mutes->toJson());
    emit mutesWithExpiryChanged();
}

bool UserSettings::removeMuteWithExpiry(const QString& did, const QString& muteDid)
{
    qDebug() << "Remove mute:" << muteDid;
    auto* mutes = getMutesWithExpiry(did);
    bool removed = mutes->remove(muteDid);
    mSettings.setValue(key(did, "mutesWithExpiry"), mutes->toJson());
    emit mutesWithExpiryChanged();
    return removed;
}

const UriWithExpiry* UserSettings::getMuteWithExpiry(const QString& did, const QString& muteDid)
{
    auto* mutes = getMutesWithExpiry(did);
    return mutes->get(muteDid);
}

void UserSettings::setDisplayMode(QEnums::DisplayMode displayMode)
{
    mSettings.setValue("displayMode", (int)displayMode);
}

QEnums::DisplayMode UserSettings::getDisplayMode() const
{
    const int mode = mSettings.value("displayMode", (int)QEnums::DISPLAY_MODE_SYSTEM).toInt();

    if (mode < QEnums::DISPLAY_MODE_SYSTEM || mode > QEnums::DISPLAY_MODE_DARK)
        return QEnums::DISPLAY_MODE_SYSTEM;

    return QEnums::DisplayMode(mode);
}

void UserSettings::resetBackgroundColor()
{
    mSettings.remove(displayKey("backgroundColor"));
    emit backgroundColorChanged();
}

void UserSettings::setBackgroundColor(const QString& color)
{
    if (getBackgroundColor() != color)
    {
        mSettings.setValue(displayKey("backgroundColor"), color);
        emit backgroundColorChanged();
    }
}

QString UserSettings::getBackgroundColor() const
{
    const auto color = mSettings.value(displayKey("backgroundColor"), getDefaultBackgroundColor()).toString();
    qDebug() << "Get background color:" << color;
    return color;
}

void UserSettings::resetTextColor()
{
    mSettings.remove(displayKey("textColor"));
    emit textColorChanged();
}

void UserSettings::setTextColor(const QString& color)
{
    if (getTextColor() != color)
    {
        mSettings.setValue(displayKey("textColor"), color);
        emit textColorChanged();
    }
}

QString UserSettings::getTextColor() const
{
    return mSettings.value(displayKey("textColor"), getDefaultTextColor()).toString();
}

void UserSettings::resetAccentColor()
{
    mSettings.remove(displayKey("accentColor"));
    emit accentColorChanged();
}

void UserSettings::setAccentColor(const QString& color)
{
    if (getAccentColor() != color)
    {
        mSettings.setValue(displayKey("accentColor"), color);
        emit accentColorChanged();
    }
}

QString UserSettings::getAccentColor() const
{
    const QString defaultColor = getActiveDisplayMode() == QEnums::DISPLAY_MODE_DARK ? "#58a6ff" : "blue";
    return mSettings.value(displayKey("accentColor"), defaultColor).toString();
}

void UserSettings::resetLinkColor()
{
    mSettings.remove(displayKey("linkColor"));
    setCurrentLinkColor(getLinkColor());
    emit linkColorChanged();
}

void UserSettings::setLinkColor(const QString& color)
{
    if (getLinkColor() != color)
    {
        mSettings.setValue(displayKey("linkColor"), color);
        setCurrentLinkColor(color);
        emit linkColorChanged();
    }
}

QString UserSettings::getLinkColor() const
{
    const QString defaultColor = getActiveDisplayMode() == QEnums::DISPLAY_MODE_DARK ? "#58a6ff" : "blue";
    return mSettings.value(displayKey("linkColor"), defaultColor).toString();
}

void UserSettings::setThreadStyle(QEnums::ThreadStyle threadStyle)
{
    const auto oldStyle = getThreadStyle();
    mSettings.setValue("threadStyle", (int)threadStyle);

    if (oldStyle != threadStyle)
        emit threadStyleChanged();
}

QEnums::ThreadStyle UserSettings::getThreadStyle() const
{
    const int style = mSettings.value("threadStyle", (int)QEnums::THREAD_STYLE_LINE).toInt();

    if (style < QEnums::THREAD_STYLE_BAR || style > QEnums::THREAD_STYLE_LINE)
        return QEnums::THREAD_STYLE_LINE;

    return QEnums::ThreadStyle(style);
}

void UserSettings::resetThreadColor()
{
    if (mSettings.contains("threadColor"))
    {
        mSettings.remove(displayKey("threadColor"));
        emit threadColorChanged();
    }
}

void UserSettings::setThreadColor(const QString& color)
{
    if (getThreadColor() != color)
    {
        mSettings.setValue(displayKey("threadColor"), color);
        emit threadColorChanged();
    }
}

QString UserSettings::getThreadColor() const
{
    const QString defaultColor = getActiveDisplayMode() == QEnums::DISPLAY_MODE_DARK ? "#2040a0" : "#8080ff";
    return mSettings.value(displayKey("threadColor"), defaultColor).toString();
}

void UserSettings::setFontScale(double scale)
{
    if (scale != getFontScale())
    {
        if (scale == DEFAULT_FONT_SCALE)
            mSettings.remove("fontScale");
        else
            mSettings.setValue("fontScale", scale);

        emit fontScaleChanged();
    }
}

double UserSettings::getFontScale() const
{
    const auto fontScale = mSettings.value("fontScale", DEFAULT_FONT_SCALE).toDouble();
    return fontScale > 0 ? fontScale : 1.0;
}

float UserSettings::getDeviceFontScale() const
{
    static const float deviceFontScale = FontDownloader::getFontScale();
    return deviceFontScale > 0 ? deviceFontScale : 1.0;
}

void UserSettings::setFavoritesBarPosition(QEnums::FavoritesBarPosition position)
{
    if (getFavoritesBarPosition() != position)
    {
        mSettings.setValue("favoritesBarPosition", (int)position);
        emit favoritesBarPositionChanged();
    }
}

QEnums::FavoritesBarPosition UserSettings::getFavoritesBarPosition() const
{
    const int position = mSettings.value("favoritesBarPosition", (int)QEnums::FAVORITES_BAR_POSITION_TOP).toInt();

    if (position < 0 || position > QEnums::FAVORITES_BAR_POSITION_LAST)
        return QEnums::FAVORITES_BAR_POSITION_TOP;

    return QEnums::FavoritesBarPosition(position);
}

void UserSettings::setImagePreview(QEnums::ImagePreview preview)
{
    if (getImagePreview() != preview)
    {
        mSettings.setValue("imagePreview", (int)preview);
        emit imagePreviewChanged();
    }
}

QEnums::ImagePreview UserSettings::getImagePreview() const
{
    const int preview = mSettings.value("imagePreview", (int)QEnums::IMAGE_PREVIEW_GRID_AND_CAROUSEL).toInt();

    if (preview < 0 || preview > QEnums::IMAGE_PREVIEW_LAST)
        return QEnums::IMAGE_PREVIEW_GRID_AND_CAROUSEL;

    return QEnums::ImagePreview(preview);
}

void UserSettings::setPostButtonRelativeX(double x)
{
    mSettings.setValue("postButtonRelativeX", x);
}

double UserSettings::getPostButtonRelativeX() const
{
    return mSettings.value("postButtonRelativeX", 1.0).toDouble();
}

void UserSettings::setPortraitSideBarWidth(int width)
{
    mSettings.setValue("portraitSideBarWidth", width);
}

int UserSettings::getPortraitSideBarWidth() const
{
    return mSettings.value("portraitSideBarWidth", SIDE_BAR_DEFAULT_WIDTH).toInt();
}

void UserSettings::setLandscapeSideBarWidth(int width)
{
    mSettings.setValue("landscapeSideBarWidth", width);
}

int UserSettings::getLandscapeSideBarWidth() const
{
    return mSettings.value("landscapeSideBarWidth", SIDE_BAR_DEFAULT_WIDTH).toInt();
}

void UserSettings::setSideBarLocked(bool locked)
{
    if (locked == getSideBarLocked())
        return;

    mSettings.setValue("sideBarLocked", locked);
    emit sideBarLockedChanged();
}

bool UserSettings::getSideBarLocked() const
{
    return mSettings.value("sideBarLocked", false).toBool();
}

void UserSettings::setSideBarType(QEnums::SideBarType sideBarType)
{
    if (sideBarType == getSideBarType())
        return;

    mSettings.setValue("sideBarType", int(sideBarType));
    emit sideBarTypeChanged();
}

QEnums::SideBarType UserSettings::getSideBarType() const
{
    const int sideBarType = mSettings.value("sideBarType", int(QEnums::SIDE_BAR_LANDSCAPE)).toInt();

    if (sideBarType < 0 || sideBarType > QEnums::SIDE_BAR_LAST)
        return QEnums::SIDE_BAR_LANDSCAPE;

    return QEnums::SideBarType(sideBarType);
}

void UserSettings::setSideBarPosition(QEnums::SideBarPosition position)
{
    if (position == getSideBarPosition())
        return;

    mSettings.setValue("sideBarPosition", int(position));
    emit sideBarPositionChanged();
}

QEnums::SideBarPosition UserSettings::getSideBarPosition() const
{
    const int position = mSettings.value("sideBarPosition", int(QEnums::SIDE_BAR_POSITION_LEFT)).toInt();

    if (position < 0 || position > QEnums::SIDE_BAR_POSITION_LAST)
        return QEnums::SIDE_BAR_POSITION_LEFT;

    return QEnums::SideBarPosition(position);
}

void UserSettings::setGifAutoPlay(bool autoPlay)
{
    if (autoPlay == getGifAutoPlay())
        return;

    mSettings.setValue("gifAutoPlay", autoPlay);
    emit gifAutoPlayChanged();
}

bool UserSettings::getGifAutoPlay() const
{
    return mSettings.value("gifAutoPlay", true).toBool();
}

void UserSettings::setVideoStreamingEnabled(bool enabled)
{
    if (enabled == getVideoStreamingEnabled())
        return;

    mSettings.setValue("videoStreamingEnabled", enabled);
    emit videoStreamingEnabledChanged();
}

bool UserSettings::getVideoStreamingEnabled() const
{
    return mSettings.value("videoStreamingEnabled", true).toBool();
    return false;
}

void UserSettings::setVideoQuality(QEnums::VideoQuality quality)
{
    if (quality == getVideoQuality())
        return;

    mSettings.setValue("videoQuality", (int)quality);
    emit videoQualityChanged();
}

QEnums::VideoQuality UserSettings::getVideoQuality() const
{
    int quality = mSettings.value("videoQuality", (int)QEnums::VIDEO_QUALITY_HD_WIFI).toInt();

    if (quality < 0 || quality > (int)QEnums::VIDEO_QUALITY_LAST)
        return QEnums::VIDEO_QUALITY_HD_WIFI;

    return QEnums::VideoQuality(quality);
}

void UserSettings::setVideoAutoPlay(bool autoPlay)
{
    if (autoPlay == getVideoAutoPlay())
        return;

    mSettings.setValue("videoAutoPlay", autoPlay);
    emit videoAutoPlayChanged();
}

bool UserSettings::getVideoAutoPlay() const
{
    return mSettings.value("videoAutoPlay", false).toBool();
}

void UserSettings::setVideoAutoLoad(bool autoLoad)
{
    if (autoLoad == getVideoAutoLoad())
        return;

    mSettings.setValue("videoAutoLoad", autoLoad);
    emit videoAutoLoadChanged();
}

bool UserSettings::getVideoAutoLoad() const
{
    return mSettings.value("videoAutoLoad", true).toBool();
}

void UserSettings::setVideoSound(bool on)
{
    if (on == getVideoSound())
        return;

    mSettings.setValue("videoSound", on);
    emit videoSoundChanged();
}

bool UserSettings::getVideoSound() const
{
    return mSettings.value("videoSound", true).toBool();
}

void UserSettings::setVideoLoopPlay(bool loop)
{
    if (loop == getVideoLoopPlay())
        return;

    mSettings.setValue("videoLoopPlay", loop);
    emit videoLoopPlayChanged();
}

bool UserSettings::getVideoLoopPlay() const
{
    return mSettings.value("videoLoopPlay", true).toBool();
}

void UserSettings::setGiantEmojis(bool giantEmojis)
{
    if (giantEmojis == getGiantEmojis())
        return;

    mSettings.setValue("giantEmojis", giantEmojis);
    emit giantEmojisChanged();
}

bool UserSettings::getGiantEmojis() const
{
    return mSettings.value("giantEmojis", true).toBool();
}

void UserSettings::setAtmoRsvpEnabled(bool enabled)
{
    mSettings.setValue("atmoRsvpEnabled", enabled);
}

bool UserSettings::getAtmoRsvpEnabled() const
{
    return mSettings.value("atmoRsvpEnabled", true).toBool();
}

void UserSettings::setSonglinkEnabled(bool enabled)
{
    if (enabled == getSonglinkEnabled())
        return;

    mSettings.setValue("songlinkEnabled", enabled);
    emit songlinkEnabledChanged();
}

bool UserSettings::getSonglinkEnabled() const
{
    return mSettings.value("songlinkEnabled", true).toBool();
}

void UserSettings::setInAppBrowserEnabled(bool enabled)
{
    if (enabled == getInAppBrowserEnabled())
        return;

    mSettings.setValue("inAppBrowserEnabled", enabled);
    emit inAppBrowserEnabledChanged();
}

bool UserSettings::getInAppBrowserEnabled() const
{
    return mSettings.value("inAppBrowserEnabled", false).toBool();
}

void UserSettings::setWrapLabels(bool wrap)
{
    if (wrap == getWrapLabels())
        return;

    mSettings.setValue("wrapLabels", wrap);
    emit wrapLabelsChanged();
}

bool UserSettings::getWrapLabels() const
{
    return mSettings.value("wrapLabels", true).toBool();
}

void UserSettings::setShowFollowsStatus(bool show)
{
    if (show == getShowFollowsStatus())
        return;

    mSettings.setValue("showFollowsStatus", show);
    emit showFollowsActiveStatusChanged();
}

bool UserSettings::getShowFollowsStatus() const
{
    return mSettings.value("showFollowsStatus", true).toBool();
}

void UserSettings::setShowFollowsActiveStatus(bool show)
{
    if (show == getShowFollowsActiveStatus())
        return;

    mSettings.setValue("showFollowsActiveStatus", show);
    emit showFollowsActiveStatusChanged();
}

bool UserSettings::getShowFollowsActiveStatus() const
{
    return mSettings.value("showFollowsActiveStatus", true).toBool();
}

void UserSettings::setShowFeedbackButtons(bool show)
{
    if (show == getShowFeedbackButtons())
        return;

    mSettings.setValue("showFeedbackButtons", show);
    emit showFeedbackButtonsChanged();
}

bool UserSettings::getShowFeedbackButtons() const
{
    return mSettings.value("showFeedbackButtons", true).toBool();
}

void UserSettings::setShowFeedbackNotice(bool show)
{
    mSettings.setValue("showFeedbackNotice", show);
}

bool UserSettings::getShowFeedbackNotice() const
{
    return mSettings.value("showFeedbackNotice", true).toBool();
}

void UserSettings::setRequireAltText(const QString& did, bool require)
{
    mSettings.setValue(key(did, "requireAltText"), require);
}

bool UserSettings::getRequireAltText(const QString& did) const
{
    return mSettings.value(key(did, "requireAltText"), false).toBool();
}

void UserSettings::setScriptRecognition(QEnums::Script script)
{
    const auto oldScript = getScriptRecognition();
    mSettings.setValue("scriptRecognition", (int)script);

    if (script != oldScript)
        emit scriptRecognitionChanged();
}

QEnums::Script UserSettings::getScriptRecognition() const
{
    int script = mSettings.value("scriptRecognition", (int)QEnums::SCRIPT_LATIN).toInt();

    if (script < 0 || script > (int)QEnums::SCRIPT_LAST)
        return QEnums::SCRIPT_LATIN;

    return QEnums::Script(script);
}

void UserSettings::setAutoLinkCard(bool autoLinkCard)
{
    mSettings.setValue("autoLinkCard", autoLinkCard);
}

bool UserSettings::getAutoLinkCard() const
{
    return mSettings.value("autoLinkCard", true).toBool();
}

void UserSettings::setThreadAutoNumber(bool autoNumber)
{
    mSettings.setValue("threadAutoNumber", autoNumber);
}

bool UserSettings::getThreadAutoNumber() const
{
    return mSettings.value("threadAutoNumber", false).toBool();
}

void UserSettings::setThreadPrefix(QString prefix)
{
    if (prefix != getThreadPrefix())
    {
        mSettings.setValue("threadPrefix", prefix);
        emit threadPrefixChanged();
    }
}

QString UserSettings::getThreadPrefix() const
{
    return mSettings.value("threadPrefix", UnicodeFonts::THREAD_SYMBOL).toString();
}

void UserSettings::setThreadAutoSplit(bool autoSplit)
{
    mSettings.setValue("threadAutoSplit", autoSplit);
}

bool UserSettings::getThreadAutoSplit() const
{
    return mSettings.value("threadAutoSplit", false).toBool();
}

void UserSettings::setUserHashtags(const QString& did, const QStringList& hashtags)
{
    qDebug() << "Save user hashtags:" << did;
    mSettings.setValue(key(did, "userHashtags"), hashtags);
}

QStringList UserSettings::getUserHashtags(const QString& did) const
{
    return mSettings.value(key(did, "userHashtags")).toStringList();
}

void UserSettings::setSeenHashtags(const QStringList& hashtags)
{
    qDebug() << "Save seen hashtags";
    mSettings.setValue("seenHashtags", hashtags);
}

QStringList UserSettings::getSeenHashtags() const
{
    return mSettings.value("seenHashtags").toStringList();
}

void UserSettings::setOfflineUnread(const QString& did, int unread)
{
    mSettings.setValue(key(did, "offlineUnread"), unread);
}

int UserSettings::getOfflineUnread(const QString& did) const
{
    return mSettings.value(key(did, "offlineUnread"), 0).toInt();
}

void UserSettings::setOfflineMessageCheckTimestamp(QDateTime timestamp)
{
    mSettings.setValue("offlineMessageCheckTimestamp", timestamp);
}

QDateTime UserSettings::getOfflineMessageCheckTimestamp() const
{
    return mSettings.value("offlineMessageCheckTimestamp").toDateTime();
}

void UserSettings::setOfflineMessageCheckRunning(bool running)
{
    mSettings.setValue("offlineMessageCheckRunning", running);
}

bool UserSettings::isOfflineMessageCheckRunning() const
{
    return mSettings.value("offlineMessageCheckRunning").toBool();
}

void UserSettings::setOfflineChatCheckRev(const QString& did, const QString& rev)
{
    mSettings.setValue(key(did, "offlineChatCheckRev"), rev);
}

QString UserSettings::getOfflineChatCheckRev(const QString& did) const
{
    return mSettings.value(key(did, "offlineChatCheckRev")).toString();
}

void UserSettings::setOfflineJoinRequestCheck(const QString& did, const QDateTime timestamp)
{
    mSettings.setValue(key(did, "offlineJoinRequestCheck"), timestamp);
}

QDateTime UserSettings::getOfflineJoinRequestCheck(const QString& did) const
{
    return mSettings.value(key(did, "offlineJoinRequestCheck")).toDateTime();
}

void UserSettings::setCheckOfflineChat(const QString& did, bool check)
{
    mSettings.setValue(key(did, "checkOfflineChat"), check);
}

bool UserSettings::mustCheckOfflineChat(const QString& did) const
{
    return mSettings.value(key(did, "checkOfflineChat"), false).toBool();
}

void UserSettings::resetNextNotificationId()
{
    mSettings.setValue("nextNotificationId", 1);
}

int UserSettings::getNextNotificationId()
{
    int id = mSettings.value("nextNotificationId", 1).toInt();
    int nextId = id + 1;
    mSettings.setValue("nextNotificationId", nextId);
    return id;
}

void UserSettings::setNewLabelNotifications(const QString& did, bool enable)
{
    mSettings.setValue(key(did, "newLabelNotifications"), enable);
}

bool UserSettings::getNewLabelNotifications(const QString& did) const
{
    return mSettings.value(key(did, "newLabelNotifications"), true).toBool();
}

void UserSettings::setNotificationsWifiOnly(bool enable)
{
    mSettings.setValue("notificationsWifiOnly", enable);
}

bool UserSettings::getNotificationsWifiOnly() const
{
    return mSettings.value("notificationsWifiOnly", false).toBool();
}

void UserSettings::setNotificationsForAllAccounts(const QString& did, bool enable)
{
    if (enable != getNotificationsForAllAccounts(did))
    {
        mSettings.setValue(key(did, "notificationsForAllAccounts"), enable);
        emit notificationsForAllAccountsChanged();
    }
}

bool UserSettings::getNotificationsForAllAccounts(const QString& did) const
{
    return mSettings.value(key(did, "notificationsForAllAccounts"), true).toBool();
}

bool UserSettings::getShowQuotesWithBlockedPost(const QString& did) const
{
    if (!mShowQuotesWithBlockedPost)
        mShowQuotesWithBlockedPost = mSettings.value(key(did, "showQuotesWithBlockedPost"), true).toBool();

    return *mShowQuotesWithBlockedPost;
}

void UserSettings::setShowQuotesWithBlockedPost(const QString& did, bool show)
{
    mSettings.setValue(key(did, "showQuotesWithBlockedPost"), show);
    mShowQuotesWithBlockedPost = show;
}

bool UserSettings::getShowFollowedReposts(const QString& did) const
{
    if (!mShowFollowedReposts)
        mShowFollowedReposts = mSettings.value(key(did, "showFollowedReposts"), true).toBool();

    return *mShowFollowedReposts;
}

void UserSettings::setShowFollowedReposts(const QString& did, bool show)
{
    mSettings.setValue(key(did, "showFollowedReposts"), show);
    mShowFollowedReposts = show;
}

bool UserSettings::getShowSelfReposts(const QString& did) const
{
    if (!mShowSelfReposts)
        mShowSelfReposts = mSettings.value(key(did, "showSelfReposts"), true).toBool();

    return *mShowSelfReposts;
}

void UserSettings::setShowSelfReposts(const QString& did, bool show)
{
    mSettings.setValue(key(did, "showSelfReposts"), show);
    mShowSelfReposts = show;
}

bool UserSettings::getHideRepliesInThreadFromUnfollowed(const QString did) const
{
    if (!mHideRepliesInThreadFromUnfollowed)
        mHideRepliesInThreadFromUnfollowed = mSettings.value(key(did, "hideRepliesInThreadFromUnfollowed"), false).toBool();

    return *mHideRepliesInThreadFromUnfollowed;
}

void UserSettings::setHideRepliesInThreadFromUnfollowed(const QString& did, bool hide)
{
    mSettings.setValue(key(did, "hideRepliesInThreadFromUnfollowed"), hide);
    mHideRepliesInThreadFromUnfollowed = hide;
}

bool UserSettings::getAssembleThreads(const QString& did) const
{
    if (!mAssembleThreads)
        mAssembleThreads = mSettings.value(key(did, "assembleThreads"), true).toBool();

    return *mAssembleThreads;
}

void UserSettings::setAssembleThreads(const QString& did, bool assemble)
{
    mSettings.setValue(key(did, "assembleThreads"), assemble);
    mAssembleThreads = assemble;
}

QEnums::ReplyOrder UserSettings::getReplyOrder(const QString& did) const
{
    const int replyOrder = mSettings.value(key(did, "replyOrder"), int(QEnums::REPLY_ORDER_SMART)).toInt();

    if (replyOrder < 0 || replyOrder > QEnums::REPLY_ORDER_LAST)
        return QEnums::REPLY_ORDER_SMART;

    return QEnums::ReplyOrder(replyOrder);
}

void UserSettings::setReplyOrder(const QString& did, QEnums::ReplyOrder replyOrder)
{
    mSettings.setValue(key(did, "replyOrder"), int(replyOrder));
}

bool UserSettings::getReplyOrderThreadFirst(const QString& did) const
{
    return mSettings.value(key(did, "replyOrderThreadFirst"), true).toBool();
}

void UserSettings::setReplyOrderThreadFirst(const QString& did, bool threadFirst)
{
    mSettings.setValue(key(did, "replyOrderThreadFirst"), threadFirst);
}

bool UserSettings::getRewindToLastSeenPost(const QString& did) const
{
    return mSettings.value(key(did, "rewindToLastSeenPost"), true).toBool();
}

void UserSettings::setRewindToLastSeenPost(const QString& did, bool rewind)
{
    if (getRewindToLastSeenPost(did) == rewind)
        return;

    mSettings.setValue(key(did, "rewindToLastSeenPost"), rewind);
    emit rewindToLastSeenPostChanged(did);
}

bool UserSettings::getReverseTimeline(const QString& did) const
{
    const auto order = getGlobalFeedOrder();

    if (order == QEnums::FEED_ORDER_PER_FEED)
        return mSettings.value(key(did, "reverseTimeline"), false).toBool();

    return order == QEnums::FEED_ORDER_OLD_TO_NEW;
}

void UserSettings::setReverseTimeline(const QString& did, bool reverse)
{
    mSettings.setValue(key(did, "reverseTimeline"), reverse);
}

QStringList UserSettings::getRecentGifs(const QString& did) const
{
    const QStringList list = mSettings.value(key(did, "recentGifs")).toStringList();
    QStringList gifIdList;

    for (const auto& s : list)
    {
        if (s.isEmpty())
            continue;

        const auto json = QJsonDocument::fromJson(s.toUtf8());
        const auto jsonObject = json.object();
        const ATProto::XJsonObject& xjson(jsonObject);
        const auto id = xjson.getOptionalString("id");

        if (id)
            gifIdList.push_back(*id);
    }

    return gifIdList;
}

void UserSettings::setRecentGifs(const QString& did, const QStringList& gifIds)
{
    QStringList list;

    // The ID's are stored as JSON objects in older versions we stored all
    // GIF attributes in a JSON object.
    for (const auto& id : gifIds) {
        QJsonObject json;
        json.insert("id", id);
        const QJsonDocument jsonDoc(json);
        list.push_back(jsonDoc.toJson(QJsonDocument::Compact));
    }

    mSettings.setValue(key(did, "recentGifs"), list);
}

QStringList UserSettings::getRecentGiphyGifs(const QString& did) const
{
    return mSettings.value(key(did, "recentGiphyGifs")).toStringList();
}

void UserSettings::setRecentGiphyGifs(const QString& did, const QStringList& gifIds)
{
    mSettings.setValue(key(did, "recentGiphyGifs"), gifIds);
}

QStringList UserSettings::getRecentKlipyGifs(const QString& did) const
{
    return mSettings.value(key(did, "recentKlipyGifs")).toStringList();
}

void UserSettings::setRecentKlipyGifs(const QString& did, const QStringList& gifIds)
{
    mSettings.setValue(key(did, "recentKlipyGifs"), gifIds);
}

QStringList UserSettings::getLastSearches(const QString& did) const
{
    return mSettings.value(key(did, "lastSearches")).toStringList();
}

void UserSettings::setLastSearches(const QString& did, const QStringList& lastSearches)
{
    mSettings.setValue(key(did, "lastSearches"), lastSearches);
}

QStringList UserSettings::getLastProfileSearches(const QString& did) const
{
    return mSettings.value(key(did, "lastProfileSearches")).toStringList();
}

void UserSettings::setLastProfileSearches(const QString& did, const QStringList& lastDids)
{
    mSettings.setValue(key(did, "lastProfileSearches"), lastDids);
}

QEnums::ContentVisibility UserSettings::getSearchAdultOverrideVisibility(const QString& did)
{
    int visibility = mSettings.value(key(did, "searchAdultOverrideVisibility"), (int)QEnums::CONTENT_VISIBILITY_SHOW).toInt();

    if (visibility < 0 || visibility > (int)QEnums::CONTENT_VISIBILITY_LAST)
        return QEnums::CONTENT_VISIBILITY_SHOW;

    return QEnums::ContentVisibility(visibility);
}

void UserSettings::setSearchAdultOverrideVisibility(const QString& did, QEnums::ContentVisibility visibility)
{
    mSettings.setValue(key(did, "searchAdultOverrideVisibility"), (int)visibility);
}

bool UserSettings::getShowTrendingTopics() const
{
    return mSettings.value("showTrendingTopics", true).toBool();
}

void UserSettings::setShowTrendingTopics(bool show)
{
    if (show != getShowTrendingTopics())
    {
        mSettings.setValue("showTrendingTopics", show);
        emit showTrendingTopicsChanged();
    }
}

bool UserSettings::getShowSuggestedFeeds() const
{
    return mSettings.value("showSuggestedFeeds", true).toBool();
}

void UserSettings::setShowSuggestedFeeds(bool show)
{
    if (show != getShowSuggestedFeeds())
    {
        mSettings.setValue("showSuggestedFeeds", show);
        emit showSuggestedFeedsChanged();
    }
}

bool UserSettings::getShowSuggestedUsers() const
{
    return mSettings.value("showSuggestedUsers", true).toBool();
}

void UserSettings::setShowSuggestedUsers(bool show)
{
    if (show != getShowSuggestedUsers())
    {
        mSettings.setValue("showSuggestedUsers", show);
        emit showSuggestedUsersChanged();
    }
}

bool UserSettings::getShowSuggestedStarterPacks() const
{
    return mSettings.value("showSuggestedStarterPacks", true).toBool();
}

void UserSettings::setShowSuggestedStarterPacks(bool show)
{
    if (show != getShowSuggestedStarterPacks())
    {
        mSettings.setValue("showSuggestedStarterPacks", show);
        emit showSuggestedStarterPacksChanged();
    }
}

QString UserSettings::getDefaultPostLanguage(const QString& did) const
{
    return mSettings.value(key(did, "defaultPostLanguage")).toString();
}

void UserSettings::setDefaultPostLanguage(const QString& did, const QString& language)
{
    mSettings.setValue(key(did, "defaultPostLanguage"), language);
}

QStringList UserSettings::getUsedPostLanguages(const QString& did) const
{
    return mSettings.value(key(did, "usedPostLanguages")).toStringList();
}

void UserSettings::setUsedPostLanguages(const QString& did, const QStringList& languages)
{
    mSettings.setValue(key(did, "usedPostLanguages"), languages);
}

QStringList UserSettings::getContentLanguages(const QString& did) const
{
    if (!mContentLanguages)
        mContentLanguages = mSettings.value(key(did, "contentLanguages")).toStringList();

    return *mContentLanguages;
}

void UserSettings::setContentLanguages(const QString& did, const QStringList& languages)
{
    const auto oldLangs = getContentLanguages(did);
    QStringList sortedLangs = languages;
    std::sort(sortedLangs.begin(), sortedLangs.end());

    if (oldLangs != sortedLangs)
    {
        mSettings.setValue(key(did, "contentLanguages"), sortedLangs);
        mContentLanguages = sortedLangs;
        emit contentLanguageFilterChanged();
    }
}

QStringList UserSettings::getExcludeDetectLanguages(const QString& did) const
{
    return mSettings.value(key(did, "excludeDetectLanguages")).toStringList();
}

void UserSettings::setExcludeDetectLanguages(const QString& did, const QStringList& languages)
{
    const auto oldLangs = getExcludeDetectLanguages(did);
    QStringList sortedLangs = languages;
    std::sort(sortedLangs.begin(), sortedLangs.end());

    if (oldLangs != sortedLangs)
        mSettings.setValue(key(did, "excludeDetectLanguages"), sortedLangs);
}

bool UserSettings::getShowUnknownContentLanguage(const QString& did) const
{
    if (!mShowUnknownContentLanguage)
        mShowUnknownContentLanguage = mSettings.value(key(did, "showUnknownContentLanguage"), true).toBool();

    return *mShowUnknownContentLanguage;
}

void UserSettings::setShowUnknownContentLanguage(const QString& did, bool show)
{
    const bool oldShow = getShowUnknownContentLanguage(did);

    if (oldShow != show)
    {
        mSettings.setValue(key(did, "showUnknownContentLanguage"), show);
        mShowUnknownContentLanguage = show;
        emit contentLanguageFilterChanged();
    }
}

bool UserSettings::getDefaultLanguageNoticeSeen() const
{
    return mSettings.value("defaultLanguageNoticeSeen", false).toBool();
}

void UserSettings::setDefautlLanguageNoticeSeen(bool seen)
{
    mSettings.setValue("defaultLanguageNoticeSeen", seen);
}

bool UserSettings::getShowLanguageTags() const
{
    return mSettings.value("showLanguageTags", false).toBool();
}

void UserSettings::setShowLanguageTags(bool show)
{
    mSettings.setValue("showLanguageTags", show);
}

bool UserSettings::getShowTranslateLink() const
{
    return mSettings.value("showTranslateLink", true).toBool();
}

void UserSettings::setShowTranslateLink(bool show)
{
    if (show != getShowTranslateLink())
    {
        mSettings.setValue("showTranslateLink", show);
        emit showTranslateLinkChanged();
    }
}

QStringList UserSettings::getExcludeTranslateLanguages(const QString& did) const
{
    return mSettings.value(key(did, "excludeTranslateLanguages")).toStringList();
}

void UserSettings::setExcludeTranslateLanguages(const QString& did, const QStringList& languages)
{
    const auto oldLangs = getExcludeDetectLanguages(did);
    QStringList sortedLangs = languages;
    std::sort(sortedLangs.begin(), sortedLangs.end());

    if (oldLangs != sortedLangs)
        mSettings.setValue(key(did, "excludeTranslateLanguages"), sortedLangs);
}

bool UserSettings::isExcludedTranslateLanguage(const QString& did, const QString& code) const
{
    const auto languages = getExcludeTranslateLanguages(did);
    return languages.contains(code);
}

QEnums::LanguageDetectionMethod UserSettings::getLanguageDetectionMethod() const
{
    int method = mSettings.value("languageDetection", (int)QEnums::LANGUAGE_DETECTION_TAG_AUTO).toInt();

    if (method < 0 || method > (int)QEnums::LANGUAGE_DETECTION_LAST)
        return QEnums::LANGUAGE_DETECTION_TAG_AUTO;

    return QEnums::LanguageDetectionMethod(method);
}

void UserSettings::setLanguageDetectionMethod(QEnums::LanguageDetectionMethod method)
{
    mSettings.setValue("languageDetection", (int)method);
}

QEnums::TranslateApp UserSettings::getTranslateApp() const
{
    int app = mSettings.value("translateApp", (int)QEnums::TRANSLATE_APP_GOOGLE).toInt();

    if (app < 0 || app > (int)QEnums::TRANSLATE_APP_LAST)
        return QEnums::TRANSLATE_APP_GOOGLE;

    return QEnums::TranslateApp(app);
}

void UserSettings::setTranslateApp(QEnums::TranslateApp app)
{
    mSettings.setValue("translateApp", (int)app);
}


QDate UserSettings::getAnniversaryNoticeDate(const QString& did) const
{
    return mSettings.value(key(did, "anniversaryNoticeDate")).toDate();
}

void UserSettings::setAnniversaryNoticeDate(const QString& did, QDate date)
{
    mSettings.setValue(key(did, "anniversaryNoticeDate"), date);
}

const QJsonDocument UserSettings::getFocusHashtags(const QString& did) const
{
    return mSettings.value(key(did, "focusHashtags")).toJsonDocument();
}

void UserSettings::setFocusHashtags(const QString& did, const QJsonDocument& jsonHashtags)
{
    mSettings.setValue(key(did, "focusHashtags"), jsonHashtags);
}

QStringList UserSettings::getLabels(const QString& did, const QString& labelerDid) const
{
    return mSettings.value(labelsKey(did, labelerDid)).toStringList();
}

void UserSettings::setLabels(const QString& did, const QString& labelerDid, const QStringList labels)
{
    mSettings.setValue(labelsKey(did, labelerDid), labels);
}

void UserSettings::removeLabels(const QString& did, const QString& labelerDid)
{
    mSettings.remove(labelsKey(did, labelerDid));
}

bool UserSettings::containsLabeler(const QString& did, const QString& labelerDid) const
{
    return mSettings.contains(labelsKey(did, labelerDid));
}

bool UserSettings::getFixedLabelerEnabled(const QString& did, const QString& labelerDid) const
{
    return mSettings.value(fixedLabelerKey(did, labelerDid), true).toBool();
}

void UserSettings::setFixedLabelerEnabled(const QString& did, const QString& labelerDid, bool enabled)
{
    mSettings.setValue(fixedLabelerKey(did, labelerDid), enabled);
}

SearchFeed::List UserSettings::getPinnedSearchFeeds(const QString& did) const
{
    SearchFeed::List searchFeeds;
    const auto jsonArray = mSettings.value(key(did, "pinnedSearchFeeds")).toJsonArray();

    for (const auto& json : jsonArray)
    {
        try {
            const auto searchFeed = SearchFeed::fromJson(json.toObject());
            searchFeeds.push_back(searchFeed);
        } catch (ATProto::InvalidJsonException& e) {
            qWarning() << "Invalid pinned search feed:" << e.msg();
        }
    }

    return searchFeeds;
}

void UserSettings::setPinnedSearchFeeds(const QString& did, const SearchFeed::List& searchFeeds)
{
    QJsonArray jsonArray;

    for (const auto& searchFeed : searchFeeds)
    {
        const QJsonObject json = searchFeed.toJson();
        jsonArray.push_back(json);
    }

    mSettings.setValue(key(did, "pinnedSearchFeeds"), jsonArray);
}

QString UserSettings::getDeviceId()
{
    QString deviceId = mSettings.value("deviceId").toString();

    if (deviceId.isEmpty())
    {
        deviceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        mSettings.setValue("deviceId", deviceId);
    }

    return deviceId;
}

DraftPosts::StorageType UserSettings::getDraftStorageType() const
{
    int storageType = mSettings.value("draftStorageType", (int)DraftPosts::STORAGE_FILE).toInt();

    if (storageType < 0 || storageType > (int)DraftPosts::STORAGE_LAST)
        return DraftPosts::STORAGE_FILE;

    return DraftPosts::StorageType(storageType);
}

void UserSettings::setDraftStorageType(DraftPosts::StorageType storageType)
{
    mSettings.setValue("draftStorageType", (int)storageType);
}

QDateTime UserSettings::getLastDraftOrphanCheck(const QString& did) const
{
    return mSettings.value(key(did, "lastDraftOrphanCheck")).toDateTime();
}

void UserSettings::updateLastDraftOrphanCheck(const QString& did)
{
    mSettings.setValue(key(did, "lastDraftOrphanCheck"), QDateTime::currentDateTime());
}

void UserSettings::sync()
{
    qDebug() << "Sync user settings";
    mSettings.sync();
}

void UserSettings::syncLater()
{
    qDebug() << "Sync user settings later";
    QTimer::singleShot(0, this, [this]{ sync(); });
}

void UserSettings::cleanup()
{
    // Here deprecated settings can be removed
    qDebug() << "Cleanup";
    const QString did = getActiveUserDid();

    if (!did.isEmpty())
        mSettings.remove(key(did, "bookmarksMigrationAttempts"));
}

}
