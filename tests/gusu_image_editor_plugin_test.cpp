// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Image editor plugin: image suffix claims, editor creation in the editor area and the shared
// SuImageViewer widget.

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuImageViewer.h"
#include "SuServices.h"

#include <QApplication>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTextStream>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
#include <QcwWindow.h>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgseditorservice.so")),
          QStringLiteral("the editor service loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsimageeditor.so")),
          QStringLiteral("the image editor plugin loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start"));

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/photo.png")) == QStringLiteral("image"),
          QStringLiteral("PNG files are claimed by the image type"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/photo.JPEG")) == QStringLiteral("image"),
          QStringLiteral("image suffix matching is case-insensitive"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/photo.txt")) != QStringLiteral("image"),
          QStringLiteral("non-image files are not claimed by the image type"));
    check(registry->editorForPath(QStringLiteral("/tmp/photo.webp")) ==
              QString::fromLatin1(SuEditorViewTypes::ImageEditor),
          QStringLiteral("images map to the image editor view type"));
    check(!registry->textEditorTypes().contains(QString::fromLatin1(SuEditorViewTypes::ImageEditor)),
          QStringLiteral("the image viewer is excluded from the generic text Open With candidates"));
    check(QString::fromLatin1(SuEditorViewTypes::ImageEditor) == QStringLiteral("gusu.SuImageEditor"),
          QStringLiteral("the image editor view type id stays stable for saved sessions"));

    QTemporaryDir directory;
    const QString path = directory.path() + QStringLiteral("/photo.png");
    QImage image { 96, 64, QImage::Format_RGB32 };
    image.fill(Qt::red);
    check(image.save(path), QStringLiteral("the image fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("image-editor-plugin-test"));
    window.setupUi();
    window.resize(800, 600);
    window.show();
    QCoreApplication::processEvents();

    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(&window, path) : nullptr;
    check(editor != nullptr, QStringLiteral("opening an image creates an editor tab"));
    if (editor)
    {
        check(editor->filePath() == path, QStringLiteral("the image editor keeps the opened path"));
        check(editor->windowTitle() == QStringLiteral("photo.png"),
              QStringLiteral("the image tab is titled with the file name"));
        check(!editor->isModified() && editor->isReadOnly(), QStringLiteral("the image editor is read-only"));
        auto* viewer = editor->findChild<SuImageViewer*>();
        check(viewer != nullptr && viewer->hasImage() && viewer->imagePath() == path &&
                  viewer->imageSize() == QSize { 96, 64 },
              QStringLiteral("the image editor shows the image with the generic viewer"));
        check(viewer != nullptr && viewer->errorString().isEmpty(), QStringLiteral("the image loads without an error"));
    }

    return failures == 0 ? 0 : 1;
}
