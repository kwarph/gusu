// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonTool.h"

#include <QcwSettings.h>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

QT_BEGIN_NAMESPACE

namespace
{
QString configuredExecutablePath(const QString& value)
{
    const QString configured = value.trimmed();
    if (configured.isEmpty())
    {
        return {};
    }
    const QFileInfo info { configured };
    if (info.isAbsolute())
    {
        return info.isFile() && info.isExecutable() ? info.absoluteFilePath() : QString {};
    }
    return QStandardPaths::findExecutable(configured);
}

QString executableInDirectory(const QString& directory, const QString& name)
{
    if (directory.isEmpty())
    {
        return {};
    }
    QStringList names { name };
#if defined(Q_OS_WIN)
    names << name + QStringLiteral(".exe") << name + QStringLiteral(".cmd") << name + QStringLiteral(".bat");
#endif
    for (const QString& candidate : names)
    {
        const QFileInfo info { QDir { directory }.filePath(candidate) };
        if (info.isFile() && info.isExecutable())
        {
            return info.absoluteFilePath();
        }
    }
    return {};
}

QString environmentBinDirectory(const SuInterpreterEntry& interpreter)
{
    if (interpreter.environmentPath.isEmpty())
    {
        return {};
    }
    const QDir root { interpreter.environmentPath };
#if defined(Q_OS_WIN)
    const QString scripts = root.filePath(QStringLiteral("Scripts"));
    return QDir { scripts }.exists() ? scripts : root.filePath(QStringLiteral("bin"));
#else
    return root.filePath(QStringLiteral("bin"));
#endif
}

SuPythonToolLocation configuredLocation(const SuPythonToolSpec& spec)
{
    const QString path = configuredExecutablePath(SuPythonToolSettings::executableOverride(spec.id));
    if (path.isEmpty())
    {
        return {};
    }
    return { path, spec.arguments, QStringLiteral("configured") };
}
} // namespace

QString SuPythonToolSettings::executableKey(const QString& toolId)
{
    return QStringLiteral("gusu/python/tools/%1/executable").arg(toolId);
}

QString SuPythonToolSettings::typeCheckerId()
{
    const QString value =
        QcwSettings::get().value(QStringLiteral("gusu/python/tools/typeChecker")).toString().trimmed();
    return value.isEmpty() ? QStringLiteral("basedpyright") : value;
}

void SuPythonToolSettings::setTypeCheckerId(const QString& id)
{
    QcwSettings::get().setValue(QStringLiteral("gusu/python/tools/typeChecker"), id);
}

QStringList SuPythonToolSettings::extraArguments()
{
    return QcwSettings::get().value(QStringLiteral("gusu/python/lsp/extraArguments")).toStringList();
}

void SuPythonToolSettings::setExtraArguments(const QStringList& arguments)
{
    QcwSettings::get().setValue(QStringLiteral("gusu/python/lsp/extraArguments"), arguments);
}

QString SuPythonToolSettings::formatterId()
{
    return QcwSettings::get().value(QStringLiteral("gusu/python/tools/formatter")).toString().trimmed();
}

void SuPythonToolSettings::setFormatterId(const QString& id)
{
    QcwSettings::get().setValue(QStringLiteral("gusu/python/tools/formatter"), id);
}

QString SuPythonToolSettings::executableOverride(const QString& toolId)
{
    return QcwSettings::get().value(executableKey(toolId)).toString();
}

void SuPythonToolSettings::setExecutableOverride(const QString& toolId, const QString& path)
{
    if (path.trimmed().isEmpty())
    {
        QcwSettings::get().remove(executableKey(toolId));
    }
    else
    {
        QcwSettings::get().setValue(executableKey(toolId), path);
    }
}

