// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLspOutlineModel.h"

QT_BEGIN_NAMESPACE

class SuTextEditor;

/**
 * @class SuSqlOutlineModel
 * @brief The SQL Outline: CREATE TABLE/VIEW/INDEX/FUNCTION/PROCEDURE/TRIGGER symbols from the
 *        built-in SQL language service, with columns nested under their table.
 *
 * @details The request lifecycle (debounce, token rejection, fingerprint reuse, active-only
 * requests) comes from SuLspOutlineModel. The SQL service is in-process, so there is no syntax
 * fallback and no session handshake; the model simply converts the documentSymbol answer into
 * Outline rows.
 */
class SuSqlOutlineModel : public SuLspOutlineModel
{
    Q_OBJECT
public:
    explicit SuSqlOutlineModel(SuTextEditor* editor, QObject* parent = nullptr);

protected:
    bool applySymbols(const QList<SuDocumentSymbol>& symbols) override;
    bool keepsRowsOnFailure() const override;

private:
    void addSymbol(const SuDocumentSymbol& symbol, const QModelIndex& parent);
};

QT_END_NAMESPACE
