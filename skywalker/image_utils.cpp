// Copyright (C) 2024 Michel de Boer
// License: GPLv3
#include "image_utils.h"
#include "jni_callback.h"
#include "link_utils.h"
#include "photo_picker.h"
#include "shared_image_provider.h"
#include "songlink.h"
#include <QImageReader>
#include <QPainter>
#include <QSvgRenderer>
#include <QTransform>
#include <QtGlobal>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace Skywalker {

ImageUtils::ImageUtils(QObject* parent) :
    QObject(parent)
{
    auto& jniCallbackListener = JNICallbackListener::getInstance();

    connect(&jniCallbackListener, &JNICallbackListener::extractTextAvailabilityOk,
            this, [this](QEnums::Script script, bool available){
                handleCheckAvailabilityOk(script, available);
            });

    connect(&jniCallbackListener, &JNICallbackListener::extractTextAvailabilityFailed,
            this, [this](QEnums::Script script, QString error){
                handleCheckAvailabilityFailed(script, error);
            });

    connect(&jniCallbackListener, &JNICallbackListener::extractTextInstallProgress,
            this, [this](QEnums::Script script, int progress){
                handleInstallModuleProgress(script, progress);
            });

    connect(&jniCallbackListener, &JNICallbackListener::extractTextInstallOk,
            this, [this](QEnums::Script script){
                handleInstallModuleOk(script);
            });

    connect(&jniCallbackListener, &JNICallbackListener::extractTextInstallFailed,
            this, [this](QEnums::Script script, QString error){
                handleInstallModuleFailed(script, error);
            });

    connect(&jniCallbackListener, &JNICallbackListener::extractTextOk,
            this, [this](QString imgSource, QString text){
                handleExtractTextOk(imgSource, text);
            });

    connect(&jniCallbackListener, &JNICallbackListener::extractTextFailed,
            this, [this](QString imgSource, QString error){
                handleExtractTextFailed(imgSource, error);
            });
}

QImage ImageUtils::scaledToSize(const QImage& img, int size)
{
    if (img.width() > img.height())
        return img.scaledToWidth(size, Qt::SmoothTransformation);
    else
        return img.scaledToHeight(size, Qt::SmoothTransformation);
}

QSize ImageUtils::getImageSize(const QString& filePath)
{
    QImageReader reader(filePath);
    const QSize size = reader.size();

    if (!size.isValid())
        qWarning() << "Cannot get image size:" << filePath;

    return size;
}

ATProto::AppBskyEmbed::AspectRatio::SharedPtr ImageUtils::getImageAspectRatio(const QString& filePath, QSize defaultSize)
{
    auto size = getImageSize(filePath);

    if (!size.isValid())
        size = defaultSize;

    auto ratio = std::make_shared<ATProto::AppBskyEmbed::AspectRatio>();
    ratio->mWidth = size.width();
    ratio->mHeight = size.height();
    return ratio;
}

bool ImageUtils::drawSvgOnImage(QImage& image, const QString& svgPath, const QRectF& svgRect)
{
    QSvgRenderer renderer(svgPath);

    if (!renderer.isValid())
    {
        qWarning() << "Could not create renderer:" << svgPath;
        return false;
    }

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, svgRect);
    return true;
}

void ImageUtils::setInstalling(bool installing)
{
    if (installing != mInstalling)
    {
        mInstalling = installing;
        emit installingChanged();
    }
}

void ImageUtils::setExtractingText(bool extractingText)
{
    if (extractingText != mExtractingText)
    {
        mExtractingText = extractingText;
        emit extractingTextChanged();
    }
}

void ImageUtils::checkAvailability(QEnums::Script script)
{
    qDebug() << "Check availability: " << script;

    if (mInstalling)
    {
        qWarning() << "Installation in progress";
        return;
    }

#if defined(Q_OS_ANDROID)
    QJniObject::callStaticMethod<void>(
        "com/gmail/mfnboer/TextExtractor",
        "checkAvailability",
        "(I)V",
        (jint)script);
    setInstalling(true);
#else
    qDebug() << "Text extraction not supported";
#endif
}

