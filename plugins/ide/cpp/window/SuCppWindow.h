// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuCppNewFile.h"
#include "SuIdeWindow.h"

QT_BEGIN_NAMESPACE

/**
 * @class SuCppWindow
 * @brief The C/C++ IDE profile window: SuIdeWindow plus the C/C++ commands.
 *
 * @details Adds Switch Header/Source and the File > New C++ Class/Header/Source commands, and
 * points the base window at the C/C++ perspectives and the `cpp/build/systems/` settings group.
 * Build, Run, Debug, the main toolbar and navigation history are inherited.
 */
class SuCppWindow : public SuIdeWindow
{
    Q_OBJECT

public:
    explicit SuCppWindow(QWidget* parent = nullptr);

protected:
    QString welcomeSummary() const override;
    QLatin1String defaultPerspectiveType() const override;
    QLatin1String debugPerspectiveType() const override;
    QString buildSettingsPagePrefix() const override;
    void retranslateUi() override;

private:
    void registerSwitchHeaderSourceCommand();
    void setupNewItemCommands();
    void createNewCppFile(SuCppNewFile::Kind kind);
    QString newFileDefaultDirectory() const;
    QString projectNameForDirectory(const QString& directory) const;

    bool mRetranslating { false };
};

QT_END_NAMESPACE
