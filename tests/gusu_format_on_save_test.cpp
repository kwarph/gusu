// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Save-on-format: the C++ editor saves, asks the language service, applies the answer and
// saves the formatted buffer once more.

#include "SuLanguageIds.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorSettings.h"
#include "SuFileTypeRegistry.h"
#include "SuLanguageService.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QFile>
#include <QSettings>
#include <QTextStream>
#include <QTemporaryDir>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
#include <QcwWindow.h>

#include <memory>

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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

class FakeLanguageService : public SuLanguageService
{
public:
    QString serviceName() const override
    {
        return QStringLiteral("format-on-save");
    }
    bool isAvailable() const override
    {
        return true;
    }
    QString statusText() const override
    {
        return {};
    }
    void ensureDocumentOpen(const QString& path, const QString&, int) override
    {
        lastPath = path;
    }
    void didChange(const QString& path, const QString&, int) override
    {
        lastPath = path;
    }
    void didSave(const QString& path) override
    {
        lastPath = path;
    }
    void didClose(const QString& path) override
    {
        lastPath = path;
    }
    quint64 requestHover(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestDefinition(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestDocumentSymbols(const QString&) override
    {
        return 0;
    }
    quint64 requestCompletion(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestReferences(const QString&, const SuTextPosition&, bool) override
    {
        return 0;
    }
    quint64 requestRename(const QString&, const SuTextPosition&, const QString&) override
    {
        return 0;
    }
    quint64 requestFormatting(const QString& path) override
    {
        ++formattingRequests;
        lastPath = path;
        formattingToken = nextToken++;
        return formattingToken;
    }
    quint64 requestRangeFormatting(const QString& path, const SuRange&) override
    {
        return requestFormatting(path);
    }

    quint64 requestCodeActions(const QString&, const SuRange&) override
    {
        return 0;
    }

    QString lastPath;
    quint64 formattingToken { 0 };
    quint64 nextToken { 1 };
    int formattingRequests { 0 };
};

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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-format-on-save-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/editor"));
        settings.setValue(QStringLiteral("gusu/editor/cpp/formatOnSave"), true);
        settings.sync();
    }

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsgenericeditor.so")),
          QStringLiteral("the generic editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgscppeditor.so")),
          QStringLiteral("the C++ editor plugin loads"));

    auto* languageService = new FakeLanguageService;
    SuServices::add<SuLanguageService>(QString { SuLanguageIds::Cpp },
                                       std::unique_ptr<SuLanguageService> { languageService });
    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start"));
    check(SuServices::get<SuLanguageService>(QString { SuLanguageIds::Cpp }) != nullptr,
          QStringLiteral("the fake language service is registered"));
    check(SuServices::get<SuEditorService>() != nullptr, QStringLiteral("the editor service is reachable"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString sourcePath = directory.path() + QStringLiteral("/main.cpp");
    const QByteArray before { "int main(){return 0;}\n" };
    const QByteArray after { "int main()\n{\n    return 0;\n}\n" };
    check(writeFile(sourcePath, before), QStringLiteral("the unformatted fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("format-on-save-test"));
    window.setupUi();
    auto* editorService = SuServices::get<SuEditorService>();
    SuEditor* editor = editorService->openFile(&window, sourcePath);
    check(editor != nullptr, QStringLiteral("the C++ editor opens"));
    if (!editor)
    {
        return 1;
    }

    QString saveError;
    check(editor->saveDocument(&saveError), QStringLiteral("the first save succeeds"));
    check(languageService->formattingRequests == 1, QStringLiteral("save requests formatting"));
    check(languageService->formattingToken != 0, QStringLiteral("the formatting request has a token"));

    SuTextEdit replacement;
    replacement.range.start = { 0, 0 };
    replacement.range.end = { 1, 0 };
    replacement.replacement = QString::fromUtf8(after);
    emit languageService->formattingReady(languageService->formattingToken, { replacement });

    QFile file { sourcePath };
    check(file.open(QIODevice::ReadOnly), QStringLiteral("the saved file can be read"));
    check(file.readAll() == after, QStringLiteral("the formatted buffer is saved again"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/editor"));
        settings.sync();
    }

    return failures == 0 ? 0 : 1;
}
