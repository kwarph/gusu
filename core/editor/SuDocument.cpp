// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDocument.h"

#include "SuTextEncoding.h"

#include <QDateTime>
#include <algorithm>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSaveFile>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QThread>
#include <QTimer>

QT_BEGIN_NAMESPACE

namespace
{
// Editing a file this large in a plain text widget is not practical, so it opens read-only
// instead of appearing to work.
constexpr qint64 MaxEditableBytes { 32LL * 1024 * 1024 };
constexpr int ExternalChangeDebounceMs { 200 };
constexpr qint64 SelfSaveGuardMs { 750 };

QString absolutePath(const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }

    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}
} // namespace

class SuDocumentPrivate
{
public:
    explicit SuDocumentPrivate(SuDocument* owner);

    void setReadOnlyState(bool readOnly, const QString& reason);
    void watchPath();
    void scheduleExternalCheck();
    void handleExternalChange();
    bool readFile(const QString& path, QString* error, bool preserveOnFailure, const QString& forcedEncoding = {});
    bool writeFile(const QString& path, QString* error);

public:
    SuDocument* owner;
    QTextDocument* document { nullptr };
    QFileSystemWatcher* watcher { nullptr };
    QTimer* changeTimer { nullptr };
    QString path;
    QString readOnlyReason;
    SuDocument::Newline newline { SuDocument::Newline::Lf };
    QString encoding { QStringLiteral("UTF-8") };
    bool hasBom { false };
    bool encodingExplicit { false };
    bool readOnly { false };
    bool snapshot { false };
    qint64 ignoreChangesUntilMs { 0 };
};

SuDocumentPrivate::SuDocumentPrivate(SuDocument* owner) :
    owner { owner },
    document { new QTextDocument { owner } },
    watcher { new QFileSystemWatcher { owner } },
    changeTimer { new QTimer { owner } }
{
    changeTimer->setSingleShot(true);
    changeTimer->setInterval(ExternalChangeDebounceMs);

    QObject::connect(document, &QTextDocument::modificationChanged, owner, &SuDocument::modifiedChanged);
    QObject::connect(changeTimer, &QTimer::timeout, owner, [this]()
    {
        handleExternalChange();
    });
    QObject::connect(watcher, &QFileSystemWatcher::fileChanged, owner, [this](const QString& changedPath)
    {
        if (changedPath != path)
        {
            return;
        }

        scheduleExternalCheck();
    });
}

bool SuDocumentPrivate::readFile(const QString& filePath,
                                 QString* error,
                                 bool preserveOnFailure,
                                 const QString& forcedEncoding)
{
    QFile file { filePath };
    if (!file.open(QIODevice::ReadOnly))
    {
        const QString message = SuDocument::tr("Cannot read %1: %2").arg(filePath, file.errorString());
        if (error)
        {
            *error = message;
        }
        if (!preserveOnFailure)
        {
            snapshot = false;
            emit owner->aboutToReload();
            document->clear();
            document->setModified(false);
            setReadOnlyState(true, message);
            watchPath();
            emit owner->reloaded();
        }
        return false;
    }

    snapshot = false;
    emit owner->aboutToReload();

    QByteArray bytes = file.readAll();
    file.close();

    const bool tooLarge = bytes.size() > MaxEditableBytes;
    const QString fallback = forcedEncoding.isEmpty() ? SuTextEncoding::defaultForPath(filePath) : forcedEncoding;
    const SuTextEncoding::Decoded decoded = SuTextEncoding::decode(bytes, fallback, !forcedEncoding.isEmpty());
    QString text = decoded.text;
    hasBom = decoded.hasBom;
    encoding = decoded.encoding;
    encodingExplicit = !forcedEncoding.isEmpty();

    const int crlfCount = text.count(QLatin1String { "\r\n" });
    const int totalLfCount = text.count(QLatin1Char { '\n' });
    const int lfCount = totalLfCount - crlfCount;
    newline = (crlfCount > 0 && crlfCount >= lfCount) ? SuDocument::Newline::CrLf : SuDocument::Newline::Lf;
    if (bytes.isEmpty())
    {
        newline = SuTextEncoding::newFileLineEnding() == QLatin1String("CRLF") ? SuDocument::Newline::CrLf :
                                                                                 SuDocument::Newline::Lf;
    }
    if (crlfCount > 0)
    {
        text.replace(QLatin1String { "\r\n" }, QLatin1String { "\n" });
    }

    // A watcher event on a file whose content still matches the clean buffer must not touch the
    // text: setPlainText() drops the undo history and moves the caret to the start. A fresh
    // empty document skips the comparison, which otherwise copies a multi-megabyte file again.
    if ((document->isEmpty() && !document->isModified()) || document->isModified() || document->toPlainText() != text)
    {
        document->setPlainText(text);
    }
    document->setModified(false);

    if (!decoded.ok)
    {
        setReadOnlyState(true, SuDocument::tr("The file could not be decoded as %1, so it opens read-only.")
                                   .arg(SuTextEncoding::displayName(decoded.encoding)));
    }
    else if (tooLarge)
    {
        setReadOnlyState(true, SuDocument::tr("The file is larger than 32 MB, so it opens read-only."));
    }
    else
    {
        setReadOnlyState(false, {});
    }

    watchPath();
    emit owner->reloaded();
    return true;
}