QList<SuPythonToolSpec> SuPythonTool::all()
{
    SuPythonToolSpec basedpyright;
    basedpyright.id = QStringLiteral("basedpyright");
    basedpyright.displayName = QStringLiteral("basedpyright");
    basedpyright.description = QStringLiteral("Fork of Pyright with additional type-checking features.");
    basedpyright.executableNames = { QStringLiteral("basedpyright-langserver") };
    basedpyright.arguments = { QStringLiteral("--stdio") };
    basedpyright.uvxPackage = QStringLiteral("basedpyright");
    basedpyright.uvxArguments = { QStringLiteral("--from"), QStringLiteral("basedpyright"),
                                  QStringLiteral("basedpyright-langserver"), QStringLiteral("--stdio") };
    basedpyright.typeChecker = true;

    SuPythonToolSpec pyright;
    pyright.id = QStringLiteral("pyright");
    pyright.displayName = QStringLiteral("Pyright");
    pyright.description = QStringLiteral("Microsoft's Python static type checker.");
    pyright.executableNames = { QStringLiteral("pyright-langserver") };
    pyright.arguments = { QStringLiteral("--stdio") };
    pyright.uvxPackage = QStringLiteral("pyright");
    pyright.uvxArguments = { QStringLiteral("--from"), QStringLiteral("pyright"), QStringLiteral("pyright-langserver"),
                             QStringLiteral("--stdio") };
    pyright.typeChecker = true;

    SuPythonToolSpec pyrefly;
    pyrefly.id = QStringLiteral("pyrefly");
    pyrefly.displayName = QStringLiteral("Pyrefly");
    pyrefly.description = QStringLiteral("Fast Python type checker and language server.");
    pyrefly.executableNames = { QStringLiteral("pyrefly") };
    pyrefly.arguments = { QStringLiteral("lsp") };
    pyrefly.uvxPackage = QStringLiteral("pyrefly");
    pyrefly.uvxArguments = { QStringLiteral("pyrefly"), QStringLiteral("lsp") };
    pyrefly.typeChecker = true;

    SuPythonToolSpec ty;
    ty.id = QStringLiteral("ty");
    ty.displayName = QStringLiteral("ty");
    ty.description = QStringLiteral("Astral's Python type checker and language server.");
    ty.executableNames = { QStringLiteral("ty") };
    ty.arguments = { QStringLiteral("server") };
    ty.uvxPackage = QStringLiteral("ty");
    ty.uvxArguments = { QStringLiteral("ty"), QStringLiteral("server") };
    ty.typeChecker = true;

    SuPythonToolSpec ruff;
    ruff.id = QStringLiteral("ruff");
    ruff.displayName = QStringLiteral("Ruff");
    ruff.description = QStringLiteral("Fast Python linter and formatter.");
    ruff.executableNames = { QStringLiteral("ruff") };
    ruff.formatArguments = { QStringLiteral("format") };
    ruff.uvxPackage = QStringLiteral("ruff");
    ruff.uvxArguments = { QStringLiteral("ruff") };
    ruff.formatter = true;

    SuPythonToolSpec black;
    black.id = QStringLiteral("black");
    black.displayName = QStringLiteral("Black");
    black.description = QStringLiteral("Python code formatter.");
    black.executableNames = { QStringLiteral("black") };
    black.uvxPackage = QStringLiteral("black");
    black.uvxArguments = { QStringLiteral("black") };
    black.formatter = true;

    return { basedpyright, pyright, pyrefly, ty, ruff, black };
}

QList<SuPythonToolSpec> SuPythonTool::typeCheckers()
{
    QList<SuPythonToolSpec> result;
    for (const SuPythonToolSpec& spec : all())
    {
        if (spec.typeChecker)
        {
            result.append(spec);
        }
    }
    return result;
}

QList<SuPythonToolSpec> SuPythonTool::formatters()
{
    QList<SuPythonToolSpec> result;
    for (const SuPythonToolSpec& spec : all())
    {
        if (spec.formatter)
        {
            result.append(spec);
        }
    }
    return result;
}

