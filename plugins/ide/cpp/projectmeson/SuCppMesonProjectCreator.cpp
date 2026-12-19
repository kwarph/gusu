// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppMesonProjectCreator.h"

#include "PluginInfo.h"
#include "SuProject.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{

QString mesonBuildContent(const SuCppProjectOptions& options)
{
    const QString language = options.isCpp ? QStringLiteral("cpp") : QStringLiteral("c");
    const QString standard = options.isCpp ? QStringLiteral("c++%1").arg(options.languageStandard) :
                                             QStringLiteral("c%1").arg(options.languageStandard);
    const QString standardOption =
        options.isCpp ? QStringLiteral("cpp_std=%1").arg(standard) : QStringLiteral("c_std=%1").arg(standard);
    const QString targetFunction =
        options.targetType == SuCppTargetType::SharedLibrary ? QStringLiteral("shared_library") :
        options.targetType == SuCppTargetType::StaticLibrary ? QStringLiteral("static_library") :
                                                               QStringLiteral("executable");

    QString content;
    content += QStringLiteral("project('%1', '%2', default_options: ['%3', 'warning_level=2'])\n\n")
                   .arg(options.targetName, language, standardOption);
    content += QStringLiteral("%1('%2', '%3')\n").arg(targetFunction, options.targetName, options.sourceFileName);
    return content;
}

} // namespace

QCW_PLUGIN_IMPLEMENT(SuCppMesonProjectCreator, "gusu.SuCppMesonProject")

bool SuCppMesonProjectCreator::hasExistingProject(const QString& location) const
{
    return SuProjectCreator::hasExistingProject(location) ||
           QFileInfo { QDir { location }.filePath(QStringLiteral("meson.build")) }.isFile();
}

bool SuCppMesonProjectCreator::validate(const QString& name, const QString& location, QString* error) const
{
    if (!SuCppProjectCreator::validate(name, location, error))
    {
        return false;
    }

    return validateNoBuildFile(location, { QStringLiteral("meson.build") }, error);
}

bool SuCppMesonProjectCreator::validateAddition(const QString& name, const QString& location, QString* error) const
{
    if (!SuProjectCreator::validateAddition(name, location, error))
    {
        return false;
    }

    return validateBuildFile(location, { QStringLiteral("meson.build") }, QStringLiteral("Meson"), error);
}

bool SuCppMesonProjectCreator::validateExisting(const SuProjectContext& context, QString* error) const
{
    if (!SuProjectCreator::validateExisting(context, error))
    {
        return false;
    }

    return validateBuildFile(context.location, { QStringLiteral("meson.build") }, QStringLiteral("Meson"), error);
}

bool SuCppMesonProjectCreator::postCreate(SuProject* project, QString* error)
{
    if (!SuCppProjectCreator::postCreate(project, error))
    {
        return false;
    }

    const QString path = QDir { project->location() }.filePath(QStringLiteral("meson.build"));
    if (!writeFile(path, mesonBuildContent(projectOptions(project->name())).toUtf8(), error))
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
