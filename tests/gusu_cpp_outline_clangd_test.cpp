// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Optional real-clangd Outline integration: an editor for a real header must render the
// struct's member functions, not only the top-level struct. Skipped (77) without clangd.

#include "SuEditor.h"
#include "SuOutlineProxyModel.h"
#include "SuServices.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>

#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwViewCreator.h>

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

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 30000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-outline-clangd-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString clangd = QStandardPaths::findExecutable(QStringLiteral("clangd"));
    if (clangd.isEmpty())
    {
        QTextStream { stdout } << "skip: clangd is not installed\n";
        return 77;
    }

    const QString fileName = QStringLiteral(GUSU_SOURCE_DIR "/core/common/SuBoolUtils.h");
    if (!QFileInfo::exists(fileName))
    {
        QTextStream { stderr } << "FAIL: fixture missing: " << fileName << '\n';
        return 1;
    }

    // The fixture is a header with Qt macros. Without a compile database clangd cannot resolve
    // <QtGlobal>/QT_BEGIN_NAMESPACE and reports SuBoolUtils as a variable without members. Point
    // clangd at this build's compile_commands.json so the fixture is parsed like the real project.
    const QString compileCommandsDir =
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral(".."));
    if (!QFileInfo { compileCommandsDir + QStringLiteral("/compile_commands.json") }.isFile())
    {
        QTextStream { stdout } << "skip: compile_commands.json is not available\n";
        return 77;
    }
    {
        QSettings settings;
        settings.setValue(QStringLiteral("gusu/lsp/clangd/executable"), clangd);
        settings.setValue(QStringLiteral("gusu/lsp/clangd/extraArguments"),
                          QStringList { QStringLiteral("--compile-commands-dir=%1").arg(compileCommandsDir) });
        settings.sync();
    }

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgscppeditor.so")),
          QStringLiteral("the C++ editor plugin loads"));
    check(QcwPluginLoader::loadPlugin(pluginDirectory + QStringLiteral("/libgscppclangd.so")),
          QStringLiteral("the clangd language plugin loads"));

    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the language service starts"));

    auto* creator = QcwPluginManager::instance()->getPluginT<QcwViewCreator>(QStringLiteral("gusu.SuCppEditor"));
    check(creator != nullptr, QStringLiteral("the C++ editor creator is registered"));
    if (!creator)
    {
        return 1;
    }

    QcwView* view = creator->create(nullptr, true, { fileName });
    auto* editor = qobject_cast<SuEditor*>(view);
    check(editor != nullptr, QStringLiteral("the editor opens the header"));
    if (!editor)
    {
        return 1;
    }

    SuOutlineProxyModel* model = editor->outlineModel();
    check(model != nullptr, QStringLiteral("the editor provides an outline model"));
    if (!model)
    {
        return 1;
    }

    model->setActive(true);
    model->refresh();
    const bool populated = waitFor([model]()
    {
        return model->rowCount() > 0;
    });
    check(populated, QStringLiteral("real clangd populates the outline"));

    const QModelIndex root = model->index(0, 0);
    check(root.data(Qt::DisplayRole).toString().contains(QStringLiteral("SuBoolUtils")),
          QStringLiteral("the struct is the first symbol"));
    check(model->rowCount(root) >= 1, QStringLiteral("the struct's members are present"));
    if (model->rowCount(root) > 0)
    {
        QStringList children;
        for (int index = 0; index < model->rowCount(root); ++index)
        {
            children.append(model->index(index, 0, root).data(Qt::DisplayRole).toString());
        }
        check(children.join(QLatin1Char { ',' }).contains(QStringLiteral("asBool")),
              QStringLiteral("the asBool member is present"));
    }

    delete view;
    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