bool SuDocumentPrivate::writeFile(const QString& filePath, QString* error)
{
    QString text = document->toPlainText();
    if (newline == SuDocument::Newline::CrLf)
    {
        text.replace(QLatin1String { "\n" }, QLatin1String { "\r\n" });
    }

    bool encoded = false;
    QString encodingError;
    const QByteArray bytes = SuTextEncoding::encode(text, encoding, hasBom, &encoded, &encodingError);
    if (!encoded)
    {
        if (error)
        {
            *error = encodingError;
        }
        return false;
    }

    QString writeError;
    const auto writeOnce = [&]() -> bool
    {
        QSaveFile file { filePath };
        if (!file.open(QIODevice::WriteOnly))
        {
            writeError = file.errorString();
            return false;
        }
        if (file.write(bytes) != bytes.size() || !file.commit())
        {
            writeError = file.errorString();
            return false;
        }
        writeError.clear();
        return true;
    };

    bool saved = writeOnce();
#if defined(Q_OS_WIN)
    // Windows scanners and file watchers can briefly deny access to a just-replaced file.
    // Retry the atomic replace with a short backoff instead of losing the user's save.
    for (int attempt = 1; !saved && attempt < 5; ++attempt)
    {
        QThread::msleep(30 * (1 << (attempt - 1)));
        saved = writeOnce();
    }
#endif
    if (!saved)
    {
        if (error)
        {
            *error = SuDocument::tr("Cannot write %1: %2").arg(filePath, writeError);
        }
        return false;
    }

    // The atomic replace behind QSaveFile can look like a foreign change and can also drop the
    // watch on the old inode; a short guard plus a fresh watch keeps our own save quiet.
    ignoreChangesUntilMs = QDateTime::currentMSecsSinceEpoch() + SelfSaveGuardMs;
    watchPath();
    document->setModified(false);
    return true;
}

void SuDocumentPrivate::setReadOnlyState(bool readOnlyNow, const QString& reason)
{
    const bool changed = readOnly != readOnlyNow;
    readOnly = readOnlyNow;
    readOnlyReason = reason;
    if (changed)
    {
        emit owner->readOnlyChanged(readOnly);
    }
}

void SuDocumentPrivate::watchPath()
{
    const QStringList watched = watcher->files();
    if (!watched.isEmpty())
    {
        watcher->removePaths(watched);
    }

    if (!snapshot && !path.isEmpty() && QFileInfo::exists(path))
    {
        watcher->addPath(path);
    }
}

