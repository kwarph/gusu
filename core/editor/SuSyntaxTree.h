// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QByteArray>
#include <QPair>
#include <QString>
#include <QVector>

#include <functional>

struct TSLanguage;
struct TSTree;

QT_BEGIN_NAMESPACE

class SuSyntaxTreePrivate;

/// The measured tree-sitter cut-off: larger documents use the lexical fallback. Raised from
/// 64 KiB after the fold rebuild moved off the key-press path; 128 KiB is about 21 ms per edit
/// (Release, comment-dense benchmark) instead of about 10 ms at 64 KiB.
inline constexpr int SuSyntaxTreeDefaultSizeLimit = 128 * 1024;

/**
 * @class SuSyntaxTree
 * @brief The tree-sitter parser, UTF-8 mirror and UTF-16/UTF-8 coordinate mapping.
 *
 * @details tree-sitter positions are byte offsets in a UTF-8 source mirror; QTextDocument and
 * the editor use UTF-16 positions. All conversions live here. `applyEdit()` updates the mirror
 * and maps, applies a `TSInputEdit`, reparses incrementally and returns the changed byte ranges.
 * The class never touches a QTextDocument or a viewer, and it never assumes a language: the
 * grammar is supplied by the caller (a language plugin descriptor).
 */
class GUSU_EXPORT SuSyntaxTree
{
public:
    /**
     * @brief Rewrites a UTF-8 mirror for the parser without changing its byte length.
     *
     * @details A language can neutralize tokens its grammar does not understand (Qt's
     * QT_BEGIN_NAMESPACE, Q_OBJECT and signals: are examples) while the document keeps the
     * original text. Replacements must preserve the byte length, so every tree-sitter byte
     * offset still maps to the same document position. The returned byte ranges are the
     * original tokens that were rewritten; the highlighter paints them as macros.
     */
    using SourceNormalizer = std::function<QVector<QPair<quint32, quint32>>(QByteArray& source)>;

    struct EditResult
    {
        QVector<QPair<quint32, quint32>> changedByteRanges;
        bool fullReparse { false };
    };

    /// Binds @p language and optional @p normalizer; a null language or an incompatible ABI
    /// leaves the tree unavailable.
    explicit SuSyntaxTree(const TSLanguage* language, SourceNormalizer normalizer = {});
    ~SuSyntaxTree();

    /**
     * @brief Full parse of @p text.
     * @param byteLimit UTF-8 byte cap; -1 disables it. Above the cap the call returns false
     *        without parsing, which is the normal large-document fallback, not an error.
     * @return false when the parser or language is unavailable, or the text is over the cap.
     */
    bool reset(const QString& text, int byteLimit = -1);

    /// The text of the current parse (the caller's copy), or an empty string before the first one.
    const QString& text() const;

    /// True when the last reset() refused the text because it exceeded the byte limit.
    bool lastResetHitLimit() const;

    /// Applies one document edit; @p fullText is the complete new text.
    EditResult applyEdit(int utf16Position, int utf16Removed, const QString& inserted, const QString& fullText);

    /// The current parse tree, or nullptr before a successful reset/parse.
    const TSTree* tree() const;

    /// The UTF-8 byte offset of a UTF-16 document position.
    quint32 byteOffsetFromUtf16(int position) const;

    /// The UTF-16 document position of a UTF-8 byte offset.
    int utf16PositionFromByte(quint32 byteOffset) const;

    /// Byte ranges of tokens the normalizer rewrote in the parse mirror; empty without one.
    const QVector<QPair<quint32, quint32>>& normalizedRanges() const;

    bool isAvailable() const;

private:
    SuSyntaxTreePrivate* impl;
};

QT_END_NAMESPACE
