// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The C++ Outline model against a fake language service: requesting only while shown, rendering
// document symbols, mapping the cursor and the kind filters.

#include "TestPluginPaths.h"
#include "SuLanguageIds.h"
#include "SuCppOutlineFilters.h"
#include "SuEditor.h"
#include "SuLanguageService.h"
#include "SuOutlineEntry.h"
#include "SuOutlineModel.h"
#include "SuOutlineProxyModel.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwViewCreator.h>

#include <functional>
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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

QModelIndex findRow(QAbstractItemModel* model, const QString& text, const QModelIndex& parent = {})
{
    if (!model)
    {
        return {};
    }
    for (int row = 0; row < model->rowCount(parent); ++row)
    {
        const QModelIndex index = model->index(row, 0, parent);
        if (index.data(Qt::DisplayRole).toString().contains(text))
        {
            return index;
        }
        const QModelIndex nested = findRow(model, text, index);
        if (nested.isValid())
        {
            return nested;
        }
    }
    return {};
}

void waitFor(int milliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
}

class FakeLanguageService : public SuLanguageService
{
public:
    QString serviceName() const override
    {
        return QStringLiteral("fake");
    }
    bool isAvailable() const override
    {
        return true;
    }
    QString statusText() const override
    {
        return {};
    }
    void ensureDocumentOpen(const QString& path, const QString&, int) override
    {
        openPath = path;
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
    quint64 requestDocumentSymbols(const QString& path) override
    {
        symbolsPath = path;
        ++symbolRequests;
        return nextToken++;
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

    QString openPath;
    QString symbolsPath;
    int symbolRequests { 0 };
    quint64 nextToken { 1 };
};

SuDocumentSymbol makeMainSymbol()
{
    SuDocumentSymbol mainSymbol;
    mainSymbol.name = QStringLiteral("main");
    mainSymbol.detail = QStringLiteral("int ()");
    mainSymbol.kind = 12; // Function
    mainSymbol.range = { { 1, 0 }, { 3, 15 } };
    mainSymbol.selectionRange = { { 1, 4 }, { 1, 8 } };

    SuDocumentSymbol local;
    local.name = QStringLiteral("local");
    local.kind = 13; // Variable
    local.range = { { 3, 4 }, { 3, 9 } };
    local.selectionRange = { { 3, 4 }, { 3, 9 } };
    mainSymbol.children.append(local);
    return mainSymbol;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-outline-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/cpp/outline"));
    }

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gscppeditor")),
          QStringLiteral("the C++ editor plugin loads"));

    auto* creator = QcwPluginManager::instance()->getPluginT<QcwViewCreator>(QStringLiteral("gusu.SuCppEditor"));
    check(creator != nullptr, QStringLiteral("the C++ editor creator is registered"));
    if (!creator)
    {
        return 1;
    }

    SuServices::add<SuLanguageService>(QString { SuLanguageIds::Cpp }, std::make_unique<FakeLanguageService>());
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the fake language service starts"));
    auto* service = static_cast<FakeLanguageService*>(SuServices::get<SuLanguageService>(QString { SuLanguageIds::Cpp }));
    check(service != nullptr, QStringLiteral("the fake language service is reachable"));
    if (!service)
    {
        return 1;
    }

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/a.cpp");
    check(writeFile(path, QByteArray { "// main docs\nint main()\n    // local docs\n    int local;\n" }),
          QStringLiteral("the fixture is written"));

    QcwView* view = creator->create(nullptr, true, { path });
    auto* editor = qobject_cast<SuEditor*>(view);
    auto* textEditor = qobject_cast<SuTextEditor*>(view);
    check(editor != nullptr && textEditor != nullptr, QStringLiteral("the creator produces the C++ editor"));
    if (!editor || !textEditor)
    {
        return 1;
    }

    check(service->openPath == path, QStringLiteral("the editor synchronizes the document"));

    SuOutlineProxyModel* model = editor->outlineModel();
    check(model != nullptr, QStringLiteral("the editor provides a C++ outline model"));
    if (!model)
    {
        return 1;
    }

    check(service->symbolRequests == 0, QStringLiteral("a detached outline model does not ask for symbols"));

    model->setActive(true);
    model->refresh();
    check(service->symbolRequests == 1, QStringLiteral("the attached model requests document symbols"));
    check(service->symbolsPath == path, QStringLiteral("the request carries the editor path"));

    const SuDocumentSymbol mainSymbol = makeMainSymbol();
    emit service->documentSymbolsReady(1, { mainSymbol });
    QCoreApplication::processEvents();