void SuDocumentPrivate::scheduleExternalCheck()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now < ignoreChangesUntilMs)
    {
        watchPath();
        changeTimer->start(static_cast<int>(ignoreChangesUntilMs - now));
        return;
    }

    // QFileSystemWatcher drops a path when the file is replaced or removed; re-arm it before the
    // debounce so a second change inside the same window is not missed.
    if (!watcher->files().contains(path) && QFileInfo::exists(path))
    {
        watcher->addPath(path);
    }

    changeTimer->start();
}

void SuDocumentPrivate::handleExternalChange()
{
    if (path.isEmpty())
    {
        return;
    }

    if (!QFileInfo::exists(path))
    {
        emit owner->externalChangeDetected();
        return;
    }

    if (document->isModified())
    {
        emit owner->externalChangeDetected();
        return;
    }

    QString error;
    if (!owner->reload(&error))
    {
        emit owner->externalChangeDetected();
    }
}

SuDocument::SuDocument(QObject* parent) :
    QObject { parent }, impl { new SuDocumentPrivate { this } }
{
    impl->encoding = SuTextEncoding::workspaceDefaultEncoding();
    impl->newline = SuTextEncoding::newFileLineEnding() == QLatin1String("CRLF") ? Newline::CrLf : Newline::Lf;
    impl->hasBom = SuTextEncoding::defaultBomForNewFile(impl->encoding);
}

SuDocument::~SuDocument()
{
    delete impl;
}

QTextDocument* SuDocument::document() const
{
    return impl->document;
}

QString SuDocument::path() const
{
    return impl->path;
}

bool SuDocument::isModified() const
{
    return impl->document->isModified();
}

void SuDocument::setModified(bool modified)
{
    impl->document->setModified(modified);
}

bool SuDocument::isReadOnly() const
{
    return impl->readOnly;
}

QString SuDocument::readOnlyReason() const
{
    return impl->readOnlyReason;
}

bool SuDocument::isSnapshot() const
{
    return impl->snapshot;
}

bool SuDocument::hasByteOrderMark() const
{
    return impl->hasBom;
}

SuDocument::Newline SuDocument::newline() const
{
    return impl->newline;
}

QString SuDocument::encoding() const
{
    return impl->encoding;
}

QString SuDocument::encodingDisplayName() const
{
    return SuTextEncoding::displayName(impl->encoding);
}

bool SuDocument::load(const QString& path)
{
    const QString absolute = absolutePath(path);
    if (absolute.isEmpty())
    {
        return false;
    }

    if (absolute != impl->path)
    {
        impl->path = absolute;
        emit pathChanged(impl->path);
    }

    return impl->readFile(absolute, nullptr, false);
}

bool SuDocument::save(QString* error)
{
    if (impl->path.isEmpty())
    {
        if (error)
        {
            *error = tr("The document has no file path yet.");
        }

        return false;
    }

    if (impl->readOnly)
    {
        if (error)
        {
            *error = impl->readOnlyReason;
        }

        return false;
    }

    return impl->writeFile(impl->path, error);
}

bool SuDocument::saveAs(const QString& path, QString* error)
{
    const QString absolute = absolutePath(path);
    if (absolute.isEmpty())
    {
        if (error)
        {
            *error = tr("The file path is empty.");
        }

        return false;
    }

    if (impl->readOnly)
    {
        if (error)
        {
            *error = impl->readOnlyReason;
        }

        return false;
    }

    const bool untitled = impl->path.isEmpty();
    const QString previousEncoding = impl->encoding;
    const bool previousBom = impl->hasBom;
    if (untitled && !impl->encodingExplicit)
    {
        impl->encoding = SuTextEncoding::defaultForPath(absolute);
        impl->hasBom = SuTextEncoding::defaultBomForNewFile(impl->encoding);
    }

    if (!impl->writeFile(absolute, error))
    {
        if (untitled && !impl->encodingExplicit)
        {
            impl->encoding = previousEncoding;
            impl->hasBom = previousBom;
        }
        return false;
    }

    if (absolute != impl->path)
    {
        impl->path = absolute;
        impl->watchPath();
        emit pathChanged(impl->path);
    }

    return true;
}

