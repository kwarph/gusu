// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorService.h"

#include "SuEditor.h"
#include "SuFileTypeRegistry.h"

#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QSet>

#include <algorithm>
#include <memory>

QT_BEGIN_NAMESPACE

namespace
{
QString normalizedPath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

/// Finds @p expected on the line that contains @p recordedStart, preferring the occurrence
/// nearest the recorded column. -1 means "the snapshot text is no longer on that line", in
/// which case the caller keeps the recorded range.
int anchoredOffset(const QString& text, int recordedStart, const QString& expected)
{
    if (expected.isEmpty() || recordedStart < 0 || recordedStart > text.size())
    {
        return -1;
    }

    if (text.mid(recordedStart, expected.size()) == expected)
    {
        return recordedStart;
    }

    int lineStart = recordedStart;
    while (lineStart > 0 && text.at(lineStart - 1) != QLatin1Char { '\n' })
    {
        --lineStart;
    }

    int lineEnd = qMax(recordedStart, lineStart);
    while (lineEnd < text.size() && text.at(lineEnd) != QLatin1Char { '\n' })
    {
        ++lineEnd;
    }

    const QString line = text.mid(lineStart, lineEnd - lineStart);
    const int wanted = recordedStart - lineStart;
    int best = -1;
    for (int at = line.indexOf(expected); at >= 0; at = line.indexOf(expected, at + 1))
    {
        if (best < 0 || qAbs(at - wanted) < qAbs(best - wanted))
        {
            best = at;
        }
    }

    return best < 0 ? -1 : lineStart + best;
}

/// The pseudo path a historical version is opened under. The basename stays the real one so the
/// tab title and the file-type lookup still see "main.cpp"; the hidden directory keys the tab by
/// commit and never exists on disk.
QString snapshotPathFor(const QString& sourcePath, const QString& revisionId)
{
    const QFileInfo info { normalizedPath(sourcePath) };
    if (info.fileName().isEmpty() || revisionId.isEmpty())
    {
        return {};
    }
    const QString directory = QDir(info.absolutePath()).filePath(QStringLiteral(".gusu-history-%1").arg(revisionId));
    return QDir(directory).filePath(info.fileName());
}
} // namespace

class SuEditorServicePrivate
{
public:
    SuEditor* viewForPath(const QString& absolutePath) const;
    QcwTabFolder* folderForOrigin(QWidget* origin) const;
    QcwTabFolder* folderContaining(QWidget* widget) const;
    void activateEditor(SuEditor* editor) const;
    QList<SuEditor*> editorsUnderPaths(const QStringList& paths) const;
    void closeEditor(SuEditor* editor);
    SuEditor*
    createEditor(QWidget* origin, const QString& absolutePath, const QString& editorType, const QString& contextPath);
    SuEditor* materializeDeferredEditor(QWidget* origin, const QString& absolutePath, bool activate);
    void materializeDeferredEditorsUnder(const QStringList& paths);
    void retargetDeferredEditors(const QString& oldPath, const QString& newPath);
    void discardDeferredEditorsUnder(const QStringList& paths);
    void refreshTitles() const;

public:
    SuEditorService* owner { nullptr };
    QSet<SuEditor*> editors;
};

void SuEditorServicePrivate::refreshTitles() const
{
    for (SuEditor* editor : editors)
    {
        editor->refreshTitle();
    }
}

SuEditor* SuEditorServicePrivate::viewForPath(const QString& absolutePath) const
{
    for (SuEditor* editor : editors)
    {
        if (editor->filePath() == absolutePath)
        {
            return editor;
        }
    }

    return nullptr;
}

