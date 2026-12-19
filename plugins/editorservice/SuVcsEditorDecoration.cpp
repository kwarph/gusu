// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsEditorDecoration.h"

#include "SuDiffEngine.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorTopics.h"
#include "SuServices.h"
#include "SuTextViewer.h"
#include "SuVcsService.h"
#include "SuVcsStatusColors.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QTimer>
#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

namespace
{
constexpr QLatin1String kVcsOwner { "vcs" };
} // namespace

SuVcsEditorDecoration::SuVcsEditorDecoration(SuVcsService* service, QObject* parent) :
    QObject { parent }, mService { service ? service : SuServices::get<SuVcsService>() }
{
    if (!mService)
    {
        return;
    }

    mLineTimer = new QTimer { this };
    mLineTimer->setSingleShot(true);
    mLineTimer->setInterval(350);
    QObject::connect(mLineTimer, &QTimer::timeout, this, [this]()
    {
        const QSet<SuEditor*> pending = mPendingLineEditors;
        mPendingLineEditors.clear();
        for (SuEditor* editor : pending)
        {
            updateLineBars(editor);
        }
    });
    QObject::connect(mService, &SuVcsService::fileContentReady, this, [this](const SuVcsFileContent& content)
    {
        handleHeadContent(content);
    });

    QObject::connect(mService, &SuVcsService::repositoryStatusChanged, this, [this](const SuVcsRepositoryStatus&)
    {
        applyToEditors();
    });
    QObject::connect(mService, &SuVcsService::repositoryRemoved, this, [this](const QString&)
    {
        applyToEditors();
    });
    QObject::connect(mService, &SuVcsService::repositoriesChanged, this, [this]()
    {
        applyToEditors();
    });

    subscribeTopics();
    applyToEditors();
}

SuVcsEditorDecoration::~SuVcsEditorDecoration() = default;

void SuVcsEditorDecoration::subscribeTopics()
{
    if (mTopicsSubscribed || !mService)
    {
        return;
    }

    auto* topics = QcwTopicService::forApplication();
    if (!topics)
    {
        // The agent may attach before the workbench installs its application topic service;
        // one next-turn retry is enough (forApplication also has a process-wide fallback).
        if (++mSubscribeAttempts <= 2)
        {
            QTimer::singleShot(0, this, [this]()
            {
                subscribeTopics();
            });
        }
        return;
    }

    topics->subscribe(QString { SuEditorTopics::Opened }, this, [this](const QVariantMap&)
    {
        applyToEditors();
    });
    topics->subscribe(QString { SuEditorTopics::Saved }, this, [this](const QVariantMap& payload)
    {
        mService->requestRefresh(payload.value(QString { SuEditorTopics::PathKey }).toString());
        applyToEditors();
    });
    topics->subscribe(QString { SuEditorTopics::PathChanged }, this, [this](const QVariantMap& payload)
    {
        mService->requestRefresh(payload.value(QString { SuEditorTopics::PathKey }).toString());
        applyToEditors();
    });
    mTopicsSubscribed = true;
}

void SuVcsEditorDecoration::ensureEditorServiceConnection()
{
    if (mEditorServiceConnected)
    {
        return;
    }

    auto* editors = SuServices::get<SuEditorService>();
    if (!editors)
    {
        return;
    }

    // openFile() publishes the Opened topic from inside the creator, before the editor is
    // tracked. fileOpened is emitted after trackEditor(), so it is the reliable initial hook.
    QObject::connect(editors, &SuEditorService::fileOpened, this, [this](const QString&)
    {
        applyToEditors();
    });
    mEditorServiceConnected = true;
}

void SuVcsEditorDecoration::applyToEditors()
{
    if (!mService)
    {
        return;
    }

    ensureEditorServiceConnection();

    auto* editors = SuServices::get<SuEditorService>();
    if (!editors)
    {
        return;
    }

    for (SuEditor* editor : editors->openEditors())
    {
        applyToEditor(editor);
        scheduleLineBars(editor);
    }
}

void SuVcsEditorDecoration::scheduleLineBars(SuEditor* editor)
{
    if (!mService || !editor || editor->filePath().isEmpty())
    {
        return;
    }
    if (!mLineEditors.contains(editor))
    {
        mLineEditors.insert(editor);
        QObject::connect(editor, &SuEditor::textChanged, this, [this, editor]()
        {
            scheduleLineBars(editor);
        });
        QObject::connect(editor, &QObject::destroyed, this, [this, editor]()
        {
            forgetEditor(editor);
        });
    }
    mPendingLineEditors.insert(editor);
    if (mLineTimer)
    {
        mLineTimer->start();
    }
}

