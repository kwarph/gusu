// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLspOutlineModel.h"

#include "SuLanguageService.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QTextDocument>
#include <QTimer>

QT_BEGIN_NAMESPACE

namespace
{

constexpr int RefreshDelayMs = 250;

} // namespace

class SuLspOutlineModelPrivate
{
public:
    explicit SuLspOutlineModelPrivate(SuLspOutlineModel* interface, SuTextEditor* editor, const QString& languageId);

    void markDirty();
    void requestSymbols();
    void handleSymbolsReady(quint64 token, const QList<SuDocumentSymbol>& symbols);
    void handleRequestFailed(quint64 token, const QString& reason);

public:
    SuLspOutlineModel* owner;

    QPointer<SuTextEditor> editor;
    QString languageId;
    QTimer* fefreshTimer { nullptr };
    QString path;
    QString fingerprint;
    quint64 token { 0 };
    bool active { false };
    bool dirty { true };
    bool populated { false };
    bool retryPending { false };
    bool retryAttempted { false };
    bool semanticSymbols { false };
};

// -----------------------------------------------------------------------------

SuLspOutlineModel::SuLspOutlineModel(SuTextEditor* editor, const QString& languageId, QObject* parent) :
    SuOutlineModel { parent }, impl { new SuLspOutlineModelPrivate { this, editor, languageId } }
{
}

void SuLspOutlineModel::setActive(bool active)
{
    impl->active = active;
    if (!active)
    {
        impl->fefreshTimer->stop();
    }
    else if (impl->dirty)
    {
        impl->fefreshTimer->start();
    }

    activeChanged(active);
}

void SuLspOutlineModel::refresh()
{
    impl->fefreshTimer->stop();
    impl->dirty = true;
    if (!impl->active)
    {
        return;
    }

    impl->requestSymbols();
}

SuTextEditor* SuLspOutlineModel::editor() const
{
    return impl->editor;
}

QString SuLspOutlineModel::path() const
{
    return impl->path;
}

bool SuLspOutlineModel::isActive() const
{
    return impl->active;
}

bool SuLspOutlineModel::usesSemanticSymbols() const
{
    return impl->semanticSymbols;
}

void SuLspOutlineModel::clearSymbols()
{
    clearRows();
}

void SuLspOutlineModel::documentChanged()
{
}

void SuLspOutlineModel::activeChanged(bool active)
{
    Q_UNUSED(active)
}

bool SuLspOutlineModel::keepsRowsOnFailure() const
{
    return false;
}

QString SuLspOutlineModel::fingerprintFor(const QList<SuDocumentSymbol>& symbols) const
{
    return genericFingerprint(symbols);
}

QString SuLspOutlineModel::genericFingerprint(const QList<SuDocumentSymbol>& symbols)
{
    QString result;
    const auto appendRange = [&result](const SuRange& range)
    {
        result += QString::number(range.start.line);
        result += QLatin1Char(':');
        result += QString::number(range.start.character);
        result += QLatin1Char('-');
        result += QString::number(range.end.line);
        result += QLatin1Char(':');
        result += QString::number(range.end.character);
    };

    const auto append = [&result, &appendRange](const QList<SuDocumentSymbol>& list)
    {
        const auto recurse = [&](const auto& self, const QList<SuDocumentSymbol>& items) -> void
        {
            for (const SuDocumentSymbol& symbol : items)
            {
                result += QString::number(symbol.kind);
                result += QLatin1Char('|');
                result += symbol.name;
                result += QLatin1Char('|');
                result += symbol.detail;
                result += QLatin1Char('@');
                appendRange(symbol.range);
                result += QLatin1Char('@');
                appendRange(symbol.selectionRange);
                result += QLatin1Char('{');
                self(self, symbol.children);
                result += QLatin1Char('}');
            }
        };
        recurse(recurse, list);
    };

    append(symbols);
    return result;
}

