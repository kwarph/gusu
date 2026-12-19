// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuPathChangeSink.h"
#include "SuService.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

class SuEditor;
class SuEditorServicePrivate;
class QWidget;

/**
 * @class SuEditorService
 * @brief The application-wide editor service: turns "open this file" into a tab.
 *
 * @details The service maps a path to a view type through SuFileTypeRegistry, creates the view
 * through QcwPluginManager, tracks every editor a plugin builds (including the ones session
 * restore builds without going through openFile), and answers path lookups. It lives in
 * gusucore because no editor plugin can own the dispatcher once there is more than one.
 *
 * @par One class, not an interface plus an implementation
 * The service has exactly one implementation and no substitution point: it is the concrete
 * class registered as a SuService, and consumers depend on it directly. The internal state stays
 * behind a pimpl, so adding members does not change its layout for plugins. A second
 * implementation — a test double or an alternative backend — is the signal to split it into a
 * contract plus `SuEditorServiceImpl`, keeping this name for the contract.
 *
 * @par Lifecycle is host-managed
 * initialize(), start() and stop() are called by SuWorkbench and SuServices only. Views and
 * plugins must never call them; they reach the service through
 * `SuServices::get<SuEditorService>()`.
 *
 * @par Origin
 * Every call that creates or shows a tab takes an @c origin widget — usually the view that
 * asked, e.g. the Project tree. The service resolves the window from it and adds the tab to
 * that window's shared folder; the origin is never cached.
 */
class GUSU_EXPORT SuEditorService : public QObject, public SuService, public SuPathChangeSink
{
    Q_OBJECT
public:
    explicit SuEditorService(QObject* parent = nullptr);
    ~SuEditorService() override;

    // --- SuService ---------------------------------------------------------------------

    QString serviceName() const override;
    void stop() override;

    // --- Editor API --------------------------------------------------------------------

    /// Registers an editor a plugin built; called from the creator's doCreate().
    void trackEditor(SuEditor* editor);

    /**
     * @brief Opens @p path in @p origin's window, or activates the tab that already shows it.
     * @param contextPath The document the open came from (a Go to Definition / include
     *        navigation). The created editor passes it to its language support so an external
     *        header is parsed with the source project's language context. Empty keeps the
     *        normal per-file behavior.
     * @return The editor, or nullptr when no editor plugin claims the file.
     */
    SuEditor* openFile(QWidget* origin, const QString& path, const QString& contextPath = {});

    /**
     * @brief Opens @p path with an explicitly requested editor type.
     *
     * @details The path's registered editor is bypassed. When the file is already open in a
     * different editor, the normal close confirmation runs first and the old editor is removed
     * before the requested one is created; asking for the same type just activates the tab.
     * The open is asynchronous when an existing editor has to be closed, so there is no return
     * value. An empty @p editorType falls back to the registered default.
     */
    void openFileWithEditor(QWidget* origin,
                            const QString& path,
                            const QString& editorType,
                            const QString& contextPath = {});

    /**
     * @brief Opens @p text read-only as a historical version of @p sourcePath.
     * @return The editor, or nullptr when no editor plugin claims the file or the editor does
     *         not support snapshots.
     *
     * @details The tab gets a pseudo path under `\.gusu-history-<revisionId>/<basename>` and a
     * `[<revisionLabel>]` badge; nothing is written to disk, no file is watched, no language
     * service is attached, and the document refuses edits/saves. A second call for the same
     * source path and revision reuses/activates the tab. It deliberately does not emit
     * fileOpened(), so historical versions never enter the recent-files list.
     */
    SuEditor* openSnapshot(QWidget* origin,
                           const QString& sourcePath,
                           const QString& revisionId,
                           const QString& revisionLabel,
                           const QString& text,
                           const QString& readOnlyReason);

signals:
    /// A file was opened or re-activated through openFile(). Recent-files tracking consumes
    /// this; session restore creates tabs through trackEditor() and does not emit it.
    void fileOpened(const QString& path);

public:
    /// Opens @p path and puts the cursor at a 1-based @p line and @p column.
    /// @param center Also center the target line vertically (Go to Definition uses this).
    SuEditor* openFileAt(QWidget* origin,
                         const QString& path,
                         int line,
                         int column,
                         bool center = false,
                         const QString& contextPath = {});

    /**
     * @brief Opens @p path and reveals a 1-based range.
     * @details The editor selects the range and centers its line. A range whose end is not after
     * its start degrades to the plain openFileAt() behavior. Search results use it; Problems
     * still uses openFileAt() because a diagnostic location carries no selectable range.
     *
     * A search result is a snapshot, so a file edited after the search can make the recorded
     * columns point one or more characters away from the hit. When @p matchedText is given,
     * the editor selects the nearest occurrence of that text on the recorded line instead of
     * the stale columns; it falls back to the columns when the text is no longer there.
     */
    SuEditor* openFileRange(QWidget* origin,
                            const QString& path,
                            int startLine,
                            int startColumn,
                            int endLine,
                            int endColumn,
                            const QString& matchedText = {},
                            bool center = false,
                            const QString& contextPath = {});

    /// The open editor showing @p path, or nullptr.
    SuEditor* editorForFile(const QString& path) const;

    /// Every open editor, ordered by path. Used by the Find in Files "Files opened in editors"
    /// scope; the service still owns none of them.
    QList<SuEditor*> openEditors() const;

    QString filePathOf(SuEditor* editor) const;

    /// The open editors whose path is inside @p directoryPath (for example a project root).
    QList<SuEditor*> editorsUnder(const QString& directoryPath) const;

    /// The file or directory @p oldPath moved to @p newPath: every open editor below it takes
    /// the new path and keeps its buffer, document state and undo history.
    void remapPaths(const QString& oldPath, const QString& newPath);

    /// Saves every modified editor. Returns false and appends the failures to @p failures when
    /// one save fails; the remaining editors are still saved.
    bool saveAll(QStringList* failures = nullptr);

    /// Closes the tabs of every editor under @p paths. The caller has already asked them
    /// (see prepareRemoval()); nothing is written here.
    void closeEditorsUnder(const QStringList& paths);

    // --- SuPathChangeSink ---------------------------------------------------------------

    /// Asks editors under @p paths to discard or cancel their buffers, one by one, in path
    /// order. The file is about to be deleted, so this never offers Save; @p done receives false
    /// as soon as one of them cancels.
    void prepareRemoval(const QStringList& paths, std::function<void(bool)> done) override;

    void pathsMoved(const QString& oldPath, const QString& newPath) override;
    void pathsRemoved(const QStringList& paths) override;

private:
    SuEditorServicePrivate* impl;
};

QT_END_NAMESPACE
