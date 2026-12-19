// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuFileTypeRegistry.h"
#include "SuTextHighlight.h"

#include <QcwPluginManager.h>

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuSyntaxHighlightProvider
 * @brief An editor plugin's ability to colour a text snapshot of its own file types.
 *
 * @details The diff view (and any other consumer that has text but no editor) highlights the
 * snapshot by role instead of borrowing an editor instance. The provider is resolved through
 * the file type registry: the editor that would open the path is asked for this interface, so
 * every editor plugin contributes its own engine (tree-sitter + lexical fallback for C/C++, none
 * for the generic editor) and core stays language-agnostic.
 *
 * @code
 * if (auto* provider = syntaxHighlightProviderForPath(path))
 *     const SuTextHighlightSpans spans = provider->highlight(path, text);
 * @endcode
 *
 * The provider runs synchronously on the calling thread and must not keep the text or the
 * returned spans. It does not need a palette: spans carry roles and the consumer applies its own
 * SuEditorTheme, so a theme change never re-parses.
 */
class SuSyntaxHighlightProvider
{
public:
    virtual ~SuSyntaxHighlightProvider() = default;

    /// True when this provider's language handles @p path (a suffix/registry check).
    virtual bool supportsPath(const QString& path) const = 0;

    /// Syntax roles for @p text, in UTF-16 offsets into @p text. Empty when nothing applies.
    virtual SuTextHighlightSpans highlight(const QString& path, const QString& text) const = 0;
};

/// The provider of the editor that owns @p path, or @c nullptr when that editor has none.
inline SuSyntaxHighlightProvider* syntaxHighlightProviderForPath(const QString& path)
{
    const QString editorId = SuFileTypeRegistry::instance()->editorForPath(path);
    if (editorId.isEmpty())
    {
        return nullptr;
    }
    return pluginManager->getPluginT<SuSyntaxHighlightProvider>(editorId);
}

QT_END_NAMESPACE

Q_DECLARE_INTERFACE(SuSyntaxHighlightProvider, "org.gusu.SuSyntaxHighlightProvider")