void SuDocument::setPath(const QString& path)
{
    const QString absolute = absolutePath(path);
    if (absolute.isEmpty() || absolute == impl->path)
    {
        return;
    }

    impl->path = absolute;
    impl->watchPath();
    emit pathChanged(impl->path);
}

bool SuDocument::isMissingOnDisk() const
{
    // A snapshot's pseudo path is intentionally not on disk; it is not a lost file.
    return !impl->snapshot && !impl->path.isEmpty() && !QFileInfo::exists(impl->path);
}

int SuDocument::applyTextEdits(const QList<SuTextEdit>& edits)
{
    return applyTextEdits(edits, true);
}

int SuDocument::applyTextEdits(const QList<SuTextEdit>& edits, bool validateExpected)
{
    if (!impl || !impl->document || impl->readOnly || edits.isEmpty())
    {
        return 0;
    }

    struct ResolvedEdit
    {
        int start { 0 };
        int end { 0 };
        QString expected;
        QString replacement;
    };

    const auto positionFor = [document = impl->document](const SuTextPosition& position)
    {
        const QTextBlock block = document->findBlockByNumber(qMax(0, position.line));
        if (!block.isValid())
        {
            return -1;
        }
        return block.position() + qBound(0, position.character, qMax(0, block.length() - 1));
    };

    QList<ResolvedEdit> resolved;
    resolved.reserve(edits.size());
    for (const SuTextEdit& edit : edits)
    {
        const int start = positionFor(edit.range.start);
        const int end = positionFor(edit.range.end);
        if (start < 0 || end < start || (validateExpected && edit.expected.isEmpty() && end != start))
        {
            continue;
        }

        ResolvedEdit value;
        value.start = start;
        value.end = end;
        value.expected = edit.expected;
        value.replacement = edit.replacement;
        resolved.append(value);
    }

    // Apply right-to-left so an earlier edit does not shift the positions of a later one. An
    // edit that overlaps one already applied to its right is skipped.
    std::sort(resolved.begin(), resolved.end(), [](const ResolvedEdit& left, const ResolvedEdit& right)
    {
        return left.start != right.start ? left.start > right.start : left.end > right.end;
    });

    // QTextCursor::selectedText() renders a paragraph separator as U+2029 while callers build
    // expected text from QTextDocument::toPlainText(), which uses '\n'. Comparing the two
    // directly made every multi-line edit fail the check: one formatting answer then applied
    // only its single-line edits, and the retry in the caller applied the whole set again on
    // top of that partial result. Normalize before comparing.
    const auto selectedText = [](const QTextCursor& cursor)
    {
        QString text = cursor.selectedText();
        text.replace(QChar::ParagraphSeparator, QLatin1Char { '\n' });
        return text;
    };

    if (validateExpected)
    {
        // All-or-nothing: a caller that passes expected text wants the described revision, not
        // a subset of it. Applying some edits and skipping others leaves the document in a
        // state no caller can retry against the original ranges.
        int nextStart = impl->document->characterCount();
        bool valid = resolved.size() == edits.size();
        for (const ResolvedEdit& edit : resolved)
        {
            if (!valid || edit.end > nextStart)
            {
                valid = false;
                break;
            }
            QTextCursor selection { impl->document };
            selection.setPosition(edit.start);
            selection.setPosition(edit.end, QTextCursor::KeepAnchor);
            if (selectedText(selection) != edit.expected)
            {
                valid = false;
                break;
            }
            nextStart = edit.start;
        }
        if (!valid)
        {
            return 0;
        }
    }

    int applied = 0;
    int nextStart = impl->document->characterCount();
    QTextCursor editBlock { impl->document };
    if (!resolved.isEmpty())
    {
        // The group's cursor is what Qt's undo uses to restore the caret; a cursor at position 0
        // would send the reader to the start of the file. Anchor on the first edit in document
        // order (resolved is sorted right-to-left).
        editBlock.setPosition(resolved.last().start);
    }
    editBlock.beginEditBlock();
    for (const ResolvedEdit& edit : resolved)
    {
        if (edit.end > nextStart)
        {
            continue;
        }

        QTextCursor selection { impl->document };
        selection.setPosition(edit.start);
        selection.setPosition(edit.end, QTextCursor::KeepAnchor);
        if (validateExpected && selectedText(selection) != edit.expected)
        {
            continue;
        }

        selection.insertText(edit.replacement);
        nextStart = edit.start;
        ++applied;
    }
    editBlock.endEditBlock();

    if (applied > 0)
    {
        impl->document->setModified(true);
    }
    return applied;
}

