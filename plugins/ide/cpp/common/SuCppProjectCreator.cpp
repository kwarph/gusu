// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppProjectCreator.h"
#include "SuCppProjectCreatingPanel.h"

#include "SuProject.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{

QString mainCppSource()
{
    return QStringLiteral("#include <iostream>\n"
                          "\n"
                          "int main()\n"
                          "{\n"
                          "    std::cout << \"hello, world.\\n\";\n"
                          "\n"
                          "    return 0;\n"
                          "}\n");
}

QString mainCSource()
{
    return QStringLiteral("#include <stdio.h>\n"
                          "\n"
                          "int main()\n"
                          "{\n"
                          "    printf(\"hello, world.\\n\");\n"
                          "\n"
                          "    return 0;\n"
                          "}\n");
}

QString libraryCppSource()
{
    return QStringLiteral("int gusu_library_function()\n"
                          "{\n"
                          "    return 0;\n"
                          "}\n");
}

QString libraryCSource()
{
    return QStringLiteral("int gusu_library_function(void)\n"
                          "{\n"
                          "    return 0;\n"
                          "}\n");
}

QString sanitizedTargetName(const QString& projectName)
{
    QString name;
    name.reserve(projectName.size());
    for (const QChar character : projectName)
    {
        name.append(character.isLetterOrNumber() || character == QLatin1Char('_') ? character : QLatin1Char('_'));
    }

    if (name.isEmpty())
    {
        name = QStringLiteral("project");
    }
    if (name.front().isDigit())
    {
        name.prepend(QLatin1Char('_'));
    }
    return name;
}

} // namespace

SuProjectCreatingPanel* SuCppProjectCreator::createCreatingPanel()
{
    return new SuCppProjectCreatingPanel { this };
}

bool SuCppProjectCreator::validate(const QString& name, const QString& location, QString* error) const
{
    if (!SuProjectCreator::validate(name, location, error))
    {
        return false;
    }

    const QString projectLocation = QDir::cleanPath(QFileInfo { location }.absoluteFilePath());
    const QFileInfo locationInfo { projectLocation };
    if (locationInfo.exists() && !locationInfo.isWritable())
    {
        if (error)
        {
            *error = QStringLiteral("The project directory is not writable: %1").arg(projectLocation);
        }
        return false;
    }

    for (const QString& sourceName : { QStringLiteral("main.cpp"), QStringLiteral("main.c"),
                                       QStringLiteral("library.cpp"), QStringLiteral("library.c") })
    {
        if (QFileInfo::exists(QDir { projectLocation }.filePath(sourceName)))
        {
            if (error)
            {
                *error = QStringLiteral("The project directory already contains %1. Choose an empty directory.")
                             .arg(sourceName);
            }
            return false;
        }
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

bool SuCppProjectCreator::postCreate(SuProject* project, QString* error)
{
    mCreatedFiles.clear();
    mCreatedDirectory.clear();

    QDir directory { project->location() };
    const bool directoryExisted = directory.exists();
    if (!directoryExisted && !directory.mkpath(QStringLiteral(".")))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot create the project directory: %1").arg(project->location());
        }
        return false;
    }

    if (!directoryExisted)
    {
        mCreatedDirectory = directory.absolutePath();
    }

    const SuCppProjectOptions options = projectOptions(project->name());
    const QString sourcePath = directory.filePath(options.sourceFileName);
    const QString source = options.targetType == SuCppTargetType::Executable ?
                               (options.isCpp ? mainCppSource() : mainCSource()) :
                               (options.isCpp ? libraryCppSource() : libraryCSource());
    if (!writeFile(sourcePath, source.toUtf8(), error))
    {
        return false;
    }

    trackCreatedFile(sourcePath);
    if (error)
    {
        error->clear();
    }
    return true;
}

void SuCppProjectCreator::cleanupAfterFailedCreate(SuProject* project)
{
    Q_UNUSED(project);
    for (const QString& path : mCreatedFiles)
    {
        QFile::remove(path);
    }
    mCreatedFiles.clear();

    if (!mCreatedDirectory.isEmpty())
    {
        QDir directory { mCreatedDirectory };
        directory.rmdir(QStringLiteral(".gusu")); // only succeeds when empty
        QDir {}.rmdir(mCreatedDirectory);         // only succeeds when empty
        mCreatedDirectory.clear();
    }
}

SuCppProjectOptions SuCppProjectCreator::projectOptions(const QString& projectName) const
{
    const QVariantMap data = extraData();
    SuCppProjectOptions options;
    options.isCpp = data.value(QStringLiteral("isCppProject"), true).toBool();
    options.languageStandard =
        data.value(QStringLiteral("languageStandard"), options.isCpp ? QStringLiteral("17") : QStringLiteral("11"))
            .toString();
    if (options.languageStandard.isEmpty())
    {
        options.languageStandard = options.isCpp ? QStringLiteral("17") : QStringLiteral("11");
    }

    bool ok = false;
    int targetType = data.value(QStringLiteral("targetType"), 0).toInt(&ok);
    targetType = ok && targetType >= 0 && targetType <= 2 ? targetType : 0;
    options.targetType = static_cast<SuCppTargetType>(targetType);
    if (options.targetType == SuCppTargetType::Executable)
    {
        options.sourceFileName = options.isCpp ? QStringLiteral("main.cpp") : QStringLiteral("main.c");
    }
    else
    {
        options.sourceFileName = options.isCpp ? QStringLiteral("library.cpp") : QStringLiteral("library.c");
    }
    options.targetName = sanitizedTargetName(projectName);
    return options;
}

bool SuCppProjectCreator::writeFile(const QString& path, const QByteArray& content, QString* error) const
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
    {
        if (error)
        {
            *error = QStringLiteral("Cannot create %1: %2").arg(path, file.errorString());
        }
        return false;
    }

    const bool written = file.write(content) == content.size();
    file.close();
    if (!written)
    {
        QFile::remove(path);
        if (error)
        {
            *error = QStringLiteral("Cannot write %1.").arg(path);
        }
        return false;
    }

    return true;
}

bool SuCppProjectCreator::validateBuildFile(const QString& location,
                                            const QStringList& fileNames,
                                            const QString& typeName,
                                            QString* error) const
{
    const QDir directory { QDir::cleanPath(QFileInfo { location }.absoluteFilePath()) };
    for (const QString& fileName : fileNames)
    {
        if (QFileInfo { directory.filePath(fileName) }.isFile())
        {
            if (error)
            {
                error->clear();
            }
            return true;
        }
    }

    if (error)
    {
        *error = QStringLiteral("The directory is not a %1 project: %2").arg(typeName, location);
    }
    return false;
}

bool SuCppProjectCreator::validateNoBuildFile(const QString& location,
                                              const QStringList& fileNames,
                                              QString* error) const
{
    const QDir directory { QDir::cleanPath(QFileInfo { location }.absoluteFilePath()) };
    for (const QString& fileName : fileNames)
    {
        if (QFileInfo::exists(directory.filePath(fileName)))
        {
            if (error)
            {
                *error = QStringLiteral("The project directory already contains %1. Choose an empty directory.")
                             .arg(fileName);
            }
            return false;
        }
    }

    if (error)
    {
        error->clear();
    }
    return true;
}

void SuCppProjectCreator::trackCreatedFile(const QString& path)
{
    mCreatedFiles.append(path);
}

QT_END_NAMESPACE