SuLspOutlineModelPrivate::SuLspOutlineModelPrivate(SuLspOutlineModel* interface,
                                                   SuTextEditor* theEditor,
                                                   const QString& theLanguageId) :
    owner { interface }, editor { theEditor }, languageId { theLanguageId }
{
    fefreshTimer = new QTimer { owner };
    fefreshTimer->setSingleShot(true);
    fefreshTimer->setInterval(RefreshDelayMs);

    QObject::connect(fefreshTimer, &QTimer::timeout, owner, [this]()
    {
        requestSymbols();
    });

    if (editor)
    {
        if (auto* document = editor->document())
        {
            QObject::connect(document, &QTextDocument::contentsChanged, owner, [this]()
            {
                markDirty();
            });
        }
    }

    if (auto* service = SuServices::get<SuLanguageService>(languageId))
    {
        QObject::connect(service, &SuLanguageService::documentSymbolsReady, owner,
                         [this](quint64 token, const QList<SuDocumentSymbol>& symbols)
        {
            handleSymbolsReady(token, symbols);
        });

        QObject::connect(service, &SuLanguageService::requestFailed, owner, [this](quint64 token, const QString& reason)
        {
            handleRequestFailed(token, reason);
        });

        QObject::connect(service, &SuLanguageService::sessionReady, owner, [this](const QString&)
        {
            if (!retryPending || !active)
            {
                return;
            }

            retryPending = false;
            retryAttempted = true;
            requestSymbols();
        });
    }
}

void SuLspOutlineModelPrivate::markDirty()
{
    dirty = true;
    owner->documentChanged();

    if (active)
    {
        fefreshTimer->start();
    }
}

void SuLspOutlineModelPrivate::requestSymbols()
{
    if (!active || !editor)
    {
        return;
    }

    const QString nextPath = editor->filePath();
    if (nextPath.isEmpty())
    {
        path.clear();
        fingerprint.clear();
        populated = false;
        semanticSymbols = false;
        token = 0;
        owner->clearSymbols();
        return;
    }

    if (nextPath != path)
    {
        path = nextPath;
        fingerprint.clear();
        populated = false;
        token = 0;
        retryPending = false;
        retryAttempted = false;
        semanticSymbols = false;
        owner->clearSymbols();
    }

    auto* service = SuServices::get<SuLanguageService>(languageId);
    if (!service || !service->isAvailable())
    {
        return;
    }

    token = service->requestDocumentSymbols(path);
    if (token == 0)
    {
        if (retryAttempted)
        {
            retryAttempted = false;
            retryPending = false;
            if (!owner->keepsRowsOnFailure())
            {
                owner->clearSymbols();
                semanticSymbols = false;
            }
            populated = false;
            return;
        }

        retryPending = true;
        return;
    }

    retryPending = false;
    retryAttempted = false;
}

void SuLspOutlineModelPrivate::handleSymbolsReady(quint64 theToken, const QList<SuDocumentSymbol>& symbols)
{
    if (token == 0 || token != theToken)
    {
        return;
    }

    token = 0;
    retryPending = false;
    retryAttempted = false;

    if (!editor || editor->filePath() != path)
    {
        return;
    }

    dirty = false;

    const QString nextFingerprint = owner->fingerprintFor(symbols);
    if (populated && nextFingerprint == fingerprint)
    {
        return;
    }

    fingerprint = nextFingerprint;
    if (owner->applySymbols(symbols))
    {
        semanticSymbols = true;
    }
    populated = true;
}

void SuLspOutlineModelPrivate::handleRequestFailed(quint64 theToken, const QString& reason)
{
    Q_UNUSED(reason)

    if (token == 0 || token != theToken)
    {
        return;
    }

    token = 0;
    fingerprint.clear();
    populated = false;
    if (!owner->keepsRowsOnFailure())
    {
        owner->clearSymbols();
        semanticSymbols = false;
    }
}

QT_END_NAMESPACE
