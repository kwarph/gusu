// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The gsdiffview plugin: service registration, the view creator, multi-instance tabs, file
// loading and the Compare Files command metadata.

#include "SuDiffModel.h"
#include "SuDiffService.h"
#include "SuDiffView.h"
#include "SuDiffViewTypes.h"
#include "SuEditorTheme.h"
#include "SuPlainTextViewer.h"
#include "SuServices.h"
#include "SuWindow.h"
#include "SuWindowActionIds.h"

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextLayout>
#include <QTextStream>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>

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

SuDiffSide textSide(const QString& label, const QString& text)
{
    SuDiffSide side;
    side.label = label;
    side.text = text;
    return side;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-diffview-plugin-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgsdiffview.so")),
          QStringLiteral("the diffview plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the diff service starts: %1").arg(error));
    auto* service = SuServices::get<SuDiffService>();
    check(service != nullptr, QStringLiteral("the diff service is reachable"));

    SuWindow window;
    window.setId(QStringLiteral("diffview-plugin-test"));
    window.setupUi();
    QCoreApplication::processEvents();

    check(window.commandAction(QString(SuWindowActionIds::CompareWith)) != nullptr,
          QStringLiteral("the window registers Compare Files"));
    check(window.isCommandEnabled(QString(SuWindowActionIds::CompareWith)),
          QStringLiteral("Compare Files is enabled when the diff service is available"));

    if (!service || !window.sharedFolder())
    {
        SuServices::shutdown();
        return 1;
    }

    QcwTabFolder* folder = window.sharedFolder();
    check(service->showDiff(&window, textSide(QStringLiteral("left"), QStringLiteral("a\nb\n")),
                            textSide(QStringLiteral("right"), QStringLiteral("a\nB\n")), QStringLiteral("First diff")),
          QStringLiteral("the service opens a diff from text snapshots"));
    check(folder->count() == 1, QStringLiteral("the diff is a tab in the shared folder"));
    auto* first = qobject_cast<SuDiffView*>(folder->currentWidget());
    check(first != nullptr, QStringLiteral("the tab holds a SuDiffView"));
    if (first)
    {
        check(first->model() && first->model()->rows().size() == 2 &&
                  first->model()->rows().at(1).kind == SuDiffRowKind::Changed,
              QStringLiteral("the view model compares the snapshots"));
        auto* leftLabel = first->findChild<QLabel*>(QStringLiteral("diffLeftLabel"));
        check(leftLabel && leftLabel->text() == QStringLiteral("left"),
              QStringLiteral("the diff shows the side labels"));
        check(first->windowTitle() == QStringLiteral("First diff"),
              QStringLiteral("the requested title names the tab: %1").arg(first->windowTitle()));
    }

    check(service->showDiff(&window, textSide(QStringLiteral("one"), QStringLiteral("x")),
                            textSide(QStringLiteral("two"), QStringLiteral("y"))),
          QStringLiteral("a second comparison opens"));
    check(folder->count() == 2, QStringLiteral("the view type is not a window singleton"));

    QTemporaryDir directory;
    check(directory.isValid(), QStringLiteral("a temporary directory is available"));
    const QString leftPath = directory.path() + QStringLiteral("/left.txt");
    const QString rightPath = directory.path() + QStringLiteral("/right.txt");
    check(writeFile(leftPath, QByteArray { "alpha\r\nbeta\r\n" }), QStringLiteral("the left file is written"));
    check(writeFile(rightPath, QByteArray { "alpha\ngamma\n" }), QStringLiteral("the right file is written"));

    SuDiffSide left;
    left.path = leftPath;
    left.label = QStringLiteral("left.txt");
    SuDiffSide right;
    right.path = rightPath;
    right.label = QStringLiteral("right.txt");
    check(service->showDiff(&window, left, right), QStringLiteral("the service reads plain files"));
    check(folder->count() == 3, QStringLiteral("the file comparison opens a third tab"));
    auto* fileView = qobject_cast<SuDiffView*>(folder->currentWidget());
    check(fileView && fileView->model() && fileView->model()->leftText() == QStringLiteral("alpha\nbeta\n") &&
              fileView->model()->rightText() == QStringLiteral("alpha\ngamma\n"),
          QStringLiteral("the file loader normalizes CRLF"));

    check(writeFile(rightPath, QByteArray { "alpha\nDelta\n" }), QStringLiteral("the right file changes"));
    if (fileView)
    {
        fileView->refresh();
        check(fileView->model() && fileView->model()->rightText() == QStringLiteral("alpha\nDelta\n"),
              QStringLiteral("Refresh re-reads the file sides"));
    }

    SuDiffSide missing;
    missing.path = directory.path() + QStringLiteral("/missing.txt");
    const int tabs = folder->count();
    check(!service->showDiff(&window, missing, right), QStringLiteral("a missing file is refused"));
    check(folder->count() == tabs, QStringLiteral("a refused comparison creates no tab"));

    // A C++ file is coloured by the editor plugin that owns the suffix, even though the diff
    // service, not the editor, produced the view.
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgscppeditor.so")),
          QStringLiteral("the C++ editor plugin loads for the suffix mapping"));
    const QString cppLeftPath = directory.path() + QStringLiteral("/alpha.cpp");
    const QString cppRightPath = directory.path() + QStringLiteral("/beta.cpp");
    check(writeFile(cppLeftPath, QByteArray { "int alpha = 1;\n" }), QStringLiteral("the C++ left file is written"));
    check(writeFile(cppRightPath, QByteArray { "int alpha = 2;\n" }), QStringLiteral("the C++ right file is written"));
    SuDiffSide cppLeft;
    cppLeft.path = cppLeftPath;
    cppLeft.label = QStringLiteral("alpha.cpp");
    SuDiffSide cppRight;
    cppRight.path = cppRightPath;
    cppRight.label = QStringLiteral("beta.cpp");
    check(service->showDiff(&window, cppLeft, cppRight), QStringLiteral("the C++ comparison opens"));
    auto* cppView = qobject_cast<SuDiffView*>(folder->currentWidget());
    auto* cppLeftPane = cppView ? cppView->findChild<SuPlainTextViewer*>(QStringLiteral("diffLeftPane")) : nullptr;
    auto* cppRightPane = cppView ? cppView->findChild<SuPlainTextViewer*>(QStringLiteral("diffRightPane")) : nullptr;
    const SuEditorTheme theme = SuEditorTheme::fromPalette(cppLeftPane ? cppLeftPane->palette() : window.palette());
    const auto hasTypeColor = [&theme](SuPlainTextViewer* pane)
    {
        if (!pane)
        {
            return false;
        }
        const QTextBlock block = pane->document()->findBlockByNumber(0);
        if (!block.isValid() || !block.layout())
        {
            return false;
        }
        for (const QTextLayout::FormatRange& range : block.layout()->formats())
        {
            if (range.start == 0 && range.length == 3 &&
                range.format.foreground().color() == theme.color(SuHighlightRole::Type))
            {
                return true;
            }
        }
        return false;
    };
    check(hasTypeColor(cppLeftPane) && hasTypeColor(cppRightPane),
          QStringLiteral("the generic diff colours C++ snapshots through the editor provider"));

    SuServices::shutdown();
    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
