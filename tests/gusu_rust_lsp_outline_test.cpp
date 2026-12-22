// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Rust Outline prefers rust-analyzer document symbols: the semantic answer must arrive and keep
// the ordinary function. Skipped (77) when rust-analyzer or cargo is missing.

#include "SuDocument.h"
#include "SuEditorService.h"
#include "SuLspOutlineModel.h"
#include "SuOutlineProxyModel.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTextCursor>
#include <QTemporaryDir>
#include <QTextStream>

#include <functional>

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

bool load(const QString& fileName)
{
    return QcwPluginLoader::loadPlugin(QDir { QStringLiteral(GUSU_PLUGIN_DIR) }.filePath(fileName));
}

bool waitFor(const std::function<bool()>& condition, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

bool writeFile(const QString& path, const QByteArray& content)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(content) == content.size();
}

bool rustAnalyzerUsable()
{
    const QString analyzer = QStandardPaths::findExecutable(QStringLiteral("rust-analyzer"));
    if (analyzer.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("cargo")).isEmpty())
    {
        return false;
    }
    QProcess process;
    process.start(analyzer, { QStringLiteral("--version") });
    if (!process.waitForStarted(3000) || !process.waitForFinished(3000))
    {
        process.kill();
        process.waitForFinished(1000);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-lsp-outline-test"));

    if (!rustAnalyzerUsable())
    {
        QTextStream { stdout } << "skip: rust-analyzer or cargo is not installed\n";
        return 77;
    }

    check(load(QStringLiteral("libgsgenericeditor.so")), QStringLiteral("the generic editor loads"));
    check(load(QStringLiteral("libgseditorservice.so")), QStringLiteral("the editor service loads"));
    check(load(QStringLiteral("libgsrusteditor.so")), QStringLiteral("the Rust editor loads"));
    check(load(QStringLiteral("libgsrustanalyzer.so")), QStringLiteral("rust-analyzer loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start: %1").arg(error));

    QTemporaryDir project;
    const QString root = project.path();
    check(writeFile(root + QStringLiteral("/Cargo.toml"),
                    "[package]\nname = \"outline-test\"\nversion = \"0.1.0\"\nedition = \"2021\"\n"),
          QStringLiteral("the Cargo manifest is written"));
    const QString source =
        "macro_rules! make_fn {\n"
        "    () => {\n"
        "        pub fn generated_by_macro() {}\n"
        "    };\n"
        "}\n"
        "\n"
        "make_fn!();\n"
        "\n"
        "pub fn ordinary() {}\n";
    const QString path = root + QStringLiteral("/src/lib.rs");
    check(writeFile(path, source.toUtf8()), QStringLiteral("the Rust fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("rust-lsp-outline-test"));
    window.setupUi();
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(&window, path) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("the Rust file opens"));
    if (!textEditor)
    {
        return 1;
    }

    auto* outline = textEditor->outlineModel();
    check(outline != nullptr, QStringLiteral("the Rust file has an Outline model"));
    if (outline)
    {
        outline->setActive(true);
        outline->refresh();

        const auto hasRow = [outline](const QString& name)
        {
            for (int row = 0; row < outline->rowCount(); ++row)
            {
                if (outline->index(row, 0).data(Qt::DisplayRole).toString() == name)
                {
                    return true;
                }
            }
            return false;
        };

        check(waitFor([&hasRow]() { return hasRow(QStringLiteral("ordinary")); }, 20000),
              QStringLiteral("the syntax fallback shows the ordinary function"));

        auto* source = qobject_cast<SuLspOutlineModel*>(outline->sourceModel());
        check(source != nullptr, QStringLiteral("the Outline proxy wraps the LSP outline model"));
        if (source)
        {
            check(waitFor([source]() { return source->usesSemanticSymbols(); }, 30000),
                  QStringLiteral("rust-analyzer's document symbols replace the syntax rows"));
            check(hasRow(QStringLiteral("ordinary")),
                  QStringLiteral("the semantic answer keeps the ordinary function"));

            // An edit that does not change the symbol tree must not flash back to syntax rows;
            // the new answer has the same fingerprint and is skipped, so semantic rows stay.
            QTextCursor cursor { textEditor->document() };
            cursor.movePosition(QTextCursor::End);
            cursor.insertText(QStringLiteral("\n// edited\n"));
            check(waitFor([source]() { return source->usesSemanticSymbols(); }, 5000),
                  QStringLiteral("editing a body keeps the semantic Outline rows"));
        }
    }

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