namespace
{
/// The tab folder a widget lives in, docked or floating. A detached editor is a tab of a
/// top-level QcwTabFolder rather than of a QcwWindow, so walking the widget parents is the only
/// lookup that covers both shapes.
QcwTabFolder* tabFolderAncestor(QWidget* widget)
{
    for (QWidget* current = widget; current; current = current->parentWidget())
    {
        if (auto* folder = qobject_cast<QcwTabFolder*>(current))
        {
            return folder;
        }
    }
    return nullptr;
}

QcwWindow* windowForOrigin(QWidget* origin)
{
    if (auto* window = qobject_cast<QcwWindow*>(origin))
    {
        return window;
    }
    if (origin)
    {
        QWidget* topLevel = origin->window();
        if (auto* window = qobject_cast<QcwWindow*>(topLevel))
        {
            return window;
        }
        const QString windowId = topLevel ? topLevel->property("WindowId").toString() : QString {};
        if (!windowId.isEmpty())
        {
            for (QWidget* candidate : QApplication::topLevelWidgets())
            {
                if (auto* window = qobject_cast<QcwWindow*>(candidate); window && window->id() == windowId)
                {
                    return window;
                }
            }
        }
    }
    return qobject_cast<QcwWindow*>(QApplication::activeWindow());
}

QList<QcwWindow*> topLevelQcwWindows()
{
    QList<QcwWindow*> windows;
    for (QWidget* candidate : QApplication::topLevelWidgets())
    {
        if (auto* window = qobject_cast<QcwWindow*>(candidate))
        {
            windows.append(window);
        }
    }
    return windows;
}

bool pathUnderAny(const QString& path, const QStringList& roots)
{
    for (const QString& raw : roots)
    {
        const QString root = normalizedPath(raw);
        if (!root.isEmpty() && (path == root || path.startsWith(root + QLatin1Char { '/' })))
        {
            return true;
        }
    }
    return false;
}
} // namespace

QcwTabFolder* SuEditorServicePrivate::folderContaining(QWidget* widget) const
{
    if (!widget)
    {
        return nullptr;
    }

    if (auto* folder = tabFolderAncestor(widget))
    {
        if (folder->indexOf(widget) >= 0)
        {
            return folder;
        }
    }

    QcwWindow* window = qobject_cast<QcwWindow*>(widget->window());
    if (!window)
    {
        return nullptr;
    }

    const auto folders = window->findChildren<QcwTabFolder*>();
    for (auto* folder : folders)
    {
        if (folder->indexOf(widget) >= 0)
        {
            return folder;
        }
    }

    return nullptr;
}

QcwTabFolder* SuEditorServicePrivate::folderForOrigin(QWidget* origin) const
{
    // A detached tab belongs to a floating folder, which is a top-level widget of its own. New
    // files opened from it have to land in that folder: a QcwWindow lookup cannot see it, and
    // falling back to QApplication::activeWindow() finds the floating folder (not a QcwWindow)
    // while it has focus, so the new editor would be deleted instead of shown.
    if (auto* folder = tabFolderAncestor(origin); folder && folder->isFloating())
    {
        return folder;
    }

    if (auto* window = qobject_cast<QcwWindow*>(origin))
    {
        return window->sharedFolder();
    }

    if (origin)
    {
        if (auto* window = qobject_cast<QcwWindow*>(origin->window()))
        {
            return window->sharedFolder();
        }
    }

    if (auto* window = qobject_cast<QcwWindow*>(QApplication::activeWindow()))
    {
        return window->sharedFolder();
    }

    return nullptr;
}

void SuEditorServicePrivate::activateEditor(SuEditor* editor) const
{
    QcwTabFolder* folder = folderContaining(editor);
    if (!folder)
    {
        return;
    }

    const int index = folder->indexOf(editor);
    if (index >= 0)
    {
        folder->setCurrentIndex(index);
    }

    // Detached tabs live in a top-level folder, not in a QcwWindow; both have to be raised so
    // activation works from the floating window too.
    if (QWidget* topLevel = editor->window())
    {
        if (auto* window = qobject_cast<QcwWindow*>(topLevel))
        {
            window->activateWindow();
        }
        else
        {
            topLevel->activateWindow();
        }
    }

    editor->focusEditor();
}

SuEditorService::SuEditorService(QObject* parent) :
    QObject { parent }, impl { new SuEditorServicePrivate { this } }
{
    impl->owner = this;
}

SuEditorService::~SuEditorService()
{
    delete impl;
}

QString SuEditorService::serviceName() const
{
    return QStringLiteral("editor");
}

void SuEditorService::stop()
{
    impl->editors.clear();
}