void SuVcsEditorDecoration::forgetEditor(SuEditor* editor)
{
    mLineEditors.remove(editor);
    mPendingLineEditors.remove(editor);
    mLineGeneration.remove(editor);
}

QString SuVcsEditorDecoration::repositoryRootFor(const QString& path) const
{
    if (!mService || path.isEmpty())
    {
        return {};
    }
    const QString cleaned = QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
    QString best;
    for (const SuVcsRepository& repository : mService->repositories())
    {
        const QString root = QDir::cleanPath(repository.root);
        if (root.isEmpty() || !(cleaned == root || cleaned.startsWith(root + QLatin1Char { '/' })))
        {
            continue;
        }
        if (root.size() > best.size())
        {
            best = root;
        }
    }
    return best;
}

void SuVcsEditorDecoration::updateLineBars(SuEditor* editor)
{
    if (!editor)
    {
        return;
    }
    if (editor->isSnapshot())
    {
        editor->clearLineChangeBars(QString { kVcsOwner });
        return;
    }
    if (editor->filePath().isEmpty())
    {
        editor->clearLineChangeBars(QString { kVcsOwner });
        return;
    }

    const QString path = QDir::cleanPath(QFileInfo { editor->filePath() }.absoluteFilePath());
    SuVcsFileStatus status;
    QString statusRoot;
    const bool hasStatus = mService && mService->statusForPath(path, &status, &statusRoot);
    const QString root = hasStatus ? QDir::cleanPath(statusRoot) : repositoryRootFor(path);
    if (!mService || root.isEmpty())
    {
        editor->clearLineChangeBars(QString { kVcsOwner });
        return;
    }

    const QString text = editor->text();
    if (text.size() > 4 * 1024 * 1024)
    {
        editor->clearLineChangeBars(QString { kVcsOwner });
        return;
    }

    const quint64 generation = ++mLineGeneration[editor];
    PendingHead pending;
    pending.editor = editor;
    pending.path = path;
    pending.generation = generation;
    pending.textHash = qHash(text);
    pending.hasStatus = hasStatus;
    const quint64 id = mService->requestFileContent({ root, path, SuVcsRevision::Head });
    mPendingHeads.insert(id, pending);
}

void SuVcsEditorDecoration::handleHeadContent(const SuVcsFileContent& content)
{
    const auto pendingIt = mPendingHeads.find(content.id);
    if (pendingIt == mPendingHeads.end())
    {
        return;
    }
    const PendingHead pending = *pendingIt;
    mPendingHeads.erase(pendingIt);
    SuEditor* editor = pending.editor.data();
    if (!editor || !mLineEditors.contains(editor) || !mLineGeneration.contains(editor) ||
        mLineGeneration.value(editor) != pending.generation ||
        QDir::cleanPath(QFileInfo { editor->filePath() }.absoluteFilePath()) != pending.path ||
        qHash(editor->text()) != pending.textHash)
    {
        return;
    }

    const QColor addedColor = SuVcsStatusColors::accent(SuVcsSummaryStatus::New);
    const QColor modifiedColor = SuVcsStatusColors::accent(SuVcsSummaryStatus::Modified);
    const QColor deletedColor = SuVcsStatusColors::accent(SuVcsSummaryStatus::Deleted);

    if (content.error.size() || content.tooLarge || content.binary)
    {
        editor->clearLineChangeBars(QString { kVcsOwner });
        return;
    }

    const QString text = editor->text();
    QHash<int, SuLineChangeBar> bars;
    if (!content.exists)
    {
        SuVcsFileStatus status;
        const bool hasStatus = mService && mService->statusForPath(pending.path, &status);
        const bool newFile =
            hasStatus && (status.staged == SuVcsChangeKind::Added || status.unstaged == SuVcsChangeKind::Untracked);
        if (!newFile)
        {
            editor->clearLineChangeBars(QString { kVcsOwner });
            return;
        }
        const QStringList lines = text.split(QLatin1Char { '\n' });
        const int count = lines.isEmpty() ? 0 : (lines.last().isEmpty() ? lines.size() - 1 : lines.size());
        for (int line = 0; line < count; ++line)
        {
            bars.insert(line, SuLineChangeBar { line, addedColor, false });
        }
    }
    else
    {
        const SuDiffResult diff = SuDiffEngine::compute(content.text, text);
        int lastRightLine = 0;
        for (const SuDiffRow& row : diff.rows)
        {
            if (row.rightLine >= 0)
            {
                lastRightLine = row.rightLine;
            }
            switch (row.kind)
            {
            case SuDiffRowKind::Context:
                break;
            case SuDiffRowKind::Changed:
                bars.insert(row.rightLine, SuLineChangeBar { row.rightLine, modifiedColor, false });
                break;
            case SuDiffRowKind::Added:
                bars.insert(row.rightLine, SuLineChangeBar { row.rightLine, addedColor, false });
                break;
            case SuDiffRowKind::Removed:
            {
                const auto existing = bars.constFind(lastRightLine);
                if (existing == bars.constEnd() || existing->deletion)
                {
                    bars.insert(lastRightLine, SuLineChangeBar { lastRightLine, deletedColor, true });
                }
                break;
            }
            }
        }
    }

    if (bars.isEmpty())
    {
        editor->clearLineChangeBars(QString { kVcsOwner });
    }
    else
    {
        editor->setLineChangeBars(QString { kVcsOwner }, bars.values());
    }
}

