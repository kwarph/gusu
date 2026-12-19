// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuFileTypeRegistry.h"

#include <QDebug>
#include <QFile>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{
/// The content probe only needs the declaration-heavy head of a header; a large generated file
/// must not be read whole to decide which editor opens it.
constexpr qint64 ContentProbeBytes = 8 * 1024;

QByteArray readHead(const QString& path)
{
    const QFileInfo info { path };
    if (!info.isFile())
    {
        return {};
    }

    QFile file { info.absoluteFilePath() };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }

    return file.read(ContentProbeBytes);
}
} // namespace

SuFileTypeRegistry* SuFileTypeRegistry::instance()
{
    static SuFileTypeRegistry registry;
    return &registry;
}

void SuFileTypeRegistry::registerFileType(const SuFileType& type)
{
    if (type.id.isEmpty())
    {
        qWarning() << "SuFileTypeRegistry: refusing a file type without an id";
        return;
    }

    // Re-registering replaces the old claims so a plugin reloaded in a test does not leave
    // stale entries behind.
    if (mFileTypes.contains(type.id))
    {
        const SuFileType previous = mFileTypes.value(type.id);
        for (const QString& extension : previous.extensions)
        {
            mExtensionTypes.remove(extension.toLower());
        }
        for (const QString& fileName : previous.fileNames)
        {
            mFileNameTypes.remove(fileName);
        }
    }

    mFileTypes.insert(type.id, type);
    for (const QString& extension : type.extensions)
    {
        mExtensionTypes.insert(extension.toLower(), type.id);
    }
    for (const QString& fileName : type.fileNames)
    {
        mFileNameTypes.insert(fileName, type.id);
    }
}

void SuFileTypeRegistry::associateEditor(const QString& fileTypeId, const QString& editorId)
{
    if (fileTypeId.isEmpty() || editorId.isEmpty())
    {
        qWarning() << "SuFileTypeRegistry: refusing an empty file type or editor id";
        return;
    }

    mTypeEditors.insert(fileTypeId, editorId);
}

void SuFileTypeRegistry::setDefaultEditor(const QString& editorId)
{
    mDefaultEditor = editorId;
}

QString SuFileTypeRegistry::defaultEditor() const
{
    return mDefaultEditor;
}

QString SuFileTypeRegistry::fileTypeForPath(const QString& path) const
{
    const QFileInfo fileInfo { path };
    // An exact name wins: CMakeLists.txt, meson.build and friends share a suffix with ordinary
    // documents. The match is case-sensitive, like the file systems the tools run on.
    const auto named = mFileNameTypes.constFind(fileInfo.fileName());
    if (named != mFileNameTypes.cend())
    {
        return named.value();
    }

    const QString fileName = fileInfo.fileName().toLower();
    const QString suffix = fileInfo.suffix().toLower();
    if (!suffix.isEmpty())
    {
        // Extensions may contain dots ("cmake.in"). Try every candidate from the leftmost dot
        // to the rightmost, so the longest registered suffix wins and a short suffix registered
        // by another type cannot steal a compound one.
        for (qsizetype dot = fileName.indexOf(QLatin1Char('.')); dot >= 0;
             dot = fileName.indexOf(QLatin1Char('.'), dot + 1))
        {
            const auto it = mExtensionTypes.constFind(fileName.mid(dot + 1));
            if (it != mExtensionTypes.cend())
            {
                return it.value();
            }
        }
        return {};
    }

    // No suffix: only a content probe can tell `<vector>` or `<QString>` apart from `LICENSE`.
    // The head is read once and shared by every probe; probes are asked in type-id order, and
    // the highest score wins so two languages cannot silently steal each other's files.
    QByteArray head;
    bool headRead = false;
    QString bestType;
    int bestScore = 0;
    for (auto type = mFileTypes.cbegin(); type != mFileTypes.cend(); ++type)
    {
        if (!type->contentScore)
        {
            continue;
        }

        if (!headRead)
        {
            head = readHead(path);
            headRead = true;
        }
        if (head.isEmpty())
        {
            break;
        }

        const int score = type->contentScore(path, head);
        if (score > bestScore)
        {
            bestScore = score;
            bestType = type.key();
        }
    }

    return bestType;
}

QString SuFileTypeRegistry::editorForPath(const QString& path) const
{
    const QString fileTypeId = fileTypeForPath(path);
    if (!fileTypeId.isEmpty())
    {
        return mTypeEditors.value(fileTypeId);
    }

    return mDefaultEditor;
}

QStringList SuFileTypeRegistry::textEditorTypes() const
{
    QStringList editors;
    for (auto type = mFileTypes.cbegin(); type != mFileTypes.cend(); ++type)
    {
        if (!type->text)
        {
            continue;
        }

        const QString editorId = mTypeEditors.value(type.key());
        if (!editorId.isEmpty() && !editors.contains(editorId))
        {
            editors.append(editorId);
        }
    }
    if (!mDefaultEditor.isEmpty() && !editors.contains(mDefaultEditor))
    {
        editors.append(mDefaultEditor);
    }
    return editors;
}

QT_END_NAMESPACE
