// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLspOutlineModel.h"

#include <QString>

QT_BEGIN_NAMESPACE

class QTimer;
class SuTextEditor;

/**
 * @class SuRustOutlineModel
 * @brief The Rust Outline: rust-analyzer document symbols when available, syntax-tree rows
 *        otherwise.
 *
 * @details Syntax-tree rows are built immediately on activation and on every edit (coalesced by
 * a short timer): modules, impls, traits, structs, enums with their variants/fields, functions,
 * constants, statics, type aliases and macro definitions. A `textDocument/documentSymbol` answer
 * then replaces them when rust-analyzer is available; this matches the semantic C++ Outline and
 * gives the server's view of newer nightly syntax. rust-analyzer's documentSymbol is still
 * source-level: macro-generated and `include!` items are not listed by either source.
 *
 * If the request fails, the server is unavailable, or the answer is empty, the syntax rows stay.
 * The tree belongs to SuDocumentSyntax and a reparse invalidates TSNodes, so rebuildSyntax()
 * walks the current tree synchronously and stores only UTF-16 offsets.
 */
class SuRustOutlineModel : public SuLspOutlineModel
{
    Q_OBJECT
public:
    explicit SuRustOutlineModel(SuTextEditor* editor, QObject* parent = nullptr);

    /// Rebuilds the syntax rows and requests semantic symbols now.
    void refresh() override;

protected:
    bool applySymbols(const QList<SuDocumentSymbol>& symbols) override;
    void clearSymbols() override;
    void documentChanged() override;
    bool keepsRowsOnFailure() const override;

private:
    void rebuildSyntax();
    void addSymbol(const SuDocumentSymbol& symbol, const QModelIndex& parent);

    QTimer* mRefreshTimer { nullptr };
    QString mText;
};

QT_END_NAMESPACE