SuPythonToolSpec SuPythonTool::typeChecker(const QString& id)
{
    for (const SuPythonToolSpec& spec : typeCheckers())
    {
        if (spec.id == id)
        {
            return spec;
        }
    }
    return {};
}

SuPythonToolSpec SuPythonTool::formatter(const QString& id)
{
    for (const SuPythonToolSpec& spec : formatters())
    {
        if (spec.id == id)
        {
            return spec;
        }
    }
    return {};
}

SuPythonToolSpec SuPythonTool::selectedTypeChecker()
{
    SuPythonToolSpec spec = typeChecker(SuPythonToolSettings::typeCheckerId());
    if (!spec.id.isEmpty())
    {
        return spec;
    }
    return typeChecker(QStringLiteral("basedpyright"));
}

SuPythonToolSpec SuPythonTool::selectedFormatter()
{
    const SuPythonToolSpec spec = formatter(SuPythonToolSettings::formatterId());
    if (!spec.id.isEmpty())
    {
        return spec;
    }
    return formatter(QStringLiteral("ruff"));
}

SuPythonToolLocation SuPythonTool::locate(const SuPythonToolSpec& spec,
                                          const SuInterpreterEntry& interpreter,
                                          const QString& projectDirectory)
{
    if (spec.id.isEmpty())
    {
        return {};
    }

    if (const SuPythonToolLocation configured = configuredLocation(spec); configured.isValid())
    {
        return configured;
    }

    const QString envBin = environmentBinDirectory(interpreter);
    if (!envBin.isEmpty())
    {
        for (const QString& name : spec.executableNames)
        {
            if (const QString found = executableInDirectory(envBin, name); !found.isEmpty())
            {
                return { found, spec.arguments, QStringLiteral("env") };
            }
        }
    }

    if (!projectDirectory.isEmpty())
    {
        const QString nodeBin = QDir { projectDirectory }.filePath(QStringLiteral("node_modules/.bin"));
        for (const QString& name : spec.executableNames)
        {
            if (const QString found = executableInDirectory(nodeBin, name); !found.isEmpty())
            {
                return { found, spec.arguments, QStringLiteral("project") };
            }
        }
    }

    for (const QString& name : spec.executableNames)
    {
        if (const QString found = QStandardPaths::findExecutable(name); !found.isEmpty())
        {
            return { found, spec.arguments, QStringLiteral("path") };
        }
    }

    QString uvx = QStandardPaths::findExecutable(QStringLiteral("uvx"));
    QStringList prefix;
    if (uvx.isEmpty())
    {
        uvx = QStandardPaths::findExecutable(QStringLiteral("uv"));
        if (!uvx.isEmpty())
        {
            prefix = { QStringLiteral("tool"), QStringLiteral("run") };
        }
    }
    if (!uvx.isEmpty())
    {
        return { uvx, prefix + spec.uvxArguments, QStringLiteral("uvx") };
    }
    return {};
}

SuPythonToolLocation SuPythonTool::locateFormatter(const SuInterpreterEntry& interpreter,
                                                   const QString& projectDirectory)
{
    const SuPythonToolSpec preferred = selectedFormatter();
    QList<SuPythonToolSpec> candidates;
    if (!preferred.id.isEmpty())
    {
        candidates.append(preferred);
    }
    for (const SuPythonToolSpec& spec : formatters())
    {
        if (spec.id != preferred.id)
        {
            candidates.append(spec);
        }
    }

    for (const SuPythonToolSpec& spec : candidates)
    {
        SuPythonToolLocation location = locate(spec, interpreter, projectDirectory);
        if (location.isValid())
        {
            location.arguments += spec.formatArguments;
            return location;
        }
    }
    return {};
}

SuPythonToolLocation SuPythonTool::debugAdapter(const SuInterpreterEntry& interpreter)
{
    if (!interpreter.isValid())
    {
        return {};
    }
    return { interpreter.executable,
             { QStringLiteral("-m"), QStringLiteral("debugpy.adapter") },
             QStringLiteral("env") };
}

QT_END_NAMESPACE
