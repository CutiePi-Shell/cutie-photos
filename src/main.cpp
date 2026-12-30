#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>

#include "photoeditor.h"
#include "photomodel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("cutie-photos"));
    app.setOrganizationName(QStringLiteral("Cutie"));

    PhotoModel photoModel;
    PhotoEditor photoEditor;

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("editor"), new EditorImageProvider(&photoEditor));
    engine.rootContext()->setContextProperty(QStringLiteral("photoModel"), &photoModel);
    engine.rootContext()->setContextProperty(QStringLiteral("photoEditor"), &photoEditor);

    const QUrl url(QStringLiteral("qrc:/main.qml"));
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreated, &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl)
                QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);

    engine.load(url);
    return app.exec();
}
