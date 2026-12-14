// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "cached_image_provider.h"
#include "font_downloader.h"
#include "http1_network_access_manager.h"
#include "shared_image_provider.h"
#include "temp_file_holder.h"
#include <sky_tools/app_definitions.h>
#include <QFont>
#include <QGuiApplication>
#include <QImageReader>
#include <QImageWriter>
#include <QQmlApplicationEngine>
#include <QtWebView>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <QQuickWebEngineProfile>
#include <QStyleHints>
#endif

using namespace Qt::Literals::StringLiterals;

#ifdef DEBUG
extern "C" const char* __lsan_default_options()
{
    return LEAK_SUPPRESSIONS;
}
extern "C" const char* __asan_default_options()
{
    return ASAN_SUPPRESSIONS;
}
#endif

#ifdef Q_OS_ANDROID
// HACK
// Google Play dashboard often shows ANR issues with accessibility in the stacktrace.
// Disable till we properly add accessibility.
// It disables all accessibility features. Copied from the following file
// and modified to always return false:
// c:\Qt6\6.10.1\Src\qtbase\src\plugins\platforms\android\qandroidplatformintegration.cpp
extern "C" {
    JNIEXPORT bool JNICALL
    Java_org_qtproject_qt_android_QtNativeAccessibility_accessibilitySupported(JNIEnv *, jobject)
    {
        qInfo() << "Disable accessibility";
        return false;
    }
}
#endif

int main(int argc, char *argv[])
{
    qSetMessagePattern("%{time HH:mm:ss.zzz} %{type} %{function}'%{line} %{message}");
    QtWebView::initialize();

#ifdef DEBUG
    qputenv("QSG_INFO", "1");
    //qputenv("QSG_RENDER_TIMING", "1");
    //qputenv("QSG_VISUALIZE", "batches"); // batches, overdraw, clip, changes
#endif

#ifdef QT_NO_DEBUG_OUTPUT
    QLoggingCategory::setFilterRules("qml*.debug=false");
#endif

// Skywalker::SkyApplication caused a crash in FullWebTile.qml
// #ifdef DEBUG
//     Skywalker::SkyApplication app(argc, argv);
// #else
//     QGuiApplication app(argc, argv);
// #endif

    QGuiApplication app(argc, argv);
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    // The Qt default of 3 lines per wheel notch is slow. SKYWALKER_WHEEL_LINES overrides it.
    app.styleHints()->setWheelScrollLines(qEnvironmentVariableIntValue("SKYWALKER_WHEEL_LINES", nullptr) > 0 ?
        qEnvironmentVariableIntValue("SKYWALKER_WHEEL_LINES") : 3);
#endif

    app.setOrganizationName(Skywalker::AppDefinitions::APP_NAME);
    app.setApplicationName(Skywalker::AppDefinitions::APP_NAME);

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    // Make web tile storage non-persistent, so all data created by a tile
    // is cleanup when the tile gets destroyed.
    auto* profile = QQuickWebEngineProfile::defaultProfile();
    profile->setOffTheRecord(true);
#endif

    Skywalker::TempFileHolder::init();
    Skywalker::FontDownloader::initAppFonts();
    qInfo() << "Image reader supported:" << QImageReader::supportedImageFormats();
    qInfo() << "Image writer supported:" << QImageWriter::supportedImageFormats();

    QQmlApplicationEngine engine;

    auto* providerId = Skywalker::SharedImageProvider::SHARED_IMAGE;
    engine.addImageProvider(providerId, Skywalker::SharedImageProvider::getProvider(providerId));
    providerId = Skywalker::CachedImageProvider::AVATAR;
    engine.addImageProvider(providerId, Skywalker::CachedImageProvider::getProvider(providerId));
    providerId = Skywalker::CachedImageProvider::THUMB_IMG;
    engine.addImageProvider(providerId, Skywalker::CachedImageProvider::getProvider(providerId));

    // Some image servers don't support HTTP/2
    auto namFactory = std::make_unique<Skywalker::Http1NetworkAccessManagerFactory>();
    engine.setNetworkAccessManagerFactory(namFactory.get());

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
        &app, []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

    const QUrl url(u"qrc:/skywalker/qml/Main.qml"_s);
    engine.load(url);

#ifdef Q_OS_ANDROID
    QNativeInterface::QAndroidApplication::hideSplashScreen(200);
#endif

    return app.exec();
}