QList<SuEditor*> SuEditorServicePrivate::editorsUnderPaths(const QStringList& paths) const
{
    QList<SuEditor*> result;
    for (SuEditor* editor : editors)
    {
        const QString path = editor->filePath();
        if (path.isEmpty())
        {
            continue;
        }

        for (const QString& raw : paths)
        {
            const QString root = normalizedPath(raw);
            if (!root.isEmpty() && (path == root || path.startsWith(root + QLatin1Char { '/' })))
            {
                result.append(editor);
                break;
            }
        }
    }

    std::sort(result.begin(), result.end(), [](SuEditor* left, SuEditor* right)
    {
        return left->filePath() < right->filePath();
    });
    return result;
}

void SuEditorServicePrivate::closeEditor(SuEditor* editor)
{
    if (QcwTabFolder* folder = folderContaining(editor))
    {
        const int index = folder->indexOf(editor);
        if (index >= 0)
        {
            folder->removeTab(index);
            return;
        }
    }

    // Not in a tab (or already detached): the service must not leak it.
    editor->deleteLater();
}

void SuEditorService::prepareRemoval(const QStringList& paths, std::function<void(bool)> done)
{
    impl->materializeDeferredEditorsUnder(paths);
    const QList<SuEditor*> affected = impl->editorsUnderPaths(paths);
    if (affected.isEmpty())
    {
        if (done)
        {
            done(true);
        }
        return;
    }

    QList<QPointer<SuEditor>> editors;
    editors.reserve(affected.size());
    for (SuEditor* editor : affected)
    {
        editors.append(editor);
    }

    // One prompt at a time, in path order; the first cancel stops the chain. This is a
    // removal, so the prompt never offers Save: the file is deleted right after approval.
    auto next = std::make_shared<std::function<void(qsizetype)>>();
    *next = [next, editors, done](qsizetype index)
    {
        if (index >= editors.size())
        {
            if (done)
            {
                done(true);
            }
            return;
        }

        SuEditor* editor = editors.at(index).data();
        if (!editor || !editor->isModified())
        {
            (*next)(index + 1);
            return;
        }

        QPointer<SuEditor> guard { editor };
        editor->canRemove([next, done, guard, index](bool allowed)
        {
            if (!allowed || guard.isNull())
            {
                if (done)
                {
                    done(false);
                }
                return;
            }

            (*next)(index + 1);
        });
    };

    (*next)(0);
}

void SuEditorService::pathsMoved(const QString& oldPath, const QString& newPath)
{
    remapPaths(oldPath, newPath);
}

void SuEditorService::pathsRemoved(const QStringList& paths)
{
    closeEditorsUnder(paths);
    impl->discardDeferredEditorsUnder(paths);
}

bool SuEditorService::saveAll(QStringList* failures)
{
    bool saved = true;
    for (SuEditor* editor : impl->editors)
    {
        if (!editor->isModified())
        {
            continue;
        }

        QString error;
        if (!editor->saveDocument(&error))
        {
            saved = false;
            if (failures)
            {
                failures->append(error.isEmpty() ? editor->filePath() : error);
            }
        }
    }

    return saved;
}

void SuEditorService::remapPaths(const QString& oldPath, const QString& newPath)
{
    const QString from = normalizedPath(oldPath);
    const QString to = normalizedPath(newPath);
    if (from.isEmpty() || to.isEmpty() || from == to)
    {
        return;
    }

    impl->retargetDeferredEditors(from, to);
    const QString prefix = from + QLatin1Char { '/' };
    const QList<SuEditor*> editors = impl->editors.values();
    for (SuEditor* editor : editors)
    {
        if (editor->isSnapshot())
        {
            // A snapshot's pseudo path is not a workspace path and must not follow a rename.
            continue;
        }
        const QString path = editor->filePath();
        if (path.isEmpty())
        {
            continue;
        }

        QString target;
        if (path == from)
        {
            target = to;
        }
        else if (path.startsWith(prefix))
        {
            target = to + path.mid(from.size());
        }
        else
        {
            continue;
        }

        editor->fileMoved(target);
    }

    impl->refreshTitles();
}

void SuEditorService::closeEditorsUnder(const QStringList& paths)
{
    for (SuEditor* editor : impl->editorsUnderPaths(paths))
    {
        impl->closeEditor(editor);
    }
}

void SuEditorService::trackEditor(SuEditor* editor)
{
    if (!editor || impl->editors.contains(editor))
    {
        return;
    }

    impl->editors.insert(editor);
    QObject::connect(editor, &QObject::destroyed, this, [this, editor]()
    {
        impl->editors.remove(editor);
        impl->refreshTitles();
    });
}