    check(model->rowCount() == 1, QStringLiteral("the top-level symbol is shown"));
    const QModelIndex mainRow = model->index(0, 0);
    check(mainRow.data(Qt::DisplayRole).toString() == QStringLiteral("main() : int"),
          QStringLiteral("the row shows the name, the parameters and the return type"));
    check(mainRow.data(Qt::ToolTipRole).toString() == QStringLiteral("main() : int"),
          QStringLiteral("the full row text is the tooltip"));
    check(model->rowCount(mainRow) == 1 &&
              model->index(0, 0, mainRow).data(Qt::DisplayRole).toString() == QStringLiteral("local"),
          QStringLiteral("the child symbol is shown"));

    check(mainRow.data(SuOutlineRoles::FilterKeyRole).toString() ==
              QString::fromLatin1(SuCppOutlineFilters::FunctionsKey),
          QStringLiteral("a function carries the functions filter key"));
    check(model->index(0, 0, mainRow).data(SuOutlineRoles::FilterKeyRole).toString() ==
              QString::fromLatin1(SuCppOutlineFilters::VariablesKey),
          QStringLiteral("a variable carries the variables filter key"));

    check(model->indexForPosition(28) == model->index(0, 0, mainRow),
          QStringLiteral("the cursor in the member comment maps to the member"));
    check(model->indexForPosition(4) == mainRow,
          QStringLiteral("the cursor in the function comment maps to the function"));

    const QTextBlock localBlock = textEditor->document()->findBlockByNumber(3);
    check(model->positionForIndex(model->index(0, 0, mainRow)) == localBlock.position() + 4,
          QStringLiteral("activating the member row reveals its selection range"));

