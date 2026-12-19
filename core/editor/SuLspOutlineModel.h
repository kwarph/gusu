// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLanguageTypes.h"
#include "SuOutlineModel.h"

#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE

class QTimer;
class SuTextEditor;
class SuLspOutlineModelPrivate;

/**
 * @class SuLspOutlineModel
 * @brief The request lifecycle shared by language Outlines that ask the language service for
 *        `textDocument/documentSymbol`.
 *
 * @details The model debounces document changes, requests symbols for the open path, drops
 * answers a newer request superseded, remembers the last shown fingerprint so typing inside a
 * function body does not rebuild the tree, and retries once after a handshake. It only requests
 * while the Outline view shows it.
 *
 * A language subclass supplies how an answer becomes rows (`applySymbols`) and the fingerprint
 * that decides whether the rows would change. A language with a syntax-tree Outline can keep
 * those rows as a fallback: it overrides `clearSymbols()`/`documentChanged()` to rebuild them
 * and `keepsRowsOnFailure()` so a missing language server never blanks the Outline.
 */
class GUSU_EXPORT SuLspOutlineModel : public SuOutlineModel
{
    Q_OBJECT

public:
    SuLspOutlineModel(SuTextEditor* editor, const QString& languageId, QObject* parent = nullptr);

    /// Starts or stops the symbol requests that only a shown Outline needs.
    virtual void setActive(bool active);

    /// Requests symbols now when active; the proxy calls it when the view attaches the model.
    virtual void refresh();

    /// True when the current rows came from a documentSymbol answer, not a syntax fallback.
    bool usesSemanticSymbols() const;

protected:
    SuTextEditor* editor() const;
    /// The path the current symbol request was made for; empty before the first request.
    QString path() const;

    /// Whether the Outline view currently shows this model.
    bool isActive() const;

    /// Turns one answer into rows. The base has already accepted the token and path.
    /// @return true when the rows came from the answer; false when a syntax fallback was kept.
    virtual bool applySymbols(const QList<SuDocumentSymbol>& symbols) = 0;

    /// Rows to show when no LSP answer is available. Clears the tree by default.
    virtual void clearSymbols();

    /// Called after every document edit, before the LSP debounce. Syntax fallbacks rebuild here.
    virtual void documentChanged();

    /// Called when the model becomes shown or hidden, after the base state was updated.
    virtual void activeChanged(bool active);

    /// Whether rows survive a failed request; true for a syntax fallback.
    virtual bool keepsRowsOnFailure() const;

    /// Decides whether a new answer would change the rows. The default covers kind, name and
    /// both ranges, recursively.
    virtual QString fingerprintFor(const QList<SuDocumentSymbol>& symbols) const;

    static QString genericFingerprint(const QList<SuDocumentSymbol>& symbols);

private:
    SuLspOutlineModelPrivate* impl;
    friend class SuLspOutlineModelPrivate;
};

QT_END_NAMESPACE
