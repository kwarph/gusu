// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextHighlight.h"
#include "SuTreeSitterLanguage.h"

QT_BEGIN_NAMESPACE

/**
 * @brief The XML language data: grammar, curated queries and snapshot highlighting.
 *
 * @details The grammar is the vendored `tree-sitter-xml` v0.7.0 (MIT). The DTD grammar is not
 * built. No validation or language service is attached; DTD declarations are highlighted only
 * when the XML grammar parses them.
 */
const SuTreeSitterLanguage& suXmlTreeSitterLanguage();

/// Highlight spans for an XML snapshot (diff/History), without constructing an editor.
SuTextHighlightSpans suXmlHighlightSnapshot(const QString& text);

QT_END_NAMESPACE
