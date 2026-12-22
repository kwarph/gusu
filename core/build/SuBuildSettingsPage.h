// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildDescriptors.h"
#include "SuGlobal.h"

#include <QList>
#include <QString>

#include <functional>

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class SuProject;
class SuBuildSettingsPagePrivate;

/**
 * @class SuBuildSettingsPage
 * @brief A preference page rendered from a build-system or toolchain descriptor.
 *
 * @details Plugins own their page: a build system contributes its tools and options, a
 * toolchain provider the same for compilers/sysroot, and this helper only renders and scopes
 * them. It never knows `cmake` or `cCompiler`; the descriptor supplies labels, tool search
 * specs, defaults and the namespace used for persistence.
 *
 * Global page keys: `gusu/<prefix>/<key>`, `gusu/tools/<toolId>`.
 * Project page keys: `<prefix>/<key>`, `tools/<toolId>`, with one "Override the workspace
 * defaults" switch for the whole page.
 */
class GUSU_EXPORT SuBuildSettingsPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    struct Descriptor
    {
        QString group;       ///< "build/Build Systems/cmake", "build/Tool Chains/cpp"
        QString title;       ///< "CMake", "C/C++"
        QString namespaceId; ///< "cmake", "cpp"
        bool toolchain { false };
        QList<SuBuildToolSpec> tools;
        QList<SuBuildSettingField> options;
        /// Optional preview of the configure arguments a selected compiler produces.
        std::function<QStringList(const SuCompilerEntry&)> toolchainPreview;
    };

    explicit SuBuildSettingsPage(const Descriptor& descriptor, SuProject* project = nullptr, QWidget* parent = nullptr);
    ~SuBuildSettingsPage() override;

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filter) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    SuBuildSettingsPagePrivate* impl;
};

QT_END_NAMESPACE