void SuVcsEditorDecoration::applyToEditor(SuEditor* editor)
{
    if (!editor)
    {
        return;
    }
    if (editor->isSnapshot())
    {
        // Keep the history badge the snapshot owner set; VCS status does not apply to it.
        editor->clearFileDecoration(QString { kVcsOwner });
        return;
    }

    const QString path = editor->filePath();
    if (path.isEmpty())
    {
        editor->clearFileDecoration(QString { kVcsOwner });
        return;
    }

    SuVcsFileStatus status;
    if (!mService || !mService->statusForPath(path, &status))
    {
        editor->clearFileDecoration(QString { kVcsOwner });
        return;
    }

    QString badge;
    if (status.conflict)
    {
        badge = QStringLiteral("[!]");
    }
    else if (status.staged == SuVcsChangeKind::Deleted || status.unstaged == SuVcsChangeKind::Deleted)
    {
        badge = QStringLiteral("[D]");
    }
    else if (status.staged == SuVcsChangeKind::Renamed || status.staged == SuVcsChangeKind::Copied ||
             status.unstaged == SuVcsChangeKind::Renamed || status.unstaged == SuVcsChangeKind::Copied)
    {
        badge = QStringLiteral("[R]");
    }
    else if (status.staged == SuVcsChangeKind::Added)
    {
        badge = QStringLiteral("[A]");
    }
    else if (status.staged == SuVcsChangeKind::Untracked || status.unstaged == SuVcsChangeKind::Untracked)
    {
        badge = QStringLiteral("[U]");
    }
    else if (status.staged == SuVcsChangeKind::Modified || status.unstaged == SuVcsChangeKind::Modified ||
             status.staged == SuVcsChangeKind::TypeChanged || status.unstaged == SuVcsChangeKind::TypeChanged)
    {
        badge = QStringLiteral("[M]");
    }

    if (badge.isEmpty())
    {
        editor->clearFileDecoration(QString { kVcsOwner });
        return;
    }

    const auto kindLabel = [this](SuVcsChangeKind kind) -> QString
    {
        switch (kind)
        {
        case SuVcsChangeKind::Untracked:
            return tr("untracked");
        case SuVcsChangeKind::Added:
            return tr("added");
        case SuVcsChangeKind::Modified:
            return tr("modified");
        case SuVcsChangeKind::Deleted:
            return tr("deleted");
        case SuVcsChangeKind::Renamed:
            return tr("renamed");
        case SuVcsChangeKind::Copied:
            return tr("copied");
        case SuVcsChangeKind::TypeChanged:
            return tr("type changed");
        case SuVcsChangeKind::Unmerged:
            return tr("unmerged");
        case SuVcsChangeKind::Untouched:
            break;
        }
        return {};
    };

    QStringList parts;
    if (status.conflict)
    {
        parts.append(tr("conflict"));
    }
    if (status.staged != SuVcsChangeKind::Untouched)
    {
        parts.append(tr("staged: %1").arg(kindLabel(status.staged)));
    }
    if (status.unstaged != SuVcsChangeKind::Untouched)
    {
        parts.append(tr("working tree: %1").arg(kindLabel(status.unstaged)));
    }

    SuEditorDecoration decoration;
    decoration.badge = badge;
    decoration.toolTip = tr("VCS: %1").arg(parts.join(QStringLiteral(", ")));
    decoration.textColor = SuVcsStatusColors::accent(status.summary());
    editor->setFileDecoration(QString { kVcsOwner }, decoration);
}

QT_END_NAMESPACE
