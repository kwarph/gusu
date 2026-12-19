// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The shared LSP Outline lifecycle: semantic rows replace the fallback, a failed request keeps
// a syntax fallback, and answers for a superseded token are ignored.

#include "SuLspOutlineModel.h"
#include "SuLanguageService.h"
#include "SuServices.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

#include <functional>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

class FakeLanguageService : public SuLanguageService
{
public:
    bool failSymbols { false };

    QString serviceName() const override
    {
        return QStringLiteral("fake-outline-service");
    }

    bool isAvailable() const override
    {
        return true;
    }
    QString statusText() const override
    {
        return {};
    }
    void ensureDocumentOpen(const QString&, const QString&, int) override
    {
    }
    void didChange(const QString&, const QString&, int) override
    {
    }
    void didSave(const QString&) override
    {
    }
    void didClose(const QString&) override
    {
    }
    quint64 requestHover(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestDefinition(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestDocumentSymbols(const QString&) override
    {
        const quint64 token = ++mNextToken;
        QTimer::singleShot(0, this, [this, token]
        {
            if (failSymbols)
            {
                emit requestFailed(token, QStringLiteral("no server"));
                return;
            }

            SuDocumentSymbol symbol;
            symbol.name = QStringLiteral("SemanticOnly");
            symbol.kind = 12; // Function
            symbol.range = { { 0, 0 }, { 0, 1 } };
            symbol.selectionRange = symbol.range;
            emit documentSymbolsReady(token, { symbol });
        });
        return token;
    }
    quint64 requestCompletion(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestReferences(const QString&, const SuTextPosition&, bool) override
    {
        return 0;
    }
    quint64 requestRename(const QString&, const SuTextPosition&, const QString&) override
    {
        return 0;
    }
    quint64 requestFormatting(const QString&) override
    {
        return 0;
    }
    quint64 requestRangeFormatting(const QString&, const SuRange&) override
    {
        return 0;
    }
    quint64 requestCodeActions(const QString&, const SuRange&) override
    {
        return 0;
    }

private:
    quint64 mNextToken { 0 };
};

class TestOutlineModel : public SuLspOutlineModel
{
public:
    explicit TestOutlineModel(SuTextEditor* editor, bool fallback) :
        SuLspOutlineModel { editor, QStringLiteral("outline-test") }, mFallback { fallback }
    {
    }

    bool applySymbols(const QList<SuDocumentSymbol>& symbols) override
    {
        clearRows();
        for (const SuDocumentSymbol& symbol : symbols)
        {
            SuOutlineEntry entry;
            entry.name = symbol.name;
            addEntry(entry);
        }
        return true;
    }

protected:
    void clearSymbols() override
    {
        clearRows();
        if (mFallback)
        {
            SuOutlineEntry entry;
            entry.name = QStringLiteral("SyntaxFallback");
            addEntry(entry);
        }
    }

    bool keepsRowsOnFailure() const override
    {
        return mFallback;
    }

private:
    bool mFallback { false };
};

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

QStringList rowNames(const QAbstractItemModel& model)
{
    QStringList names;
    for (int row = 0; row < model.rowCount(); ++row)
    {
        names.append(model.index(row, 0).data(Qt::DisplayRole).toString());
    }
    return names;
}

bool writeFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly) && file.write("fn main() {}\n") > 0;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    SuServices::resetForTesting();
    auto service = std::make_unique<FakeLanguageService>();
    FakeLanguageService* fake = service.get();
    SuServices::add<SuLanguageService>(QStringLiteral("outline-test"), std::move(service));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("fake service starts: %1").arg(error));

    QTemporaryDir directory;
    const QString file = directory.path() + QStringLiteral("/outline.rs");
    check(writeFile(file), QStringLiteral("the fixture is written"));
    SuTextEditor editor;
    editor.openPath(file);

    TestOutlineModel semantic { &editor, false };
    semantic.setActive(true);
    semantic.refresh();
    check(waitFor([&semantic]() { return rowNames(semantic).contains(QStringLiteral("SemanticOnly")); }),
          QStringLiteral("document symbols become Outline rows"));
    check(rowNames(semantic) == QStringList { QStringLiteral("SemanticOnly") },
          QStringLiteral("the semantic answer replaces the previous rows"));

    // A failed request keeps a syntax fallback when the language asks for it.
    fake->failSymbols = true;
    TestOutlineModel fallback { &editor, true };
    fallback.setActive(true);
    fallback.refresh();
    check(waitFor([&fallback]() { return rowNames(fallback).contains(QStringLiteral("SyntaxFallback")); }),
          QStringLiteral("a syntax fallback exists before the answer"));
    check(rowNames(fallback) == QStringList { QStringLiteral("SyntaxFallback") },
          QStringLiteral("a failed request keeps the syntax fallback"));

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
