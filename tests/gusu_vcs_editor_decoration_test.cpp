// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The generic editor decoration API and the VCS editor adapter.

#include "TestPluginPaths.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorTopics.h"
#include "SuServices.h"
#include "SuPlainTextViewer.h"
#include "SuTextEditor.h"
#include "SuVcsEditorDecoration.h"
#include "SuVcsService.h"
#include "SuVcsStatusColors.h"

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QPlainTextEdit>
#include <QThread>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLabel>
#include <QPalette>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>
#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

#include <functional>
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

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};

bool waitUntil(const std::function<bool()>& predicate, int timeoutMs = 8000)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!predicate())
    {
        if (elapsed.elapsed() > timeoutMs)
        {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QThread::msleep(5);
    }
    return true;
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

class FakeVcsService : public SuVcsService
{
public:
    explicit FakeVcsService(QObject* parent = nullptr) :
        SuVcsService { parent }
    {
    }
    
    QString serviceName() const override
    {
        return QString { "FakeVcsService" };
    }

    QList<SuVcsRepository> repositories() const override
    {
        return {};
    }

    QList<SuVcsRepositoryStatus> repositoryStatuses() const override
    {
        return {};
    }

    bool statusForPath(const QString& absolutePath, SuVcsFileStatus* status, QString* repositoryRoot) const override
    {
        const QString cleaned = QDir::cleanPath(QFileInfo { absolutePath }.absoluteFilePath());
        if (!mFiles.contains(cleaned))
        {
            return false;
        }
        if (status)
        {
            *status = mFiles.value(cleaned);
        }
        if (repositoryRoot)
        {
            *repositoryRoot = QStringLiteral("/tmp/vcs-editor-decoration");
        }
        return true;
    }

    QString lastError() const override
    {
        return {};
    }

    void requestDiscovery() override
    {
    }

    void requestRefresh(const QString& path) override
    {
        refreshedPaths.append(path);
    }

    void requestRefreshAll() override
    {
    }

    quint64 requestFileContent(const SuVcsContentRequest& request) override
    {
        contentRequests.append(request);
        lastContentRequest = request;
        lastContentId = ++counter;
        return lastContentId;
    }

    void deliverHead(const QString& text, bool exists = true)
    {
        SuVcsFileContent content;
        content.id = lastContentId;
        content.root = lastContentRequest.root;
        content.path = lastContentRequest.path;
        content.revision = SuVcsRevision::Head;
        content.exists = exists;
        content.text = text;
        emit fileContentReady(content);
    }

    quint64 requestStage(const QString&, const QStringList&) override
    {
        return 0;
    }

    quint64 requestUnstage(const QString&, const QStringList&) override
    {
        return 0;
    }

    quint64 requestRevert(const QString&, const QStringList&) override
    {
        return 0;
    }

    quint64 requestLog(const SuVcsLogRequest&) override
    {
        return 0;
    }

    quint64 requestCommitFiles(const SuVcsCommitFilesRequest&) override
    {
        return 0;
    }

    quint64 requestBlame(const SuVcsBlameRequest&) override
    {
        return 0;
    }

    quint64 requestRemote(const SuVcsRemoteRequest&) override
    {
        return 0;
    }

    quint64 requestBranches(const SuVcsBranchListRequest&) override
    {
        return 0;
    }

    quint64 requestBranchSwitch(const SuVcsBranchSwitchRequest&) override
    {
        return 0;
    }

    quint64 requestPick(const SuVcsPickRequest&) override
    {
        return 0;
    }

    quint64 requestCreateTag(const SuVcsTagRequest&) override
    {
        return 0;
    }

    SuVcsPullModeState pullMode(const QString&) const override
    {
        return {};
    }

    bool setPullMode(const QString&, SuVcsPullMode, bool, QString* = nullptr) override
    {
        return false;
    }

    quint64 requestTags(const SuVcsTagListRequest&) override
    {
        return 0;
    }

    quint64 requestDeleteTag(const SuVcsTagDeleteRequest&) override
    {
        return 0;
    }

    quint64 requestPushTag(const SuVcsTagPushRequest&) override
    {
        return 0;
    }

    quint64 requestFetchTags(const SuVcsTagFetchRequest&) override
    {
        return 0;
    }

    quint64 requestIntegration(const SuVcsIntegrationRequest&) override
    {
        return 0;
    }

    quint64 requestMultiStep(const SuVcsMultiStepRequest&) override
    {
        return 0;
    }

    quint64 requestStash(const SuVcsStashRequest&) override
    {
        return 0;
    }

    quint64 requestStashList(const SuVcsStashListRequest&) override
    {
        return 0;
    }

    quint64 requestStashFiles(const SuVcsStashFilesRequest&) override
    {
        return 0;
    }

    quint64 requestCommit(const SuVcsCommitRequest&) override
    {
        return 0;
    }

    quint64 requestApplyHunk(const SuVcsHunkRequest&) override
    {
        return 0;
    }

    quint64 requestResolveConflicts(const QString&, const QStringList&, SuVcsConflictResolution) override
    {
        return 0;
    }

    void setFile(const QString& path, const SuVcsFileStatus& status)
    {
        mFiles.insert(QDir::cleanPath(QFileInfo { path }.absoluteFilePath()), status);
    }

    void clearFile(const QString& path)
    {
        mFiles.remove(QDir::cleanPath(QFileInfo { path }.absoluteFilePath()));
    }

    void publish()
    {
        SuVcsRepositoryStatus status;
        status.root = QStringLiteral("/tmp/vcs-editor-decoration");
        emit repositoryStatusChanged(status);
    }

    QStringList refreshedPaths;
    QHash<QString, SuVcsFileStatus> mFiles;
    QList<SuVcsContentRequest> contentRequests;
    SuVcsContentRequest lastContentRequest;
    quint64 counter { 0 };
    quint64 lastContentId { 0 };
};

SuVcsFileStatus modifiedFile()
{
    SuVcsFileStatus file;
    file.unstaged = SuVcsChangeKind::Modified;
    return file;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-editor-decoration-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsgenericeditor")),
          QStringLiteral("the generic editor plugin loads"));

    SuServices::resetForTesting();
    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the editor service starts: %1").arg(error));
    auto* editorService = SuServices::get<SuEditorService>();
    check(editorService != nullptr, QStringLiteral("the editor service is reachable"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: no temporary directory\n";
        return 1;
    }

    const QString path = QDir { directory.path() }.filePath(QStringLiteral("main.cpp"));
    check(writeFile(path, "int main() {}\n"), QStringLiteral("the editor fixture is written"));

    auto window = std::make_unique<TestWindow>();
    window->setId(QStringLiteral("vcs-editor-decoration-test"));
    window->setupUi();

    FakeVcsService vcs;
    SuVcsFileStatus modified = modifiedFile();
    vcs.setFile(path, modified);
    SuVcsEditorDecoration decoration { &vcs, nullptr };

    SuEditor* editor = editorService->openFile(window.get(), path);
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("the generic plugin creates a text editor"));
    if (!textEditor)
    {
        return 1;
    }

    QcwTabFolder* folder = window->sharedFolder();
    check(folder && folder->count() == 1, QStringLiteral("one editor tab is open"));
    check(editor->windowTitle().contains(QStringLiteral("[M]")),
          QStringLiteral("the modified file shows the [M] badge"));
    check(folder && folder->tabText(0).contains(QStringLiteral("[M]")),
          QStringLiteral("the tab text carries the badge"));
    check(folder && folder->tabToolTip(0).contains(QStringLiteral("VCS:")),
          QStringLiteral("the tab tooltip carries the VCS detail"));
    const QColor modifiedColor = folder ? folder->tabTextColor(0) : QColor();
    check(modifiedColor.isValid() && modifiedColor == SuVcsStatusColors::accent(SuVcsSummaryStatus::Modified),
          QStringLiteral("the modified tab uses the shared VCS accent"));

    // --- Line change bars -----------------------------------------------------------------
    auto* viewer = editor->findChild<SuPlainTextViewer*>();
    check(viewer != nullptr, QStringLiteral("the editor has a text viewer"));
    if (!viewer)
    {
        return 1;
    }
    check(waitUntil(
              [&vcs]()
    {
        return !vcs.contentRequests.isEmpty();
    }),
          QStringLiteral("the adapter asks for HEAD content"));
    check(vcs.lastContentRequest.revision == SuVcsRevision::Head &&
              QDir::cleanPath(vcs.lastContentRequest.path) == QDir::cleanPath(path),
          QStringLiteral("the line bars compare against HEAD"));

    vcs.deliverHead(QStringLiteral("int main() {}\n"));
    check(viewer->lineChangeBars(QStringLiteral("vcs")).isEmpty(),
          QStringLiteral("an unmodified file has no change bars"));

    auto* input = qobject_cast<QPlainTextEdit*>(viewer->inputWidget());
    check(input != nullptr, QStringLiteral("the viewer has a plain text input"));
    const int beforeAppend = vcs.contentRequests.size();
    if (input)
    {
        input->appendPlainText(QStringLiteral("int x;"));
    }
    check(waitUntil(
              [&vcs, beforeAppend]()
    {
        return vcs.contentRequests.size() > beforeAppend;
    }),
          QStringLiteral("an edit schedules a new HEAD comparison"));
    vcs.deliverHead(QStringLiteral("int main() {}\n"));
    QList<SuLineChangeBar> bars = viewer->lineChangeBars(QStringLiteral("vcs"));
    bool firstAddedBar = false;
    for (const SuLineChangeBar& bar : bars)
    {
        firstAddedBar = firstAddedBar || (bar.block == 1 && !bar.deletion &&
                                          bar.color == SuVcsStatusColors::accent(SuVcsSummaryStatus::New));
    }
    check(firstAddedBar, QStringLiteral("an appended line gets an added bar; got %1 bar(s)").arg(bars.size()));

    if (input)
    {
        input->setPlainText(QStringLiteral("int MAIN() {}\nint x;"));
    }
    check(waitUntil(
              [&vcs, beforeAppend]()
    {
        return vcs.contentRequests.size() > beforeAppend + 1;
    }),
          QStringLiteral("replacing a line schedules another comparison"));
    vcs.deliverHead(QStringLiteral("int main() {}\n"));
    bars = viewer->lineChangeBars(QStringLiteral("vcs"));
    bool modifiedBar = false;
    bool addedBar = false;
    for (const SuLineChangeBar& bar : bars)
    {
        modifiedBar = modifiedBar || (bar.block == 0 && !bar.deletion &&
                                      bar.color == SuVcsStatusColors::accent(SuVcsSummaryStatus::Modified));
        addedBar = addedBar ||
                   (bar.block == 1 && !bar.deletion && bar.color == SuVcsStatusColors::accent(SuVcsSummaryStatus::New));
    }
    check(modifiedBar && addedBar, QStringLiteral("modified and added lines use their own bars"));

    if (input)
    {
        input->setPlainText(QStringLiteral("a\nc\n"));
    }
    check(waitUntil(
              [&vcs, beforeAppend]()
    {
        return vcs.contentRequests.size() > beforeAppend + 2;
    }),
          QStringLiteral("removing a line schedules another comparison"));
    vcs.deliverHead(QStringLiteral("a\nb\nc\n"));
    bars = viewer->lineChangeBars(QStringLiteral("vcs"));
    bool deletionBar = false;
    for (const SuLineChangeBar& bar : bars)
    {
        deletionBar =
            deletionBar || (bar.deletion && bar.color == SuVcsStatusColors::accent(SuVcsSummaryStatus::Deleted));
    }
    check(deletionBar, QStringLiteral("a removed line gets a deletion caret"));

    QWidget* statusWidget = textEditor->statusBarWidget();
    auto* decorationLabel =
        statusWidget ? statusWidget->findChild<QLabel*>(QStringLiteral("editorFileDecorationLabel")) : nullptr;
    check(decorationLabel != nullptr, QStringLiteral("the editor has a file decoration status label"));
    check(decorationLabel && decorationLabel->text().contains(QStringLiteral("[M]")),
          QStringLiteral("the status label carries the badge"));
    check(decorationLabel && decorationLabel->toolTip().contains(QStringLiteral("VCS:")),
          QStringLiteral("the status label carries the tooltip"));

    // A new VCS snapshot updates the badge without touching the path.
    SuVcsFileStatus conflict;
    conflict.conflict = true;
    conflict.staged = SuVcsChangeKind::Unmerged;
    conflict.unstaged = SuVcsChangeKind::Unmerged;
    vcs.setFile(path, conflict);
    vcs.publish();
    check(editor->windowTitle().contains(QStringLiteral("[!]")),
          QStringLiteral("the conflict badge replaces the old badge"));
    check(!folder || !folder->tabText(0).contains(QStringLiteral("[M]")),
          QStringLiteral("the old badge is gone from the tab"));
    const QColor conflictColor = folder ? folder->tabTextColor(0) : QColor();
    check(conflictColor == SuVcsStatusColors::accent(SuVcsSummaryStatus::Conflicted) && conflictColor != modifiedColor,
          QStringLiteral("the conflict tab uses the shared conflict accent"));

    // The Saved topic requests a refresh and re-applies the current decoration.
    vcs.refreshedPaths.clear();
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString { SuEditorTopics::Saved }, { { QString { SuEditorTopics::PathKey }, path } });
    }
    check(vcs.refreshedPaths.contains(path), QStringLiteral("the Saved topic requests a refresh"));

    // Save As/path change clears the old decoration and applies the new path's status.
    const QString newPath = QDir { directory.path() }.filePath(QStringLiteral("renamed.cpp"));
    check(writeFile(newPath, "int main() {}\n"), QStringLiteral("the new path fixture is written"));
    SuVcsFileStatus untracked;
    untracked.unstaged = SuVcsChangeKind::Untracked;
    vcs.setFile(newPath, untracked);
    editor->fileMoved(newPath);
    check(editor->windowTitle().contains(QStringLiteral("[U]")),
          QStringLiteral("the new path shows its own [U] badge"));
    check(!editor->windowTitle().contains(QStringLiteral("[!]")),
          QStringLiteral("the old path's conflict badge is cleared"));
    const QColor untrackedColor = folder ? folder->tabTextColor(0) : QColor();
    check(untrackedColor == SuVcsStatusColors::accent(SuVcsSummaryStatus::New) && untrackedColor != conflictColor,
          QStringLiteral("the untracked tab uses the shared new-file accent"));

    // An untracked file has no HEAD side: every line is an addition.
    check(waitUntil(
              [&vcs, &newPath]()
    {
        return !vcs.contentRequests.isEmpty() &&
               QDir::cleanPath(vcs.lastContentRequest.path) == QDir::cleanPath(newPath);
    }),
          QStringLiteral("the untracked file asks for its HEAD side"));
    vcs.deliverHead(QString(), false);
    bars = viewer->lineChangeBars(QStringLiteral("vcs"));
    bool untrackedBar = false;
    for (const SuLineChangeBar& bar : bars)
    {
        untrackedBar =
            untrackedBar || (!bar.deletion && bar.color == SuVcsStatusColors::accent(SuVcsSummaryStatus::New));
    }
    check(untrackedBar, QStringLiteral("an untracked file marks its lines as added"));

    // The single accent is readable on both palettes, so a theme switch leaves it alone.
    const QPalette originalPalette = QApplication::palette();
    QPalette darkPalette = originalPalette;
    darkPalette.setColor(QPalette::Base, QColor { 0x1e, 0x1e, 0x1e });
    darkPalette.setColor(QPalette::WindowText, Qt::white);
    QApplication::setPalette(darkPalette);
    QCoreApplication::processEvents();
    check(folder && folder->tabTextColor(0) == untrackedColor,
          QStringLiteral("the shared accent does not change with the palette"));
    QApplication::setPalette(originalPalette);
    QCoreApplication::processEvents();

    // Owner-keyed composition: another owner adds a badge without replacing VCS.
    SuEditorDecoration other;
    other.badge = QStringLiteral("[X]");
    other.toolTip = QStringLiteral("other owner");
    editor->setFileDecoration(QStringLiteral("test-owner"), other);
    check(editor->windowTitle().contains(QStringLiteral("[U]")) &&
              editor->windowTitle().contains(QStringLiteral("[X]")),
          QStringLiteral("independent owners compose their badges"));
    editor->clearFileDecoration(QStringLiteral("test-owner"));
    check(editor->windowTitle().contains(QStringLiteral("[U]")) &&
              !editor->windowTitle().contains(QStringLiteral("[X]")),
          QStringLiteral("clearing one owner keeps the other"));

    // A color-only decoration is accepted too, and an owner-keyed color composes with VCS.
    SuEditorDecoration colorOnly;
    colorOnly.textColor = QColor(Qt::magenta);
    editor->setFileDecoration(QStringLiteral("test-owner"), colorOnly);
    check(folder && folder->tabTextColor(0) == QColor(Qt::magenta),
          QStringLiteral("a color-only decoration paints the tab"));
    editor->clearFileDecoration(QStringLiteral("test-owner"));
    check(folder && folder->tabTextColor(0) == untrackedColor,
          QStringLiteral("clearing the extra color restores the VCS accent"));

    // Removing the VCS status clears the VCS-owned badge and color.
    vcs.clearFile(newPath);
    vcs.publish();
    check(!editor->windowTitle().contains(QStringLiteral("[U]")),
          QStringLiteral("a removed status clears the VCS badge"));
    check(folder && !folder->tabTextColor(0).isValid(), QStringLiteral("a removed status clears the VCS tab color"));

    // A missing service is inert.
    SuVcsEditorDecoration inert { nullptr, nullptr };
    Q_UNUSED(inert)

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
