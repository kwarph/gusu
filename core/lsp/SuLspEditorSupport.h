// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuLanguageTypes.h"

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

class QTextDocument;
class SuDocument;
class SuLanguageService;
class SuLspEditorSupportPrivate;
class SuTextViewer;

/**
 * @class SuLspEditorSupport
 * @brief The language-server half of one text editor: document synchronization, hover,
 * go to definition, completion, find references and the reference-based rename start.
 *
 * @details A language editor creates one support object for its document (and, when it wants
 * the language UI, its viewer). The support owns the path/version state of the open document,
 * reports full-text changes to the language service, closes the document when the editor is
 * destroyed or the path changes, and turns the service's request answers into editor UI:
 * hover tooltips, definition navigation and completion candidates. It never discovers a
 * project root and never starts a process; it only calls the SuLanguageService contract.
 *
 * A support without a service is inert. A support without a viewer still synchronizes the
 * document but installs no event filters and shows no UI, which keeps headless tests simple.
 *
 * The viewer must outlive the support; the editor destroys the support first. The support
 * removes its event filters in its destructor because a viewer still tearing down would
 * otherwise call back into a destroyed collaborator.
 */
class GUSU_EXPORT SuLspEditorSupport : public QObject
{
    Q_OBJECT
public:
    explicit SuLspEditorSupport(SuDocument* document, SuTextViewer* viewer = nullptr, QObject* parent = nullptr);
    ~SuLspEditorSupport() override;

    /// Attaches @p service; nullptr detaches, closes the current document and drops UI state.
    void setLanguageService(SuLanguageService* service);
    SuLanguageService* languageService() const;

    /**
     * @brief Sets the document whose language context this document inherits.
     * @details An editor opened by navigation (Go to Definition) passes the source document's
     * path here before documentOpened(). The service can then attach the target to the source
     * project's server session, so a system/Qt header is parsed with the project's include
     * paths instead of a freshly discovered, unrelated root. Empty keeps the normal discovery.
     */
    void setContextPath(const QString& contextPath);

    /// Called by the editor after a document was loaded, with the path now shown.
    void documentOpened();

    /// Called by the editor after the document was written to disk.
    void documentSaved();

    /// Called by the editor after the document moved to another path (Save As or rename).
    void documentPathChanged(const QString& oldPath, const QString& newPath);

    /// Called by the editor before the document is replaced or destroyed.
    void documentClosed();

    /// Requests the definition at the current cursor position.
    void goToDefinition();

    /// Requests the definition at a zero-based document character @p position.
    void goToDefinitionAt(int position);

    /// Requests completion at the current cursor and shows the popup when items arrive.
    void triggerCompletion();

    /// Requests the references at the current cursor and shows them in the Search Results panel.
    void findReferences();

    /// Requests the references at a zero-based document character @p position.
    void findReferencesAt(int position);

    /// Starts a rename at the current cursor: requests the references and shows them in the
    /// Search Results panel with a "Rename to:" field. The panel applies the new name to the
    /// shown ranges; no language-server rename request is sent.
    void renameSymbol();

    /// Requests formatting for the whole document. Returns false when no request was sent
    /// (not synchronizing, or one is already in flight).
    bool formatDocument();

    /// Requests formatting for the current selection, or the whole document when nothing is
    /// selected. Returns false when no request was sent.
    bool formatSelection();

    /// Requests quick fixes/refactors at the cursor (or the current selection) and shows the
    /// actions in a popup menu.
    void showCodeActions();

    /// Whether the completion popup is currently visible; useful for headless tests.
    bool isCompletionVisible() const;

    bool isSynchronizing() const;
    QString synchronizedPath() const;

signals:
    /**
     * @brief The semantic occurrences for the identifier under the cursor or selection.
     * @details Empty means "clear": the caret left an identifier, the document was edited, or
     * the language service is gone. The editor that owns the occurrences applies these ranges;
     * the support does not draw them itself.
     */
    void occurrencesReady(const QList<SuDocumentHighlight>& highlights);

    /// Emitted whenever a formatting request started by this support finishes, including
    /// cancellation/failure. @c changed is true only when edits were applied.
    void formattingFinished(bool applied, bool changed);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void handleContentsChanged();
    void startSync();
    void stopSync();

private:
    SuLspEditorSupportPrivate* impl;
};

QT_END_NAMESPACE
