// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QString>

QT_BEGIN_NAMESPACE

enum class SuCppTargetType
{
    Executable,
    SharedLibrary,
    StaticLibrary
};

struct SuCppProjectOptions
{
    bool isCpp { true };
    QString languageStandard;
    SuCppTargetType targetType { SuCppTargetType::Executable };
    QString sourceFileName;
    QString targetName;
};

QT_END_NAMESPACE
