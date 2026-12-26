// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSearchResultApplier.h"

#include "SuDocument.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuLanguageService.h"
#include "SuServices.h"

#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QStringList>
#include <QTextBlock>
#include <QTextDocument>

#include <memory>
#include <utility>
#include <vector>

QT_BEGIN_NAMESPACE

namespace
{
QString translate(const char* text)
{
    return QCoreApplication::translate("SuSearchResultApplier", text);
}

QString capturedGroup(const QStringList& captures, int index)
{
    return index >= 0 && index < captures.size() ? captures.at(index) : QString {};
}

/// One file of the operation: either an open editor or a document loaded from disk.
struct FilePlan
{
    QString path;
    SuEditor* editor { nullptr };
    std::unique_ptr<SuDocument> document;
    QString text;
    QList<SuTextEdit> edits;
    int skipped { 0 };
    QString failure;
};

/// The byte offset of a zero-based LSP position, or -1 when the line does not exist. Mirrors
/// SuDocument::applyTextEdits(), which clamps the character to the line length.
int offsetFor(const QList<int>& lineStarts, const QString& text, const SuTextPosition& position)
{
    if (position.line < 0 || position.line >= lineStarts.size())
    {
        return -1;
    }

    const int start = lineStarts.at(position.line);
    const int lineEnd = position.line + 1 < lineStarts.size() ? lineStarts.at(position.line + 1) - 1 : text.size();
    const int lineLength = qMax(0, lineEnd - start);
    return start + qBound(0, position.character, lineLength);
}

QList<int> lineStartsOf(const QString& text)
{
    QList<int> starts { 0 };
    for (int index = 0; index < text.size(); ++index)
    {
        if (text.at(index) == QLatin1Char { '\n' })
        {
            starts.append(index + 1);
        }
    }
    return starts;
}

bool editMatches(const SuTextEdit& edit, const QList<int>& lineStarts, const QString& text)
{
    const int start = offsetFor(lineStarts, text, edit.range.start);
    const int end = offsetFor(lineStarts, text, edit.range.end);
    if (start < 0 || end < start)
    {
        return false;
    }
    return text.mid(start, end - start) == edit.expected;
}

/// The text a match covered in the snapshot. A multi-line match only compares its first line,
/// which is enough to detect staleness and keeps the search contract's single-line promise.
FilePlan planFile(const QString& path,
                  const QList<SuSearchMatch>& matches,
                  const QString& replacement,
                  SuSearchApplyResult* result)
{
    FilePlan plan;
    plan.path = path;

    auto* editors = SuServices::get<SuEditorService>();
    plan.editor = editors ? editors->editorForFile(path) : nullptr;
    if (plan.editor)
    {
        // A read-only buffer refuses every edit. Detect it before phase 2 so an atomic
        // operation can abort before any other file is written.
        if (plan.editor->isReadOnly())
        {
            plan.failure = translate("%1 is read-only").arg(path);
            ++result->filesSkipped;
            result->failures.append(plan.failure);
            return plan;
        }
        plan.text = plan.editor->text();
    }
    else
    {
        plan.document = std::make_unique<SuDocument>();
        if (!plan.document->load(path))
        {
            plan.failure = translate("Cannot read %1").arg(path);
            ++result->filesSkipped;
            result->failures.append(plan.failure);
            return plan;
        }
        if (plan.document->isReadOnly())
        {
            plan.failure = translate("%1 is read-only").arg(path);
            ++result->filesSkipped;
            result->failures.append(plan.failure);
            return plan;
        }
        plan.text = plan.document->document()->toPlainText();
    }

    const QList<int> lineStarts = lineStartsOf(plan.text);
    for (const SuSearchMatch& match : matches)
    {
        if (match.lineText.isEmpty())
        {
            ++plan.skipped;
            continue;
        }

        const int start = qBound(0, match.range.start.character, match.lineText.size());
        const int end = match.range.end.line == match.range.start.line ?
                            qBound(start, match.range.end.character, match.lineText.size()) :
                            match.lineText.size();
        if (end <= start)
        {
            ++plan.skipped;
            continue;
        }

        SuTextEdit edit;
        edit.range = match.range;
        edit.expected = match.lineText.mid(start, end - start);
        edit.replacement = SuSearchResultApplier::expandReplacement(replacement, match.captures);

        if (!editMatches(edit, lineStarts, plan.text))
        {
            ++plan.skipped;
            continue;
        }
        plan.edits.append(edit);
    }

    return plan;
}

bool restoreBytes(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

} // namespace

QString SuSearchResultApplier::expandReplacement(const QString& replacement, const QStringList& captures)
{
    if (captures.isEmpty())
    {
        return replacement;
    }

    QString expanded;
    expanded.reserve(replacement.size());
    for (int index = 0; index < replacement.size(); ++index)
    {
        const QChar character = replacement.at(index);
        if (character == QLatin1Char { '$' })
        {
            if (index + 1 < replacement.size() && replacement.at(index + 1) == QLatin1Char { '$' })
            {
                expanded.append(QLatin1Char { '$' });
                ++index;
                continue;
            }

            int groupStart = index + 1;
            bool braced = false;
            if (groupStart < replacement.size() && replacement.at(groupStart) == QLatin1Char { '{' })
            {
                braced = true;
                ++groupStart;
            }

            int cursor = groupStart;
            while (cursor < replacement.size() && replacement.at(cursor).isDigit())
            {
                ++cursor;
            }
            if (cursor > groupStart)
            {
                bool ok = false;
                const int group = replacement.mid(groupStart, cursor - groupStart).toInt(&ok);
                if (braced)
                {
                    if (cursor < replacement.size() && replacement.at(cursor) == QLatin1Char { '}' })
                    {
                        ++cursor;
                    }
                    else
                    {
                        ok = false;
                    }
                }
                if (ok)
                {
                    expanded.append(capturedGroup(captures, group));
                    index = cursor - 1;
                    continue;
                }
            }

            expanded.append(QLatin1Char { '$' });
            continue;
        }

        if (character == QLatin1Char { '\\' } && index + 1 < replacement.size())
        {
            const QChar next = replacement.at(index + 1);
            if (next == QLatin1Char { '\\' })
            {
                expanded.append(QLatin1Char { '\\' });
                ++index;
                continue;
            }
            if (next.isDigit())
            {
                int cursor = index + 1;
                while (cursor < replacement.size() && replacement.at(cursor).isDigit())
                {
                    ++cursor;
                }
                bool ok = false;
                const int group = replacement.mid(index + 1, cursor - index - 1).toInt(&ok);
                if (ok)
                {
                    expanded.append(capturedGroup(captures, group));
                    index = cursor - 1;
                    continue;
                }
            }
        }

        expanded.append(character);
    }
    return expanded;
}

SuSearchApplyResult
SuSearchResultApplier::apply(const QList<SuSearchMatch>& matches, const QString& replacement, bool atomic)
{
    SuSearchApplyResult result;

    QHash<QString, QList<SuSearchMatch>> byPath;
    QStringList order;
    bool matchWithoutPath = false;
    for (const SuSearchMatch& match : matches)
    {
        if (match.path.isEmpty())
        {
            ++result.editsSkipped;
            result.failures.append(translate("A match has no file path."));
            matchWithoutPath = true;
            continue;
        }

        auto found = byPath.find(match.path);
        if (found == byPath.end())
        {
            order.append(match.path);
            byPath.insert(match.path, { match });
        }
        else
        {
            found->append(match);
        }
    }

    std::vector<FilePlan> plans;
    plans.reserve(size_t(order.size()));
    for (const QString& path : std::as_const(order))
    {
        plans.push_back(planFile(path, byPath.value(path), replacement, &result));
        result.editsSkipped += plans.back().skipped;
    }

    if (atomic)
    {
        // One stale match means the snapshot no longer describes the workspace; refusing here
        // is what keeps a rename from being applied to half of its files.
        result.aborted = matchWithoutPath;
        for (const FilePlan& plan : plans)
        {
            if (!plan.failure.isEmpty() || plan.skipped > 0 || plan.edits.isEmpty())
            {
                if (!plan.failure.isEmpty())
                {
                    result.failures.append(plan.failure);
                }
                else
                {
                    result.failures.append(translate("%1 changed since the search").arg(plan.path));
                }
                result.aborted = true;
            }
        }
        if (result.aborted)
        {
            result.failures.append(translate("The operation was cancelled; no file was changed."));
            return result;
        }
    }

    struct WrittenFile
    {
        QString path;
        QByteArray original;
    };
    std::vector<WrittenFile> written;

    // Closed files first: an atomic pass can restore them if a later write or a buffer edit
    // fails, while an open buffer could only be rolled back through its undo stack.
    for (FilePlan& plan : plans)
    {
        if (!plan.failure.isEmpty() || plan.edits.isEmpty() || plan.editor || !plan.document)
        {
            continue;
        }

        QByteArray original;
        {
            // Close the source before SuDocument::save() replaces the file. Windows refuses
            // the atomic replacement while another handle is still open on the target.
            QFile source { plan.path };
            if (source.open(QIODevice::ReadOnly))
            {
                original = source.readAll();
            }
        }

        const int applied = plan.document->applyTextEdits(plan.edits);
        QString error;
        if (applied != plan.edits.size() || !plan.document->save(&error))
        {
            if (applied != plan.edits.size())
            {
                error = translate("%1 changed while the operation was running").arg(plan.path);
            }
            result.failures.append(error);
            ++result.filesSkipped;
            result.editsSkipped += plan.edits.size() - applied;
            if (atomic)
            {
                bool restored = true;
                for (const WrittenFile& file : written)
                {
                    restored = restoreBytes(file.path, file.original) && restored;
                }
                if (!restored)
                {
                    result.failures.append(translate("Some files could not be restored."));
                }
                result.aborted = true;
                return result;
            }
            continue;
        }

        written.push_back(WrittenFile { plan.path, original });
        result.editsApplied += applied;
        result.editsSkipped += plan.edits.size() - applied;
        if (applied > 0)
        {
            ++result.filesChanged;
            result.changedFilesOnDisk.append(plan.path);
        }
    }

    for (FilePlan& plan : plans)
    {
        if (plan.edits.isEmpty() || !plan.editor)
        {
            continue;
        }

        const int applied = plan.editor->applyTextEdits(plan.edits);
        if (applied != plan.edits.size())
        {
            result.editsSkipped += plan.edits.size() - applied;
            result.failures.append(translate("%1 changed while the operation was running").arg(plan.path));
            if (atomic)
            {
                bool restored = true;
                for (const WrittenFile& file : written)
                {
                    restored = restoreBytes(file.path, file.original) && restored;
                }
                if (!restored)
                {
                    result.failures.append(translate("Some files could not be restored."));
                }
                result.aborted = true;
                return result;
            }
            continue;
        }

        result.editsApplied += applied;
        if (applied > 0)
        {
            ++result.filesChanged;
            QString saveError;
            if (!plan.editor->saveDocument(&saveError))
            {
                result.failures.append(saveError.isEmpty() ? translate("%1 could not be saved").arg(plan.path)
                                                            : saveError);
            }
            else
            {
                result.changedFilesOnDisk.append(plan.path);
            }
        }
    }

    if (!result.changedFilesOnDisk.isEmpty())
    {
        for (SuLanguageService* service : SuServices::all<SuLanguageService>())
        {
            service->filesChangedOnDisk(result.changedFilesOnDisk);
        }
    }

    return result;
}

QT_END_NAMESPACE