    model->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::VariablesKey), false);
    check(model->rowCount(mainRow) == 0, QStringLiteral("the disabled variable filter hides the member"));
    check(model->rowCount() == 1, QStringLiteral("the function row stays visible"));
    model->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::VariablesKey), true);
    check(model->rowCount(mainRow) == 1, QStringLiteral("re-enabling the filter brings the member back"));

    int structuralChanges = 0;
    QObject::connect(model, &QAbstractItemModel::rowsInserted, model, [&structuralChanges](const QModelIndex&, int, int)
    {
        ++structuralChanges;
    });
    QObject::connect(model, &QAbstractItemModel::rowsRemoved, model, [&structuralChanges](const QModelIndex&, int, int)
    {
        ++structuralChanges;
    });

    model->refresh();
    emit service->documentSymbolsReady(2, { mainSymbol });
    QCoreApplication::processEvents();
    check(structuralChanges == 0 && model->rowCount() == 1,
          QStringLiteral("an identical symbol reply does not rebuild the tree"));

    SuDocumentSymbol extra;
    extra.name = QStringLiteral("helper");
    extra.kind = 12;
    extra.range = { { 5, 0 }, { 5, 10 } };
    extra.selectionRange = { { 5, 5 }, { 5, 11 } };
    model->refresh();
    emit service->documentSymbolsReady(3, { mainSymbol, extra });
    QCoreApplication::processEvents();
    check(structuralChanges > 0 && model->rowCount() == 2, QStringLiteral("a changed symbol reply rebuilds the tree"));

    const int requestsBeforeEditing = service->symbolRequests;
    model->setActive(false);
    QTextCursor cursor { textEditor->document() };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(QStringLiteral("\n"));
    waitFor(400);
    model->refresh();
    check(service->symbolRequests == requestsBeforeEditing,
          QStringLiteral("a detached model ignores document changes and refresh"));

    model->setActive(true);
    model->refresh();
    check(service->symbolRequests == requestsBeforeEditing + 1,
          QStringLiteral("re-attaching the model requests symbols again"));

    const quint64 failedToken = service->nextToken;
    model->refresh();
    emit service->requestFailed(failedToken, QStringLiteral("boom"));
    QCoreApplication::processEvents();
    check(model->rowCount() == 0, QStringLiteral("a failed request leaves an empty tree"));

    // A class fixture carries access filters and a tree-sitter macro row.
    const QString classPath = directory.path() + QStringLiteral("/class.cpp");
    check(writeFile(classPath, QByteArray { "#define MAX_VALUE 10\n"
                                            "QT_BEGIN_NAMESPACE\n"
                                            "class Widget {\n"
                                            "public:\n"
                                            "    void show();\n"
                                            "private:\n"
                                            "    int hidden;\n"
                                            "protected:\n"
                                            "    int guarded;\n"
                                            "};\n"
                                            "QT_END_NAMESPACE\n" }),
          QStringLiteral("the class fixture is written"));
    QcwView* classView = creator->create(nullptr, true, { classPath });
    auto* classEditor = qobject_cast<SuEditor*>(classView);
    auto* classModel = classEditor ? classEditor->outlineModel() : nullptr;
    check(classModel != nullptr, QStringLiteral("the class editor provides an outline model"));
    if (classModel)
    {
        classModel->setActive(true);
        const quint64 classToken = service->nextToken;
        classModel->refresh();

        SuDocumentSymbol widget;
        widget.name = QStringLiteral("Widget");
        widget.detail = QStringLiteral("class");
        widget.kind = 5;
        widget.range = { { 2, 0 }, { 9, 2 } };
        widget.selectionRange = { { 2, 6 }, { 2, 12 } };

        SuDocumentSymbol show;
        show.name = QStringLiteral("show");
        show.detail = QStringLiteral("void ()");
        show.kind = 6;
        show.range = { { 4, 4 }, { 4, 15 } };
        show.selectionRange = { { 4, 9 }, { 4, 13 } };

        SuDocumentSymbol hidden;
        hidden.name = QStringLiteral("hidden");
        hidden.detail = QStringLiteral("int");
        hidden.kind = 8;
        hidden.range = { { 6, 4 }, { 6, 15 } };
        hidden.selectionRange = { { 6, 8 }, { 6, 14 } };

        SuDocumentSymbol guarded;
        guarded.name = QStringLiteral("guarded");
        guarded.detail = QStringLiteral("int");
        guarded.kind = 8;
        guarded.range = { { 8, 4 }, { 8, 15 } };
        guarded.selectionRange = { { 8, 8 }, { 8, 16 } };

        widget.children = { show, hidden, guarded };
        emit service->documentSymbolsReady(classToken, { widget });
        QCoreApplication::processEvents();

        const QModelIndex widgetRow = findRow(classModel, QStringLiteral("Widget"));
        check(widgetRow.isValid(), QStringLiteral("the class row is shown"));
        check(findRow(classModel, QStringLiteral("#define MAX_VALUE")).isValid(),
              QStringLiteral("the macro row comes from the syntax tree"));
        check(classModel->rowCount(widgetRow) == 3, QStringLiteral("the class members are shown"));

        const QModelIndex hiddenRow = findRow(classModel, QStringLiteral("hidden"));
        const QStringList hiddenKeys = hiddenRow.data(SuOutlineRoles::FilterKeysRole).toStringList();
        check(hiddenKeys.contains(QString::fromLatin1(SuCppOutlineFilters::PrivateMembersKey)),
              QStringLiteral("a private member carries the private-member filter"));
        check(!findRow(classModel, QStringLiteral("show"))
                   .data(SuOutlineRoles::FilterKeysRole)
                   .toStringList()
                   .contains(QString::fromLatin1(SuCppOutlineFilters::PrivateMembersKey)),
              QStringLiteral("a public member does not carry the private-member filter"));
        const QModelIndex guardedRow = findRow(classModel, QStringLiteral("guarded"));
        check(guardedRow.data(SuOutlineRoles::FilterKeysRole)
                  .toStringList()
                  .contains(QString::fromLatin1(SuCppOutlineFilters::ProtectedMembersKey)),
              QStringLiteral("a protected member carries the protected-member filter"));

        classModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::PrivateMembersKey), false);
        check(!findRow(classModel, QStringLiteral("hidden")).isValid() &&
                  findRow(classModel, QStringLiteral("show")).isValid() &&
                  findRow(classModel, QStringLiteral("guarded")).isValid(),
              QStringLiteral("disabling private members hides only the private row"));
        classModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::ProtectedMembersKey), false);
        check(!findRow(classModel, QStringLiteral("guarded")).isValid() &&
                  findRow(classModel, QStringLiteral("show")).isValid(),
              QStringLiteral("disabling protected members hides the protected row"));
        classModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::MacrosKey), false);
        check(!findRow(classModel, QStringLiteral("#define MAX_VALUE")).isValid(),
              QStringLiteral("disabling macros hides the macro row"));

        classModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::PrivateMembersKey), true);
        classModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::ProtectedMembersKey), true);
        classModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::MacrosKey), true);
        check(findRow(classModel, QStringLiteral("hidden")).isValid() &&
                  findRow(classModel, QStringLiteral("guarded")).isValid() &&
                  findRow(classModel, QStringLiteral("#define MAX_VALUE")).isValid(),
              QStringLiteral("re-enabling the filters restores the rows"));
    }
    delete classView;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();

    // An out-of-line definition in a .cpp has no class parent in clangd's documentSymbol.
    // Access must come from the class declaration in the included header.
    const QString accessHeaderPath = directory.path() + QStringLiteral("/WidgetAccess.h");
    const QString accessSourcePath = directory.path() + QStringLiteral("/WidgetAccess.cpp");
    check(writeFile(accessHeaderPath, QByteArray { "#pragma once\n"
                                                   "class WidgetAccess {\n"
                                                   "public:\n"
                                                   "    void show();\n"
                                                   "private:\n"
                                                   "    int hidden();\n"
                                                   "protected:\n"
                                                   "    int guarded();\n"
                                                   "};\n" }),
          QStringLiteral("the access header is written"));
    check(writeFile(accessSourcePath, QByteArray { "#include \"WidgetAccess.h\"\n"
                                                   "#define ACCESS_MACRO 1\n"
                                                   "void WidgetAccess::show() {}\n"
                                                   "int WidgetAccess::hidden() { return 1; }\n"
                                                   "int WidgetAccess::guarded() { return 0; }\n" }),
          QStringLiteral("the out-of-line source is written"));
    QcwView* accessView = creator->create(nullptr, true, { accessSourcePath });
    auto* accessEditor = qobject_cast<SuEditor*>(accessView);
    auto* accessModel = accessEditor ? accessEditor->outlineModel() : nullptr;
    check(accessModel != nullptr, QStringLiteral("the out-of-line editor provides an outline model"));
    if (accessModel)
    {
        accessModel->setActive(true);
        const quint64 accessToken = service->nextToken;
        accessModel->refresh();

        const auto makeMethod = [](const QString& name, int line)
        {
            SuDocumentSymbol method;
            method.name = name;
            method.kind = 6;
            method.detail = QStringLiteral("int ()");
            method.range = { { line, 0 }, { line, 30 } };
            return method;
        };
        SuDocumentSymbol show = makeMethod(QStringLiteral("WidgetAccess::show"), 2);
        show.selectionRange = { { 2, 18 }, { 2, 22 } };
        SuDocumentSymbol hidden = makeMethod(QStringLiteral("WidgetAccess::hidden"), 3);
        hidden.selectionRange = { { 3, 17 }, { 3, 23 } };
        SuDocumentSymbol guarded = makeMethod(QStringLiteral("WidgetAccess::guarded"), 4);
        guarded.selectionRange = { { 4, 17 }, { 4, 24 } };

        emit service->documentSymbolsReady(accessToken, { show, hidden, guarded });
        QCoreApplication::processEvents();

        const QModelIndex hiddenRow = findRow(accessModel, QStringLiteral("WidgetAccess::hidden"));
        const QModelIndex guardedRow = findRow(accessModel, QStringLiteral("WidgetAccess::guarded"));
        const QModelIndex showRow = findRow(accessModel, QStringLiteral("WidgetAccess::show"));
        check(hiddenRow.isValid() && guardedRow.isValid() && showRow.isValid(),
              QStringLiteral("the out-of-line methods are shown"));
        check(hiddenRow.data(SuOutlineRoles::FilterKeysRole)
                  .toStringList()
                  .contains(QString::fromLatin1(SuCppOutlineFilters::PrivateMembersKey)),
              QStringLiteral("an out-of-line private method gets the private filter"));
        check(guardedRow.data(SuOutlineRoles::FilterKeysRole)
                  .toStringList()
                  .contains(QString::fromLatin1(SuCppOutlineFilters::ProtectedMembersKey)),
              QStringLiteral("an out-of-line protected method gets the protected filter"));
        check(!showRow.data(SuOutlineRoles::FilterKeysRole)
                   .toStringList()
                   .contains(QString::fromLatin1(SuCppOutlineFilters::PrivateMembersKey)),
              QStringLiteral("an out-of-line public method has no private filter"));
        check(findRow(accessModel, QStringLiteral("#define ACCESS_MACRO")).isValid(),
              QStringLiteral("the .cpp macro row is present"));

        accessModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::PrivateMembersKey), false);
        check(!findRow(accessModel, QStringLiteral("WidgetAccess::hidden")).isValid(),
              QStringLiteral("the private filter hides the out-of-line method"));
        accessModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::ProtectedMembersKey), false);
        check(!findRow(accessModel, QStringLiteral("WidgetAccess::guarded")).isValid(),
              QStringLiteral("the protected filter hides the out-of-line method"));
        accessModel->setFilterEnabled(QString::fromLatin1(SuCppOutlineFilters::MacrosKey), false);
        check(!findRow(accessModel, QStringLiteral("#define ACCESS_MACRO")).isValid(),
              QStringLiteral("the macro filter hides the .cpp macro"));
    }
    delete accessView;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();

    delete view;
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
