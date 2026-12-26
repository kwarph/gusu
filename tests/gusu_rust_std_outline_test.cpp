// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// A rust-src file with nightly-only syntax: tree-sitter's root becomes an ERROR node, but the
// Outline must still expose the items it can see. Skipped (77) when rust-src is not installed.

#include "TestPluginPaths.h"
#include "SuDocumentSyntax.h"
#include "SuEditorService.h"
#include "SuOutlineProxyModel.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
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

bool load(const QString& fileName)
{
    return loadGusuTestPlugin(QDir { QStringLiteral(GUSU_PLUGIN_DIR) }.filePath(fileName));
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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-std-outline-test"));

    if (QStandardPaths::findExecutable(QStringLiteral("rustc")).isEmpty())
    {
        QTextStream { stdout } << "skip: rustc is not installed\n";
        return 77;
    }

    QProcess rustc;
    rustc.start(QStringLiteral("rustc"), { QStringLiteral("--print"), QStringLiteral("sysroot") });
    if (!rustc.waitForFinished(10000) || rustc.exitCode() != 0)
    {
        QTextStream { stdout } << "skip: rustc --print sysroot failed\n";
        return 77;
    }
    const QString sysroot = QString::fromUtf8(rustc.readAllStandardOutput()).trimmed();
    const QString marker =
        sysroot + QStringLiteral("/lib/rustlib/src/rust/library/core/src/marker.rs");
    if (!QFileInfo::exists(marker))
    {
        QTextStream { stdout } << "skip: rust-src is not installed (" << marker << ")\n";
        return 77;
    }

    check(load(QStringLiteral("gsgenericeditor")), QStringLiteral("the generic editor loads"));
    check(load(QStringLiteral("gseditorservice")), QStringLiteral("the editor service loads"));
    check(load(QStringLiteral("gsrusteditor")), QStringLiteral("the Rust editor loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start: %1").arg(error));

    TestWindow window;
    window.setId(QStringLiteral("rust-std-outline-test"));
    window.setupUi();
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(&window, marker) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("marker.rs opens in the Rust editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(textEditor->documentSyntax() != nullptr && textEditor->documentSyntax()->isAvailable(),
          QStringLiteral("marker.rs has a syntax session"));

    auto* outline = textEditor->outlineModel();
    check(outline != nullptr, QStringLiteral("marker.rs has an Outline model"));
    if (outline)
    {
        outline->setActive(true);
        check(outline->rowCount() > 0,
              QStringLiteral("the Outline is not empty when the parse tree root is an ERROR node"));

        bool sawPhantomData = false;
        for (int row = 0; row < outline->rowCount(); ++row)
        {
            if (outline->index(row, 0).data(Qt::DisplayRole).toString() == QStringLiteral("PhantomData"))
            {
                sawPhantomData = true;
            }
        }
        check(sawPhantomData, QStringLiteral("items recovered from the ERROR tree reach the Outline"));
    }

    return failures == 0 ? 0 : 1;
}
