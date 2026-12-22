// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuTypeHierarchyView: the window request topic drives a language-service prepare request, the
// view collects every transitive supertype and subtype, and shows the complete expanded tree
// with the current type on the path below its bases and its descendants below it.

#include "SuLanguageService.h"
#include "SuServices.h"
#include "SuTypeHierarchyModel.h"
#include "SuTypeHierarchyTypes.h"
#include "SuTypeHierarchyView.h"

#include <QApplication>
#include <QEvent>
#include <QTextStream>
#include <QTranslator>
#include <QTreeView>

#include <QcwTreeProxyModel.h>

#include <memory>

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

SuTypeHierarchyItem item(const QString& name, int kind = 5, const QString& path = QStringLiteral("/tmp/a.cpp"))
{
    SuTypeHierarchyItem value;
    value.name = name;
    value.kind = kind;
    value.path = path;
    value.range = { { 10, 0 }, { 20, 0 } };
    value.selectionRange = { { 10, 7 }, { 10, 7 + static_cast<int>(name.size()) } };
    value.data = QJsonObject { { QStringLiteral("id"), name } };
    return value;
}

class FakeLanguageService : public SuLanguageService
{
public:
    QString serviceName() const override
    {
        return QStringLiteral("fake-type-hierarchy");
    }
    bool isAvailable() const override
    {
        return isAvailableFlag;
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
        return 0;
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

    quint64 requestTypeHierarchy(const QString& path, const SuTextPosition& position) override
    {
        ++prepareRequests;
        lastPreparePath = path;
        lastPreparePosition = position;
        prepareToken = nextToken++;
        return prepareToken;
    }
    quint64 requestSupertypes(const QString& contextPath, const SuTypeHierarchyItem& type) override
    {
        ++superRequests;
        lastContextPath = contextPath;
        lastRequestedType = type;
        const quint64 token = nextToken++;
        superTokens.append(token);
        return token;
    }
    quint64 requestSubtypes(const QString& contextPath, const SuTypeHierarchyItem& type) override
    {
        ++subRequests;
        lastContextPath = contextPath;
        lastRequestedType = type;
        const quint64 token = nextToken++;
        subTokens.append(token);
        return token;
    }

    bool isAvailableFlag { true };
    int prepareRequests { 0 };
    int superRequests { 0 };
    int subRequests { 0 };
    QString lastPreparePath;
    SuTextPosition lastPreparePosition;
    QString lastContextPath;
    SuTypeHierarchyItem lastRequestedType;
    quint64 nextToken { 1 };
    quint64 prepareToken { 0 };
    QList<quint64> superTokens;
    QList<quint64> subTokens;
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-type-hierarchy-view-test"));
    SuServices::resetForTesting();
    auto fake = std::make_unique<FakeLanguageService>();
    auto* service = fake.get();
    SuServices::add<SuLanguageService>(std::move(fake));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the fake language service starts"));

    SuTypeHierarchyView view;
    auto* model = new SuTypeHierarchyModel { &view };
    auto* proxy = new QcwTreeProxyModel { &view };
    proxy->setSourceModel(model);
    check(view.setupUi(model, proxy, false, true, false), QStringLiteral("the view installs its model pair"));
    check(view.hierarchyModel() == model, QStringLiteral("the view exposes its hierarchy model"));
    check(view.topRightToolBar() != nullptr, QStringLiteral("the view has a top-right toolbar"));

    const SuTypeHierarchyItem derived = item(QStringLiteral("Derived"));
    const SuTypeHierarchyItem base = item(QStringLiteral("Base"));
    const SuTypeHierarchyItem grandBase = item(QStringLiteral("GrandBase"));
    const SuTypeHierarchyItem childA = item(QStringLiteral("ChildA"));
    const SuTypeHierarchyItem childB = item(QStringLiteral("ChildB"));
    const SuTypeHierarchyItem grandChildA = item(QStringLiteral("GrandChildA"));

    view.showHierarchyAt(QStringLiteral("/tmp/a.cpp"), SuTextPosition { 4, 2 });
    check(service->prepareRequests == 1 && service->lastPreparePath == QStringLiteral("/tmp/a.cpp") &&
              service->lastPreparePosition.line == 4 && service->lastPreparePosition.character == 2,
          QStringLiteral("the request names the path and zero-based cursor position"));
    check(service->prepareToken != 0, QStringLiteral("the prepare request returned a token"));

    emit service->typeHierarchyReady(service->prepareToken, derived);
    QCoreApplication::processEvents();
    check(service->superRequests == 1 && service->subRequests == 1 && service->lastContextPath == QStringLiteral("/tmp/a.cpp"),
          QStringLiteral("the root immediately requests both supertypes and subtypes"));
    check(service->superTokens.size() == 1 && service->subTokens.size() == 1,
          QStringLiteral("both root directions are in flight"));

    const quint64 superDerived = service->superTokens.takeFirst();
    const quint64 subDerived = service->subTokens.takeFirst();
    emit service->supertypesReady(superDerived, QList<SuTypeHierarchyItem> { base });
    QCoreApplication::processEvents();
    check(service->superRequests == 2 && service->lastRequestedType.name == QStringLiteral("Base"),
          QStringLiteral("a supertype recursively requests its own supertypes"));
    const quint64 superBase = service->superTokens.takeFirst();

    emit service->subtypesReady(subDerived, QList<SuTypeHierarchyItem> { childA, childB });
    QCoreApplication::processEvents();
    check(service->subRequests == 3, QStringLiteral("each subtype recursively requests its own subtypes"));
    const quint64 subChildA = service->subTokens.takeFirst();
    const quint64 subChildB = service->subTokens.takeFirst();

    emit service->supertypesReady(superBase, QList<SuTypeHierarchyItem> { grandBase });
    QCoreApplication::processEvents();
    const quint64 superGrandBase = service->superTokens.takeFirst();

    emit service->subtypesReady(subChildA, QList<SuTypeHierarchyItem> { grandChildA });
    QCoreApplication::processEvents();
    const quint64 subGrandChildA = service->subTokens.takeFirst();

    emit service->subtypesReady(subChildB, {});
    emit service->supertypesReady(superGrandBase, {});
    QCoreApplication::processEvents();
    // The tree is not shown until every level has answered.
    check(model->rowCount() == 0, QStringLiteral("the tree waits for the last hierarchy answer"));
    emit service->subtypesReady(subGrandChildA, {});
    QCoreApplication::processEvents();

    check(model->rowCount() == 1, QStringLiteral("the combined hierarchy has one top-level base row"));
    const QModelIndex grandBaseRow = model->index(0, 0);
    check(model->data(grandBaseRow).toString() == QStringLiteral("GrandBase"),
          QStringLiteral("the most distant base is at the top"));
    const QModelIndex baseRow = model->index(0, 0, grandBaseRow);
    check(baseRow.isValid() && model->data(baseRow).toString() == QStringLiteral("Base"),
          QStringLiteral("the intermediate base is below the most distant base"));
    const QModelIndex derivedRow = model->index(0, 0, baseRow);
    check(derivedRow.isValid() && model->data(derivedRow).toString() == QStringLiteral("Derived"),
          QStringLiteral("the current type sits on the base path"));
    check(model->rowCount(derivedRow) == 2 &&
              model->data(model->index(0, 0, derivedRow)).toString() == QStringLiteral("ChildA") &&
              model->data(model->index(1, 0, derivedRow)).toString() == QStringLiteral("ChildB"),
          QStringLiteral("all direct subtypes appear below the current type"));
    const QModelIndex childARow = model->index(0, 0, derivedRow);
    check(model->rowCount(childARow) == 1 &&
              model->data(model->index(0, 0, childARow)).toString() == QStringLiteral("GrandChildA"),
          QStringLiteral("the subtype hierarchy continues to deeper descendants"));
    check(model->rowCount(model->index(1, 0, derivedRow)) == 0,
          QStringLiteral("a leaf subtype has no children"));
    check(view.statusText() == QStringLiteral("Derived"),
          QStringLiteral("the header names the requested type after loading"));

    QTreeView* tree = view.internalView();
    check(tree->isExpanded(tree->model()->index(0, 0)),
          QStringLiteral("the complete hierarchy is expanded for display"));
    check(tree->currentIndex().isValid() && tree->currentIndex().data().toString() == QStringLiteral("Derived"),
          QStringLiteral("the current type row is selected in the complete tree"));

    view.showHierarchyAt(QStringLiteral("/tmp/a.cpp"), SuTextPosition { 5, 1 });
    emit service->requestFailed(service->prepareToken, QStringLiteral("server unavailable"));
    QCoreApplication::processEvents();
    check(view.statusText() == QStringLiteral("server unavailable"),
          QStringLiteral("a failed prepare request is reported in the status label"));
    check(model->rowCount() == 0, QStringLiteral("a failed request leaves no stale hierarchy rows"));

    view.showHierarchyAt(QStringLiteral("/tmp/a.cpp"), SuTextPosition { 6, 1 });
    emit service->typeHierarchyReady(service->prepareToken, SuTypeHierarchyItem {});
    QCoreApplication::processEvents();
    check(view.statusText().contains(QStringLiteral("not a type")),
          QStringLiteral("a non-type symbol explains why the view is empty"));

    // The initial hint and the state-derived status both follow a live language switch.
    SuTypeHierarchyView idleView;
    auto* idleModel = new SuTypeHierarchyModel { &idleView };
    auto* idleProxy = new QcwTreeProxyModel { &idleView };
    idleProxy->setSourceModel(idleModel);
    check(idleView.setupUi(idleModel, idleProxy, false, true, false),
          QStringLiteral("the idle view installs its model pair"));
    const QString englishHint = idleView.statusText();
    check(englishHint.contains(QStringLiteral("Place the cursor on a type")),
          QStringLiteral("the empty view shows the initial hint"));

    QTranslator translator;
    check(translator.load(QStringLiteral("gusu_zh_CN"), QStringLiteral(GUSU_TRANSLATIONS_DIR)),
          QStringLiteral("the Simplified Chinese catalog loads"));
    QCoreApplication::installTranslator(&translator);
    QCoreApplication::processEvents();
    QEvent languageChange { QEvent::LanguageChange };
    QCoreApplication::sendEvent(&idleView, &languageChange);
    QCoreApplication::sendEvent(&view, &languageChange);

    check(idleView.statusText() != englishHint &&
              idleView.statusText() ==
                  QCoreApplication::translate("SuTypeHierarchyView",
                                              "Place the cursor on a type and press F4 to open its type hierarchy."),
          QStringLiteral("the Type Hierarchy empty hint is retranslated"));
    check(view.statusText() ==
              QCoreApplication::translate("SuTypeHierarchyView",
                                          "The symbol under the cursor is not a type."),
          QStringLiteral("the Type Hierarchy state-derived status is retranslated"));

    QCoreApplication::removeTranslator(&translator);

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
