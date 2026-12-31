// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuTextTypes.h"

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

class QTextDocument;
class SuDocumentPrivate;

/**
 * @class SuDocument
 * @brief The text of one file and its file semantics, independent of how it is displayed.
 *
 * @details Owns the QTextDocument, the file path, the text encoding, the byte order mark state
 * and the newline convention. Loading normalises the text to @c \\n for editing; saving writes
 * it back with the detected encoding, BOM and newline convention. An unknown or undecodable
 * encoding, a file above the editable size limit or an unreadable file opens read-only instead
 * of being guessed at.
 *
 * @par External changes
 * The file is watched while it has a path. After a short debounce a clean document reloads
 * itself; a modified one only emits externalChangeDetected() and leaves the decision to the
 * view. Saves temporarily ignore the watcher event they cause and re-arm the watch, because the
 * atomic replacement QSaveFile performs can drop the watch Qt held on the old inode.
 *
 * @par Ownership
 * The QTextDocument is a child of this object. A viewer binds it with
 * SuTextViewer::setDocument() and must not delete it: Qt's plain-text edit only owns a document
 * that is its own child. Destroy the viewer before this document.
 */
class GUSU_EXPORT SuDocument : public QObject
{
    Q_OBJECT
public:
    /// The newline convention writes back; the text itself is always normalized to @c \\n.
    enum class Newline
    {
        Lf,
        CrLf
    };

    explicit SuDocument(QObject* parent = nullptr);
    ~SuDocument() override;

    /// The text model; never null while the document exists.
    QTextDocument* document() const;

    /// The absolute path, or an empty string for a document that was never loaded or saved.
    QString path() const;

    bool isModified() const;
    void setModified(bool modified);

    /// True when load() had to refuse editing: invalid UTF-8, an unreadable file or a file
    /// above the editable size limit.
    bool isReadOnly() const;
    QString readOnlyReason() const;

    /// True for a document created by loadSnapshot(): no file is read or watched.
    bool isSnapshot() const;

    /**
     * @brief Loads @p text as an immutable snapshot under the pseudo path @p path.
     *
     * @details Used by the History view to show a file as it was in a commit. The path is a
     * display/type key only: nothing is read or watched, the document is marked read-only with
     * @p readOnlyReason, and save()/saveAs() therefore refuse. A later load() of a real path
     * clears the snapshot state.
     */
    void loadSnapshot(const QString& path, const QString& text, const QString& readOnlyReason);

    bool hasByteOrderMark() const;
    Newline newline() const;

    /// The canonical text encoding the current buffer was decoded with (for example "UTF-8", "GBK").
    QString encoding() const;

    /// The encoding as shown in the UI (the System entry names its concrete locale codec).
    QString encodingDisplayName() const;

    /// Loads @p path, replacing the current text and watch. A missing or unreadable file leaves
    /// an empty, read-only document that keeps the path; callers use the return value to show
    /// the reason.
    bool load(const QString& path);

    /// Writes the text to path(), keeping the BOM and newline convention.
    bool save(QString* error = nullptr);

    /// Writes the text to @p path and makes it the document's new path.
    bool saveAs(const QString& path, QString* error = nullptr);

    /// Reads the file at path() again, discarding unsaved changes. A read failure leaves the
    /// current buffer, modified state and path untouched and returns false.
    bool reload(QString* error = nullptr);

    /// Re-reads path() with @p encoding as an explicit override, discarding unsaved changes.
    bool reopenWithEncoding(const QString& encoding, QString* error = nullptr);

    /// Writes the current text after changing the document encoding to @p encoding.
    bool saveWithEncoding(const QString& encoding, QString* error = nullptr);

    /// Changes the document encoding for the next save and marks the buffer modified.
    bool convertToEncoding(const QString& encoding, QString* error = nullptr);

    /**
     * @brief Applies replacement edits to the buffer in one undo step.
     * @return The number of edits applied; an edit whose range no longer contains its
     *         @c expected text (or that overlaps an already applied edit) is skipped.
     * @details Read-only documents and empty edit lists return 0. The document is marked
     *          modified; saving remains the caller's decision. This is the shared
     *          implementation behind SuEditor::applyTextEdits() and Replace in Files.
     */
    int applyTextEdits(const QList<SuTextEdit>& edits);

    /// Applies @p edits, optionally skipping the expected-text check. The unchecked form is
    /// for a language-service answer the caller knows was computed for the current revision
    /// (for example after flushing didChange); it still refuses invalid or overlapping ranges.
    int applyTextEdits(const QList<SuTextEdit>& edits, bool validateExpected);

    /**
     * @brief Points the document at @p path without reading or writing it.
     *
     * @details Used when the file is renamed or moved outside the document: the buffer, the
     * modified state, the BOM, the newline convention and the read-only state stay as they
     * are, and only the path and the watch move. A later save writes to the new path.
     */
    void setPath(const QString& path);

    /// True when the document has a path but nothing exists at it (deleted or renamed away).
    bool isMissingOnDisk() const;

signals:
    void modifiedChanged(bool modified);
    void pathChanged(const QString& path);
    void readOnlyChanged(bool readOnly);

    /// The file changed on disk while the document has unsaved changes (or the file vanished),
    /// so reloading would lose work. The view decides between reload and keep.
    void externalChangeDetected();

    /// Emitted just before load()/reload() replaces the QTextDocument text. Consumers that hold
    /// QTextCursor positions into this document (for example breakpoint anchors) must drop them.
    void aboutToReload();

    /// Emitted after load()/reload() replaced the text (also after a failed read that cleared
    /// it). Cursors dropped in aboutToReload() can be rebuilt from persisted positions.
    void reloaded();

private:
    SuDocumentPrivate* impl;
};

QT_END_NAMESPACE
