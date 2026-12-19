// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuCppOutlineHeaderCache.h"
#include "SuCppOutlineMetadata.h"
#include "SuLanguageTypes.h"
#include "SuLspOutlineModel.h"

#include <QString>

#include <functional>

QT_BEGIN_NAMESPACE

class QTimer;
class SuCppEditor;

/**
 * @class SuCppOutlineModel
 * @brief The C/C++ outline data: document symbols from the language service, as Outline rows.
 *
 * @details The model owns the request lifecycle: it debounces document changes, asks the
 * language service for document symbols, drops replies a newer request superseded, and retries
 * once after a handshake (`sessionReady`). It only requests while the Outline view shows it, so
 * background tabs do not keep asking clangd.
 *
 * A reply that describes exactly the symbols already shown is dropped instead of rebuilding the
 * tree: typing inside a function body does not change the symbol tree, and a rebuild would
 * collapse the expansion state and move the selection under the cursor on every pause.
 *
 * The model talks to the SuLanguageService contract only; it never includes the clangd plugin.
 */
class SuCppOutlineModel : public SuLspOutlineModel
{
    Q_OBJECT

public:
    explicit SuCppOutlineModel(SuCppEditor* editor, QObject* parent = nullptr);

protected:
    bool applySymbols(const QList<SuDocumentSymbol>& symbols) override;
    QString fingerprintFor(const QList<SuDocumentSymbol>& symbols) const override;

private:
    using OutOfLineAccessResolver = std::function<SuCppOutlineAccess(const QString&)>;

    void populate(const QList<SuDocumentSymbol>& symbols,
                  const SuCppOutlineMetadata& metadata,
                  const OutOfLineAccessResolver& outOfLineAccess);
    QModelIndex addSymbol(const QModelIndex& parent,
                          const SuDocumentSymbol& symbol,
                          const SuCppOutlineMetadata& metadata,
                          const SuDocumentSymbol* classScope,
                          const OutOfLineAccessResolver& outOfLineAccess);
    void addMacroRows(const SuCppOutlineMetadata& metadata);
    QString fingerprint(const QList<SuDocumentSymbol>& symbols,
                        const SuCppOutlineMetadata& metadata,
                        const OutOfLineAccessResolver& outOfLineAccess) const;

    /// Included headers, reused across refreshes while their mtime is unchanged. Mutable
    /// because the fingerprint (a const query) also resolves out-of-line members.
    mutable SuCppOutlineHeaderCache mHeaderCache;
};

QT_END_NAMESPACE