void ImageUtils::installModule(QEnums::Script script)
{
    qDebug() << "Install module: " << script;

    if (mInstalling)
    {
        qWarning() << "Installation in progress";
        return;
    }

#if defined(Q_OS_ANDROID)
    QJniObject::callStaticMethod<void>(
        "com/gmail/mfnboer/TextExtractor",
        "installModule",
        "(I)V",
        (jint)script);
    setInstalling(true);
#else
    qDebug() << "Text extraction not supported";
#endif
}

bool ImageUtils::extractText(QEnums::Script script, const QString& imgSource)
{
    qDebug() << "Extract text from image:" << imgSource << "script:" << script;

    if (mExtractingText)
    {
        qWarning() << "Text extraction still in progress";
        return false;
    }

#if defined(Q_OS_ANDROID)
    QImage img = PhotoPicker::loadImage(imgSource);

    if (img.isNull())
        return false;

    img.convertTo(QImage::Format_RGBA8888); // must match format in TextExtractor.java

    QJniEnvironment env;
    const int size = img.width() * img.height() * 4;
    auto jsImg = env->NewByteArray(size);
    const uint8_t* imgBits = img.constBits();
    env->SetByteArrayRegion(jsImg, 0, (jint)size, (jbyte*)imgBits);
    auto jsToken = QJniObject::fromString(imgSource);

    QJniObject::callStaticMethod<void>(
        "com/gmail/mfnboer/TextExtractor",
        "extractText",
        "(I[BIILjava/lang/String;)V",
        (jint)script, jsImg, (jint)img.width(), (jint)img.height(),
        jsToken.object<jstring>());

    env->DeleteLocalRef(jsImg);
    setExtractingText(true);
    mExtractingTextFromSource = imgSource;

    return true;
#else
    qDebug() << "Text extraction not supported";
    return false;
#endif
}

void ImageUtils::handleCheckAvailabilityOk(QEnums::Script script, bool available)
{
    setInstalling(false);
    emit checkAvailabilityOk(script, available);
}

void ImageUtils::handleCheckAvailabilityFailed(QEnums::Script script, QString error)
{
    setInstalling(false);
    emit checkAvailabilityFailed(script, error);
}

void ImageUtils::handleInstallModuleProgress(QEnums::Script script, int progressPercentage)
{
    emit installModuleProgress(script, progressPercentage);
}

void ImageUtils::handleInstallModuleOk(QEnums::Script script)
{
    setInstalling(false);
    emit installModuleOk(script);
}

void ImageUtils::handleInstallModuleFailed(QEnums::Script script, QString error)
{
    setInstalling(false);
    emit installModuleFailed(script, error);
}

void ImageUtils::handleExtractTextOk(const QString& source, const QString& text)
{
    if (source != mExtractingTextFromSource)
    {
        qDebug() << "Not for this instance:" << source << "extracting from:" << mExtractingTextFromSource;
        return;
    }

    qDebug() << "Extract text ok:" << source << text;
    setExtractingText(false);
    mExtractingTextFromSource.clear();
    emit extractTextOk(source, text);
}

void ImageUtils::handleExtractTextFailed(const QString& source, const QString& error)
{
    if (source != mExtractingTextFromSource)
    {
        qDebug() << "Not for this instance:" << source << "extracting from:" << mExtractingTextFromSource;
        return;
    }

    qWarning() << "Extract text failed:" << source << error;
    setExtractingText(false);
    mExtractingTextFromSource.clear();
    emit extractTextFailed(source, error);
}

ImageView ImageUtils::createImageView(const QString& url, const QString& alt)
{
    return ImageView(url, alt);
}

