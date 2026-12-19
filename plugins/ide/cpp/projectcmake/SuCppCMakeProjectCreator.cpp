// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppCMakeProjectCreator.h"

#include "PluginInfo.h"
#include "SuProject.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{

QString cmakeListsContent(const SuCppProjectOptions& options)
{
    const QString language = options.isCpp ? QStringLiteral("CXX") : QStringLiteral("C");
    QString content = QStringLiteral("cmake_minimum_required(VERSION 3.20)\n");
    content += QStringLiteral("project(%1 LANGUAGES %2)\n\n").arg(options.targetName, language);

    if (options.isCpp)
    {
        content += QStringLiteral("set(CMAKE_CXX_STANDARD %1)\n").arg(options.languageStandard);
        content += QStringLiteral("set(CMAKE_CXX_STANDARD_REQUIRED ON)\n");
        content += QStringLiteral("set(CMAKE_CXX_EXTENSIONS OFF)\n");
    }
    else
    {
        content += QStringLiteral("set(CMAKE_C_STANDARD %1)\n").arg(options.languageStandard);
        content += QStringLiteral("set(CMAKE_C_STANDARD_REQUIRED ON)\n");
    }

    content += QStringLiteral("set(CMAKE_EXPORT_COMPILE_COMMANDS ON)\n\n");
    switch (options.targetType)
    {
    case SuCppTargetType::SharedLibrary:
        content += QStringLiteral("add_library(%1 SHARED %2)\n").arg(options.targetName, options.sourceFileName);
        break;
    case SuCppTargetType::StaticLibrary:
        content += QStringLiteral("add_library(%1 STATIC %2)\n").arg(options.targetName, options.sourceFileName);
        break;
    default:
        content += QStringLiteral("add_executable(%1 %2)\n").arg(options.targetName, options.sourceFileName);
        break;
    }
    return content;
}

} // namespace

QCW_PLUGIN_IMPLEMENT(SuCppCMakeProjectCreator, "gusu.SuCppCMakeProject")

bool SuCppCMakeProjectCreator::hasExistingProject(const QString& location) const
{
    return SuProjectCreator::hasExistingProject(location) ||
           QFileInfo { QDir { location }.filePath(QStringLiteral("CMakeLists.txt")) }.isFile();
}

bool SuCppCMakeProjectCreator::validate(const QString& name, const QString& location, QString* error) const
{
    if (!SuCppProjectCreator::validate(name, location, error))
    {
        return false;
    }

    return validateNoBuildFile(location, { QStringLiteral("CMakeLists.txt") }, error);
}

bool SuCppCMakeProjectCreator::validateAddition(const QString& name, const QString& location, QString* error) const
{
    if (!SuProjectCreator::validateAddition(name, location, error))
    {
        return false;
    }

    return validateBuildFile(location, { QStringLiteral("CMakeLists.txt") }, QStringLiteral("CMake"), error);
}

bool SuCppCMakeProjectCreator::validateExisting(const SuProjectContext& context, QString* error) const
{
    if (!SuProjectCreator::validateExisting(context, error))
    {
        return false;
    }

    return validateBuildFile(context.location, { QStringLiteral("CMakeLists.txt") }, QStringLiteral("CMake"), error);
}

bool SuCppCMakeProjectCreator::postCreate(SuProject* project, QString* error)
{
    if (!SuCppProjectCreator::postCreate(project, error))
    {
        return false;
    }

    const QString path = QDir { project->location() }.filePath(QStringLiteral("CMakeLists.txt"));
    if (!writeFile(path, cmakeListsContent(projectOptions(project->name())).toUtf8(), error))
    {
        return false;
    }

    trackCreatedFile(path);
    if (error)
    {
        error->clear();
    }
    return true;
}

QT_END_NAMESPACE
