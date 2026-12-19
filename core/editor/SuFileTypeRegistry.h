// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

/**
 * @struct SuFileType
 * @brief One kind of file the IDE knows, and the suffixes or names that identify it.
 *
 * @details A type is normally claimed by suffix. An extension may contain dots, so a compound
 * suffix such as `cmake.in` is a suffix of its own; when several registered suffixes match,
 * the longest one wins. A build-system file whose suffix is shared with unrelated files is
 * claimed by its exact name instead: `CMakeLists.txt` has the builtin `txt` suffix, so a
 * suffix claim would steal every text file. The registry checks fileNames before extensions,
 * so an exact name always wins. A language that cannot express its files even that way may
 * also install contentScore: the registry reads a bounded head of an extension-less file and
 * asks each registered type for a confidence score. This is how C++ standard-library headers
 * (`vector`) and Qt forwarding headers (`QString`) are claimed even though they have no suffix
 * at all. The probe is only run for extension-less paths, so a `.txt` file is never
 * reclassified by content.
 */
struct SuFileType
{
    QString id;             // e.g. "cpp"
    QString name;           // e.g. "C/C++ Source File"
    QStringList extensions; // e.g. { "c", "cpp", "h", "hpp", "h.in" }; no leading dot, may contain dots
    QStringList fileNames;  // e.g. { "CMakeLists.txt" }; exact basename, case-sensitive

    /// True for text file types whose editor can also open arbitrary text files. A viewer for a
    /// binary format (for example the image viewer) sets this false so Open With does not offer
    /// it for unrelated text files.
    bool text { true };

    /**
     * @brief Confidence that an extension-less file is this type; 0 means "not this type".
     * @param path The absolute path, for path-based hints (an include directory, a toolchain
     *             layout). Never read the file again from inside the probe.
     * @param head At most the first 8 KiB of the file.
     * @details Several types may register a probe; the highest score wins, with the type id as
     * the deterministic tie-break (QMap order). The probe runs on the GUI thread when a file is
     * opened or a snapshot is highlighted, so it must be cheap and side-effect free.
     */
    std::function<int(const QString& path, const QByteArray& head)> contentScore;
};

/**
 * @class SuFileTypeRegistry
 * @brief The process-wide suffix -> editor view type map.
 *
 * @details Editor plugins claim file types in their doRegisterContributions() hook and the
 * editor service asks for a view type by path. A file no plugin claims falls back to the default
 * editor, which the generic editor plugin registers; without a default no file opens at all,
 * which is what a deployment without editor plugins should do.
 *
 * @note The registry is the only place that knows about suffixes; neither the document nor the
 * editor does.
 */
class GUSU_EXPORT SuFileTypeRegistry
{
public:
    static SuFileTypeRegistry* instance();

    /// Registers @p type; its id must not be empty. Re-registering an id replaces it.
    void registerFileType(const SuFileType& type);

    /// Makes @p editorId the editor for every suffix of @p fileTypeId.
    void associateEditor(const QString& fileTypeId, const QString& editorId);

    /// The view type used for files no association claims.
    void setDefaultEditor(const QString& editorId);
    QString defaultEditor() const;

    /// The file type id for @p path, or an empty string when nothing matches.
    /// An exact file name wins over a suffix. Suffix matching is case-insensitive and prefers
    /// the longest registered suffix, whose components may contain dots; extension-less files
    /// fall back to the registered content probes.
    QString fileTypeForPath(const QString& path) const;

    /// The editor view type for @p path: the association, else the default editor.
    QString editorForPath(const QString& path) const;

    /// The editor view types that can open arbitrary text files: the editors associated with
    /// text file types, plus the default editor. Binary-only viewers are excluded.
    QStringList textEditorTypes() const;

private:
    SuFileTypeRegistry() = default;

    QMap<QString, SuFileType> mFileTypes;
    QMap<QString, QString> mTypeEditors;
    QMap<QString, QString> mExtensionTypes;
    QMap<QString, QString> mFileNameTypes;
    QString mDefaultEditor;
};

QT_END_NAMESPACE
