// Copyright (C) 2024 Michel de Boer
// License: GPLv3
#include "video_utils.h"
#include "file_utils.h"
#include "jni_callback.h"
#include "post_utils.h"
#include "temp_file_holder.h"
#include <sky_tools/app_definitions.h>

namespace Skywalker {

VideoUtils::VideoUtils(QObject* parent) :
    QObject(parent)
{
    auto& jniCallbackListener = JNICallbackListener::getInstance();

    connect(&jniCallbackListener, &JNICallbackListener::videoTranscodingOk,
            this, [this](QString inputFileName, FileSignal::SharedPtr outputFile, int outputWidth, int outputHeight, qint64 durationMs){
                handleTranscodingOk(inputFileName, outputFile, outputWidth, outputHeight, durationMs);
            });

    connect(&jniCallbackListener, &JNICallbackListener::videoTranscodingFailed,
            this, [this](QString inputFileName, FileSignal::SharedPtr outputFile, QString error){
                handleTranscodingFailed(inputFileName, outputFile, error);
            });
}

void VideoUtils::setTranscoding(bool transcoding)
{
    if (transcoding != mTranscoding)
    {
        mTranscoding = transcoding;
        emit transcodingChanged();
    }
}

bool VideoUtils::transcodeVideo(const QString& inputFileName, int height, int startMs, int endMs, bool removeAudio)
{
    qDebug() << "Transcode video:" << inputFileName;

    if (mTranscoding)
    {
        qWarning() << "Transcoding still in progress";
        return false;
    }

    std::unique_ptr<QTemporaryFile> outputFile = FileUtils::makeTempFile("mp4", true);

    if (!outputFile)
    {
        qWarning() << "Cannot create tmp file";
        return false;
    }

    const QString outputFileName = outputFile->fileName();
    outputFile = nullptr;

#if defined(Q_OS_ANDROID)
    if (!QNativeInterface::QAndroidApplication::isActivityContext())
    {
        qWarning() << "Cannot find Android activity";
        return false;
    }

    QJniObject activity = QNativeInterface::QAndroidApplication::context();
    QJniObject jsInputFileName = QJniObject::fromString(inputFileName);
    QJniObject jsOutputFileName = QJniObject::fromString(outputFileName);
    jint jiHeight = height;
    jint jiStartMs = startMs;
    jint jiEndMs = endMs;
    jboolean jbRemoveAudio = removeAudio;

    const auto success = activity.callMethod<jboolean>(
        "transcodeVideo",
        "(Ljava/lang/String;Ljava/lang/String;IIIZ)Z",
        jsInputFileName.object<jstring>(),
        jsOutputFileName.object<jstring>(),
        jiHeight, jiStartMs, jiEndMs, jbRemoveAudio);

    setTranscoding(true);
    mTranscodingFileName = inputFileName;

    if (!success)
    {
        qDebug() << "Cannot transcode video";
        QFile::copy(inputFileName, outputFileName);
        handleTranscodingOk(inputFileName, std::make_shared<FileSignal>(outputFileName), -1, -1, -1);
    }
#else
    Q_UNUSED(height)
    Q_UNUSED(startMs)
    Q_UNUSED(endMs)
    Q_UNUSED(removeAudio)
    qDebug() << "Transcoding not supported";
    setTranscoding(true);
    mTranscodingFileName = inputFileName;
    QFile::copy(inputFileName, outputFileName);
    handleTranscodingOk(inputFileName, std::make_shared<FileSignal>(outputFileName), -1, -1, -1);
#endif
    return true;
}

void VideoUtils::handleTranscodingOk(const QString& inputFileName, FileSignal::SharedPtr outputFile, int outputWidth, int outputHeight, qint64 durationMs)
{
    if (inputFileName != mTranscodingFileName)
    {
        qDebug() << "Not for this instance:" << inputFileName << "transcoding:" << mTranscodingFileName;
        return;
    }

    qDebug() << "Transcoding ok:" << inputFileName;
    setTranscoding(false);
    mTranscodingFileName.clear();
    outputFile->setHandled(true);
    TempFileHolder::instance().put(outputFile->getFileName());
    emit transcodingOk(inputFileName, outputFile->getFileName(), outputWidth, outputHeight, durationMs);
}

void VideoUtils::handleTranscodingFailed(const QString& inputFileName, FileSignal::SharedPtr outputFile, const QString& error)
{
    if (inputFileName != mTranscodingFileName)
    {
        qDebug() << "Not for this instance:" << inputFileName << "transcoding:" << mTranscodingFileName;
        return;
    }

    qWarning() << "Transcoding failed:" << inputFileName << error;
    setTranscoding(false);
    mTranscodingFileName.clear();
    outputFile->setHandled(true);
    QFile::remove(outputFile->getFileName());
    emit transcodingFailed(inputFileName, error);
}

static QString createVideoFileName(QString extension)
{
    return QString("SKYWALKER_%1.%2").arg(FileUtils::createDateTimeName(), extension);
}

QString VideoUtils::getVideoFileNameForGallery(const QString& extension)
{
    const QString moviesPath = FileUtils::getMoviesPath(AppDefinitions::APP_NAME);

    if (moviesPath.isEmpty())
    {
        qWarning() << "No location to save video";
        return {};
    }

    const QString outputFileName = QString("%1/%2").arg(moviesPath, createVideoFileName(extension));
    return outputFileName;
}

void VideoUtils::copyVideoToGallery(const QString& fileName)
{
    if (!FileUtils::checkWriteMediaPermission())
    {
        emit copyVideoFailed(tr("No permission to save video"));
        return;
    }

    const QFileInfo fileInfo(fileName);
    const QString outputFileName = getVideoFileNameForGallery(fileInfo.suffix());

    if (outputFileName.isEmpty())
    {
        emit copyVideoFailed(tr("Cannot save to gallery"));
        return;
    }

    qDebug() << "Copy" << fileName << "to" << outputFileName;

    QFile inputFile(fileName);
    if (!inputFile.open(QFile::ReadOnly))
    {
        emit copyVideoFailed(tr("Failed read video"));
        return;
    }

    QFile outputFile(outputFileName);
    if (!outputFile.open(QFile::WriteOnly))
    {
        emit copyVideoFailed(tr("Failed write video"));
        return;
    }

    if (outputFile.write(inputFile.readAll()) < 0)
    {
        emit copyVideoFailed(tr("Failed to copy video to gallery"));
        return;
    }

    outputFile.flush();
    outputFile.close();
    indexGalleryFile(outputFileName);
    emit copyVideoOk();
}

void VideoUtils::indexGalleryFile(const QString& fileName)
{
    qDebug() << "Index:" << fileName;
    FileUtils::scanMediaFile(fileName);
}

void VideoUtils::dropVideo(const QString& source)
{
    PostUtils::dropVideo(source);
}

bool VideoUtils::isTempVideoSource(const QString& source) const
{
    if (!source.startsWith("file://"))
        return false;

    QFileInfo info(source.sliced(7));
    return info.suffix() == "mp4" && info.baseName().startsWith(TempFileHolder::namePrefix());
}

bool VideoUtils::videoSourceExists(const QString& source) const
{
    return source.startsWith("file://") && QFile::exists(source.sliced(7));
}

VideoHandle* VideoUtils::getVideoFromCache(const QString& link)
{
    auto* handle = VideoCache::instance().getVideo(link);
    handle->setParent(this);
    return handle;
}

VideoHandle* VideoUtils::cacheVideo(const QString& link, const QString& fileName)
{
    auto* handle = VideoCache::instance().putVideo(link, fileName);
    handle->setParent(this);
    return handle;
}

}