SuEditor* SuEditorServicePrivate::createEditor(QWidget* origin,
                                               const QString& absolutePath,
                                               const QString& editorType,
                                               const QString& contextPath)
{
    if (editorType.isEmpty())
    {
        return nullptr;
    }

    auto* creator = pluginManager->getPluginT<QcwViewCreator>(editorType);
    if (!creator)
    {
        qWarning() << "SuEditorService: the editor plugin is not loaded:" << editorType;
        return nullptr;
    }

    // The C++ editor reads the optional second argument as its language context; other
    // editors ignore it, and a session restore creates the editor with the path alone.
    QList<QVariant> args { absolutePath };
    if (!contextPath.isEmpty())
    {
        args.append(contextPath);
    }

    auto* editor = qobject_cast<SuEditor*>(creator->create(nullptr, true, args));
    if (!editor)
    {
        return nullptr;
    }

    QcwTabFolder* folder = folderForOrigin(origin);
    if (!folder)
    {
        delete editor;
        return nullptr;
    }

    if (folder->addTab(editor, editor->windowTitle(), creator->defaultViewIcon()) < 0)
    {
        delete editor;
        return nullptr;
    }

    owner->trackEditor(editor);
    activateEditor(editor);
    refreshTitles();
    emit owner->fileOpened(absolutePath);
    return editor;
}

SuEditor* SuEditorServicePrivate::materializeDeferredEditor(QWidget* origin,
                                                            const QString& absolutePath,
                                                            bool activate)
{
    QList<QcwWindow*> windows;
    if (QcwWindow* originWindow = windowForOrigin(origin))
    {
        windows.append(originWindow);
    }
    for (QWidget* candidate : QApplication::topLevelWidgets())
    {
        auto* window = qobject_cast<QcwWindow*>(candidate);
        if (window && !windows.contains(window))
        {
            windows.append(window);
        }
    }

    for (QcwWindow* window : windows)
    {
        const QSet<QcwView*> views = window->allViews();
        for (QcwView* view : views)
        {
            if (!view || !window->isViewDeferred(view))
            {
                continue;
            }
            const QList<QVariant> args = view->creatingArguments();
            if (args.isEmpty() || normalizedPath(args.first().toString()) != absolutePath)
            {
                continue;
            }
            auto* editor = qobject_cast<SuEditor*>(window->materializeView(view));
            if (!editor)
            {
                continue;
            }
            if (activate)
            {
                activateEditor(editor);
            }
            return editor;
        }
    }
    return nullptr;
}

void SuEditorServicePrivate::materializeDeferredEditorsUnder(const QStringList& paths)
{
    for (QcwWindow* window : topLevelQcwWindows())
    {
        const QSet<QcwView*> views = window->allViews();
        for (QcwView* view : views)
        {
            if (!view || !window->isViewDeferred(view))
            {
                continue;
            }
            const QList<QVariant> args = view->creatingArguments();
            if (args.isEmpty() || !pathUnderAny(normalizedPath(args.first().toString()), paths))
            {
                continue;
            }
            window->materializeView(view);
        }
    }
}

void SuEditorServicePrivate::retargetDeferredEditors(const QString& oldPath, const QString& newPath)
{
    const QString from = normalizedPath(oldPath);
    const QString to = normalizedPath(newPath);
    if (from.isEmpty() || to.isEmpty() || from == to)
    {
        return;
    }

    const QString prefix = from + QLatin1Char { '/' };
    for (QcwWindow* window : topLevelQcwWindows())
    {
        const QSet<QcwView*> views = window->allViews();
        for (QcwView* view : views)
        {
            if (!view || !window->isViewDeferred(view))
            {
                continue;
            }
            const QList<QVariant> args = view->creatingArguments();
            if (args.isEmpty())
            {
                continue;
            }
            const QString path = normalizedPath(args.first().toString());
            QString target;
            if (path == from)
            {
                target = to;
            }
            else if (path.startsWith(prefix))
            {
                target = to + path.mid(from.size());
            }
            else
            {
                continue;
            }

            QList<QVariant> newArgs = args;
            newArgs[0] = target;
            QVariantMap state;
            view->saveExtraState(state);
            QString statePath = state.value(QStringLiteral("path")).toString();
            if (!statePath.isEmpty())
            {
                const QString cleaned = normalizedPath(statePath);
                if (cleaned == from)
                {
                    statePath = to;
                }
                else if (cleaned.startsWith(prefix))
                {
                    statePath = to + cleaned.mid(from.size());
                }
                state.insert(QStringLiteral("path"), statePath);
                view->restoreExtraState(state);
            }
            window->updateDeferredViewArguments(view, newArgs);
            window->materializeView(view);
        }
    }
}