double ImageUtils::getPreferredLinkCardAspectRatio(const QString& link) const
{
    qDebug() << "Link:" << link;

    if (LinkUtils::isFeedLink(link) || LinkUtils::isListLink(link))
        return 1.0;

    if (Songlink::isMusicLink(link))
        return 1.0;

    const QUrl url(link);
    const QString host = url.host();
    const QString path = url.path();
    qDebug() << "Host:" << host << "Path:" << path;

    if (host.endsWith("instagram.com"))
        return 1.0;

    if (host.endsWith("bandcamp.com"))
        return 1.0;

    // The leading slash is from the URL path, not the part of the user name.
    static const QRegularExpression MASTODON_USER_NAME{ R"(\/@[a-zA-Z0-9_]+([a-zA-Z0-9_.-]+[a-zA-Z0-9_]+)?)" };
    auto match = MASTODON_USER_NAME.match(path);

    if (match.hasMatch())
        return 1.0;

    if (host.endsWith("tiktok.com"))
        return 1000.0 / 690.0;

    if (host.endsWith("play.google.com"))
        return 1.0;

    if (host.endsWith("youtube.com"))
    {
        if (path.startsWith("/shorts"))
            return 16.0 / 9.0;
        else
            return 9.0 / 16.0;
    }

    return 630.0 / 1200.0;
}

Q_INVOKABLE QString ImageUtils::transformImage(const QString& imgSource, bool horMirror, bool vertMirror, int rotationAngle, const QRect& cutRect) const
{
    qDebug() << "Transform image:" << imgSource << "horMirror:" << horMirror << "vertMirror:" << vertMirror << "rot:" << rotationAngle << "cut:" << cutRect;

    if (!horMirror && !vertMirror && rotationAngle == 0 && cutRect.isEmpty())
    {
        qDebug() << "No transformation";
        return imgSource;
    }

    QImage img = PhotoPicker::loadImage(imgSource);

    if (img.isNull())
    {
        qWarning() << "Cannot load image:" << imgSource;
        return imgSource;
    }

    if (horMirror)
    {
#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0)
        img = img.mirrored(true, false);
#else
        img = img.flipped(Qt::Horizontal);
#endif
    }

    if (vertMirror)
    {
#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0)
        img = img.mirrored(false, true);
#else
        img = img.flipped(Qt::Vertical);
#endif
    }

    if (rotationAngle != 0)
        img = img.transformed(QTransform().rotate(rotationAngle));

    if (!cutRect.isEmpty())
        img = img.copy(cutRect);

    auto* imgProvider = SharedImageProvider::getProvider(SharedImageProvider::SHARED_IMAGE);

    if (imgSource.startsWith("image://"))
        imgProvider->removeImage(imgSource);

    const QString newSource = imgProvider->addImage(img);
    qDebug() << "New image source:" << newSource;
    return newSource;
}

struct ColorInfo
{
    int mRed = 0;
    int mGreen = 0;
    int mBlue = 0;
    int mCount = 0;
};

QColor ImageUtils::getDominantColor(const QImage& img, QRect cutRect, int stepSize)
{
    static constexpr int COLOR_MASK = 0x00e0;

    if (cutRect.isNull())
        cutRect = img.rect();

    qDebug() << "Get dominant color, img size:" << img.size() << "cut:" << cutRect;
    std::unordered_map<QRgb, ColorInfo> colorMap;

    for (int y = cutRect.y(); y < cutRect.y() + cutRect.height(); y += stepSize)
    {
        for (int x = cutRect.x(); x < cutRect.x() + cutRect.width(); x += stepSize)
        {
            const QColor color = img.pixelColor(x,y);
            const int r = color.red();
            const int g = color.green();
            const int b = color.blue();
            const auto keyRgb = qRgb(r & COLOR_MASK, g & COLOR_MASK, b & COLOR_MASK);

            auto& colorInfo = colorMap[keyRgb];
            colorInfo.mCount++;
            colorInfo.mRed += r;
            colorInfo.mGreen += g;
            colorInfo.mBlue += b;
        }
    }

    qDebug() << "Color map size:" << colorMap.size();
    QRgb dominantRgb = 0;
    int maxCount = 0;

    for (const auto& [rgb, colorInfo] : colorMap)
    {
        if (colorInfo.mCount > maxCount)
        {
            maxCount = colorInfo.mCount;
            dominantRgb = qRgb(colorInfo.mRed / maxCount, colorInfo.mGreen / maxCount, colorInfo.mBlue / maxCount);
        }
    }

    const QColor dominantColor(dominantRgb);
    qDebug() << "Dominant color:" << dominantColor;
    return dominantColor;
}

}
