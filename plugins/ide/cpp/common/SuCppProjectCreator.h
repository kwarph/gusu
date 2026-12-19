// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectCreator.h"
#include "SuCppProjectTypes.h"

#include <QByteArray>
#include <QStringList>

QT_BEGIN_NAMESPACE

class SuProject;

/**
 * @class SuCppProjectCreator
 * @brief Shared C/C++ project scaffolding for the CMake, Make and Meson creators.
 *
 * @details The concrete plugins supply the build-system file and its type-specific checks.
 * This base creates the project directory, the main.c/main.cpp template and owns the files it
 * created so a failed create can remove only its own output.
 */
class SuCppProjectCreator : public SuProjectCreator
{
public:
    static constexpr QLatin1String ProjectCategory { "C/C++" };

    QString projectCategory() const override
    {
        return ProjectCategory;
    }

    QString toolchainProviderId() const override
    {
        return QStringLiteral("cpp");
    }

    SuProjectCreatingPanel* createCreatingPanel() override;

    bool validate(const QString& name, const QString& location, QString* error = nullptr) const override;

protected:
    bool postCreate(SuProject* project, QString* error = nullptr) override;
    void cleanupAfterFailedCreate(SuProject* project) override;

    /// Reads the panel's extraData() with defaults suitable for programmatic creates.
    SuCppProjectOptions projectOptions(const QString& projectName) const;

    /// Writes a new file, refusing to overwrite an existing one.
    bool writeFile(const QString& path, const QByteArray& content, QString* error) const;

    /// Requires one of @p fileNames to exist; used when loading/adding an existing project.
    bool validateBuildFile(const QString& location,
                           const QStringList& fileNames,
                           const QString& typeName,
                           QString* error) const;

    /// Refuses a new project when one of @p fileNames already exists.
    bool validateNoBuildFile(const QString& location, const QStringList& fileNames, QString* error) const;

    /// Records a file written by postCreate() so cleanupAfterFailedCreate() can remove it.
    void trackCreatedFile(const QString& path);

private:
    QStringList mCreatedFiles;
    QString mCreatedDirectory;
};

QT_END_NAMESPACE