void SuDocument::loadSnapshot(const QString& path, const QString& text, const QString& readOnlyReason)
{
    if (!impl)
    {
        return;
    }

    emit aboutToReload();
    impl->snapshot = true;
    impl->path = absolutePath(path);
    impl->encoding = QStringLiteral("UTF-8");
    impl->hasBom = false;
    impl->encodingExplicit = false;
    impl->newline = Newline::Lf;
    impl->document->setPlainText(text);
    impl->document->setModified(false);
    impl->setReadOnlyState(true, readOnlyReason);
    // Removes a watch from the document this editor may have shown before; the pseudo path is
    // never watched.
    impl->watchPath();
    emit reloaded();
}

bool SuDocument::reload(QString* error)
{
    if (impl->snapshot)
    {
        if (error)
        {
            *error = tr("A historical version cannot be reloaded.");
        }
        return false;
    }

    if (impl->path.isEmpty())
    {
        if (error)
        {
            *error = tr("The document has no file path yet.");
        }

        return false;
    }

    return impl->readFile(impl->path, error, true, impl->encodingExplicit ? impl->encoding : QString {});
}

bool SuDocument::reopenWithEncoding(const QString& encoding, QString* error)
{
    if (impl->path.isEmpty())
    {
        if (error)
        {
            *error = tr("The document has no file path yet.");
        }
        return false;
    }
    const QString canonical = SuTextEncoding::canonicalName(encoding);
    if (canonical.isEmpty())
    {
        if (error)
        {
            *error = tr("Unknown text encoding: %1").arg(encoding);
        }
        return false;
    }
    return impl->readFile(impl->path, error, true, canonical);
}

bool SuDocument::saveWithEncoding(const QString& encoding, QString* error)
{
    if (impl->path.isEmpty())
    {
        if (error)
        {
            *error = tr("The document has no file path yet.");
        }
        return false;
    }
    if (impl->readOnly)
    {
        if (error)
        {
            *error = impl->readOnlyReason;
        }
        return false;
    }
    const QString canonical = SuTextEncoding::canonicalName(encoding);
    if (canonical.isEmpty())
    {
        if (error)
        {
            *error = tr("Unknown text encoding: %1").arg(encoding);
        }
        return false;
    }

    const QString previousEncoding = impl->encoding;
    const bool previousBom = impl->hasBom;
    const bool previousExplicit = impl->encodingExplicit;
    impl->encoding = canonical;
    if (canonical != previousEncoding)
    {
        impl->hasBom = SuTextEncoding::defaultBomForNewFile(canonical);
    }
    impl->encodingExplicit = true;
    if (!impl->writeFile(impl->path, error))
    {
        impl->encoding = previousEncoding;
        impl->hasBom = previousBom;
        impl->encodingExplicit = previousExplicit;
        return false;
    }
    return true;
}

bool SuDocument::convertToEncoding(const QString& encoding, QString* error)
{
    if (impl->readOnly)
    {
        if (error)
        {
            *error = impl->readOnlyReason;
        }
        return false;
    }
    const QString canonical = SuTextEncoding::canonicalName(encoding);
    if (canonical.isEmpty())
    {
        if (error)
        {
            *error = tr("Unknown text encoding: %1").arg(encoding);
        }
        return false;
    }
    if (canonical == impl->encoding)
    {
        return false;
    }
    impl->encoding = canonical;
    impl->hasBom = SuTextEncoding::defaultBomForNewFile(canonical);
    impl->encodingExplicit = true;
    impl->document->setModified(true);
    return true;
}

QT_END_NAMESPACE