void SuEditorServicePrivate::discardDeferredEditorsUnder(const QStringList& paths)
{
    for (QcwWindow* window : topLevelQcwWindows())
    {
        const QSet<QcwView*> views = window->allViews();
        for (QcwView* view : views)
        {
            if (!view || !window->isViewDeferred(view))
            {
                continue;
            }
            const QList<QVariant> args = view->creatingArguments();
            if (args.isEmpty() || !pathUnderAny(normalizedPath(args.first().toString()), paths))
            {
                continue;
            }
            window->discardDeferredView(view);
        }
    }
}

SuEditor* SuEditorService::openFile(QWidget* origin, const QString& path, const QString& contextPath)
{
    const QString absolute = normalizedPath(path);
    if (absolute.isEmpty())
    {
        return nullptr;
    }
    if (!QFileInfo { absolute }.isFile())
    {
        // A debug frame can name a synthetic source such as
        // "libc.so.6__lldb_unnamed_symbol_27700"; opening it gives an empty editor that used to
        // crash while closing. Only real files become editor tabs.
        qWarning() << "SuEditorService: refusing a path that is not a file" << absolute;
        return nullptr;
    }

    if (SuEditor* existing = impl->viewForPath(absolute))
    {
        impl->activateEditor(existing);
        emit fileOpened(absolute);
        return existing;
    }
    if (SuEditor* deferred = impl->materializeDeferredEditor(origin, absolute, true))
    {
        emit fileOpened(absolute);
        return deferred;
    }

    const QString editorType = SuFileTypeRegistry::instance()->editorForPath(absolute);
    if (editorType.isEmpty())
    {
        qWarning() << "SuEditorService: no editor is registered for" << absolute;
        return nullptr;
    }

    return impl->createEditor(origin, absolute, editorType, contextPath);
}

void SuEditorService::openFileWithEditor(QWidget* origin,
                                         const QString& path,
                                         const QString& editorType,
                                         const QString& contextPath)
{
    const QString absolute = normalizedPath(path);
    if (absolute.isEmpty() || editorType.isEmpty() || !QFileInfo { absolute }.isFile())
    {
        return;
    }

    SuEditor* existing = impl->viewForPath(absolute);
    if (!existing)
    {
        existing = impl->materializeDeferredEditor(origin, absolute, false);
    }
    if (existing)
    {
        if (existing->type() == editorType)
        {
            impl->activateEditor(existing);
            emit fileOpened(absolute);
            return;
        }

        // A path has one editor tab. Ask the normal close question first; when accepted,
        // remove the old editor from the lookup and create the requested one in its place.
        QPointer<SuEditor> closing { existing };
        QPointer<QWidget> originGuard { origin };
        existing->canClose([this, closing, originGuard, absolute, editorType, contextPath](bool allowed)
        {
            if (!allowed || !closing)
            {
                return;
            }

            impl->closeEditor(closing);
            if (closing)
            {
                // Remove the hidden tab from the lookup before creating the replacement; the
                // deferred delete can run later without making viewForPath() return the old
                // editor in the meantime.
                impl->editors.remove(closing);
                closing->deleteLater();
            }
            if (originGuard)
            {
                impl->createEditor(originGuard, absolute, editorType, contextPath);
            }
        });
        return;
    }

    impl->createEditor(origin, absolute, editorType, contextPath);
}

