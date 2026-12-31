// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuPathGlob.h"

#include <QByteArray>
#include <QLatin1String>
#include <QList>
#include <QString>
#include <QStringList>
#include <memory>

QT_BEGIN_NAMESPACE

/**
 * @struct SuTextEncoding
 * @brief Text-file encoding names, byte-order marks, decoding and encoding.
 *
 * @details The editor keeps text in UTF-16 (QString); this is the boundary that converts the
 * bytes of a file. UTF-8, UTF-16, UTF-32, Latin-1 and the system locale codec use Qt's built-in
 * converters; the legacy encodings exposed by QTextCodec come from the Qt Core5Compat module.
 * The canonical names are stable setting values ("UTF-8", "UTF-16LE", "System", "GBK", ...).
 *
 * Detection order is: a BOM; the project or workspace default for an all-ASCII/empty file; a
 * UTF-16 NUL pattern; an explicit non-UTF-8 default; strict UTF-8 when the default is UTF-8;
 * then the default as fallback. The project/workspace default for a path comes from
 * defaultForPath(): the first matching project path rule, then the project encoding, then the
 * workspace default. A file that cannot be decoded stays read-only rather than being guessed at.
 */
struct GUSU_EXPORT SuTextEncoding
{
    /// One project path rule. Globs are matched against the project-relative path.
    struct Rule
    {
        QString pattern;
        QString encoding;
        SuPathGlob glob;
    };

    /// One project's encoding fallback and path rules, captured for use without the project manager.
    struct ProjectRules
    {
        QString root;
        QString fallbackEncoding;
        QList<Rule> rules;
    };

    /// A snapshot of every project's rules plus the workspace default; copyable across threads.
    struct Snapshot
    {
        QString workspaceDefaultEncoding;
        QList<ProjectRules> projects;
    };
    /// The workspace setting for build, run and toolchain output.
    static constexpr QLatin1String ToolEncodingKey { "gusu/tools/encoding" };

    /// The result of decoding a file: the text plus the encoding and BOM that produced it.
    struct Decoded
    {
        QString text;
        QString encoding;
        bool hasBom { false };
        bool ok { false };
    };

    /// The encoding choices offered in the UI, in a stable display order.
    static QStringList availableEncodings();

    /// The canonical name for @p name, or empty when no codec is known for it.
    static QString canonicalName(const QString& name);

    /// @p name as shown in the UI; the System entry names the concrete locale codec.
    static QString displayName(const QString& name);

    /// The canonical encoding named by a BOM at the start of @p bytes, or empty.
    static QString bomEncoding(const QByteArray& bytes);

    /// Decodes @p bytes. @p forceEncoding uses @p fallbackEncoding without detection.
    static Decoded decode(const QByteArray& bytes, const QString& fallbackEncoding, bool forceEncoding = false);

    /// Encodes @p text with @p encoding and an optional BOM; false when the encoding cannot represent it.
    static QByteArray
    encode(const QString& text, const QString& encoding, bool hasBom, bool* ok = nullptr, QString* error = nullptr);

    /// Parses the JSON rule array stored in a project setting; invalid entries are skipped.
    static QList<Rule> parseRules(const QString& json);

    /// Serializes @p rules as a compact JSON array, skipping invalid entries.
    static QString serializeRules(const QList<Rule>& rules);

    /// The first rule whose glob matches @p relativePath, or empty when none matches.
    static QString encodingForRules(const QList<Rule>& rules, const QString& relativePath);

    /// True for UTF-16 and UTF-32 encodings, whose byte stream contains NUL code units.
    static bool isWideEncoding(const QString& encoding);

    /// Captures the workspace default and every project's fallback and rules. Call on the GUI thread.
    static Snapshot snapshot();

    /// Resolves @p path against @p snapshot without touching QSettings or the project manager.
    static QString encodingForPath(const Snapshot& snapshot, const QString& path);

    /// The project rule/encoding, else the workspace default, else UTF-8.
    static QString defaultForPath(const QString& path);

    /// The workspace default encoding, or UTF-8 when it is unset/unknown.
    static QString workspaceDefaultEncoding();

    /// The BOM policy for a file created in @p encoding.
    static bool defaultBomForNewFile(const QString& encoding);

    /// The configured newline convention for new files: "LF" or "CRLF".
    static QString newFileLineEnding();

    /// The encoding used for build/run/toolchain output; the system locale codec unless configured.
    static QString toolEncoding();

    /// Decodes one complete tool output chunk with @ref toolEncoding().
    static QString decodeToolOutput(const QByteArray& bytes);
};

class SuTextStreamDecoderPrivate;

/**
 * @class SuTextStreamDecoder
 * @brief Stateful decoder for the byte chunks of build/run/toolchain output.
 *
 * @details QProcess delivers stdout/stderr in arbitrary chunks; a multi-byte character can
 * span two chunks. The decoder keeps the codec state between decode() calls. Each stream
 * needs its own instance so interleaved stdout/stderr bytes never share decoder state.
 */
class GUSU_EXPORT SuTextStreamDecoder
{
public:
    explicit SuTextStreamDecoder(const QString& encoding);
    ~SuTextStreamDecoder();

    void reset();
    QString decode(const QByteArray& bytes);
    QString encoding() const;

private:
    std::unique_ptr<SuTextStreamDecoderPrivate> impl;
};

QT_END_NAMESPACE