SuEditor* SuEditorService::openSnapshot(QWidget* origin,
                                        const QString& sourcePath,
                                        const QString& revisionId,
                                        const QString& revisionLabel,
                                        const QString& text,
                                        const QString& readOnlyReason)
{
    const QString source = normalizedPath(sourcePath);
    const QString snapshotPath = snapshotPathFor(source, revisionId);
    if (source.isEmpty() || snapshotPath.isEmpty())
    {
        return nullptr;
    }

    if (SuEditor* existing = impl->viewForPath(snapshotPath))
    {
        impl->activateEditor(existing);
        return existing;
    }

    const QString editorType = SuFileTypeRegistry::instance()->editorForPath(source);
    if (editorType.isEmpty())
    {
        qWarning() << "SuEditorService: no editor is registered for" << source;
        return nullptr;
    }

    auto* creator = pluginManager->getPluginT<QcwViewCreator>(editorType);
    if (!creator)
    {
        qWarning() << "SuEditorService: the editor plugin is not loaded:" << editorType;
        return nullptr;
    }

    // Create without arguments so the creator does not open the pseudo path; openSnapshot()
    // installs the text and the read-only state afterwards.
    auto* editor = qobject_cast<SuEditor*>(creator->create(nullptr, true, {}));
    if (!editor)
    {
        return nullptr;
    }
    if (!editor->openSnapshot(snapshotPath, text, readOnlyReason))
    {
        delete editor;
        return nullptr;
    }

    const QString label = revisionLabel.isEmpty() ? revisionId.left(7) : revisionLabel;
    editor->setSnapshotTitle(QStringLiteral("%1/%2").arg(label, QFileInfo { source }.fileName()));

    SuEditorDecoration decoration;
    decoration.badge = QStringLiteral("[%1]").arg(label);
    decoration.toolTip = tr("Historical version of %1\nCommit %2\nThis version is read-only.")
                             .arg(QDir::toNativeSeparators(source), revisionId);
    editor->setFileDecoration(QStringLiteral("vcs-history"), decoration);

    QcwTabFolder* folder = impl->folderForOrigin(origin);
    if (!folder)
    {
        delete editor;
        return nullptr;
    }
    if (folder->addTab(editor, editor->windowTitle(), creator->defaultViewIcon()) < 0)
    {
        delete editor;
        return nullptr;
    }

    trackEditor(editor);
    impl->activateEditor(editor);
    impl->refreshTitles();
    // Deliberately no fileOpened(): a historical version is not a recent file.
    return editor;
}

SuEditor* SuEditorService::openFileAt(
    QWidget* origin, const QString& path, int line, int column, bool center, const QString& contextPath)
{
    return openFileRange(origin, path, line, column, line, column, {}, center, contextPath);
}

SuEditor* SuEditorService::openFileRange(QWidget* origin,
                                         const QString& path,
                                         int startLine,
                                         int startColumn,
                                         int endLine,
                                         int endColumn,
                                         const QString& matchedText,
                                         bool center,
                                         const QString& contextPath)
{
    SuEditor* editor = openFile(origin, path, contextPath);
    if (!editor)
    {
        return nullptr;
    }

    int start = editor->positionAt(startLine, startColumn);
    int end = editor->positionAt(endLine, endColumn);
    if (!matchedText.isEmpty() && startLine == endLine)
    {
        const int anchored = anchoredOffset(editor->text(), start, matchedText);
        if (anchored >= 0)
        {
            start = anchored;
            end = anchored + matchedText.size();
        }
    }

    if (end > start)
    {
        editor->revealRange(start, end);
    }
    else
    {
        editor->revealPosition(start, center);
    }

    return editor;
}

SuEditor* SuEditorService::editorForFile(const QString& path) const
{
    return impl->viewForPath(normalizedPath(path));
}

QString SuEditorService::filePathOf(SuEditor* editor) const
{
    return editor ? editor->filePath() : QString {};
}

QList<SuEditor*> SuEditorService::openEditors() const
{
    QList<SuEditor*> result = impl->editors.values();
    std::sort(result.begin(), result.end(), [](SuEditor* left, SuEditor* right)
    {
        return left->filePath() < right->filePath();
    });
    return result;
}

QList<SuEditor*> SuEditorService::editorsUnder(const QString& directoryPath) const
{
    const QString root = normalizedPath(directoryPath);
    if (root.isEmpty())
    {
        return {};
    }

    const QString prefix = root.endsWith(QLatin1Char { '/' }) ? root : root + QLatin1Char { '/' };
    QList<SuEditor*> result;
    for (SuEditor* editor : impl->editors)
    {
        const QString path = editor->filePath();
        if (!path.isEmpty() && path.startsWith(prefix))
        {
            result.append(editor);
        }
    }

    return result;
}

QT_END_NAMESPACE
