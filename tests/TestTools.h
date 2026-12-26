// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>

/**
 * @brief Test-side platform helpers.
 *
 * The suite uses one small native helper executable as both a native-executable fixture and
 * a fake external tool. Copying the real helper instead of writing shell scripts keeps the
 * tests runnable on Windows, where QProcess does not interpret a `#!` line and an executable
 * bit is not meaningful.
 */

/// The suffix a native executable gets on this host, including the leading dot.
inline QString gusuTestExecutableSuffix()
{
#if defined(Q_OS_WIN)
    return QStringLiteral(".exe");
#else
    return {};
#endif
}

/// The helper executable built alongside the tests.
inline QString gusuTestToolPath()
{
    const QDir directory { QCoreApplication::applicationDirPath() };
    return directory.filePath(QStringLiteral("gusu_test_tool") + gusuTestExecutableSuffix());
}

/// Copies the test helper to @p directory under @p name (without the executable suffix).
/// Returns the installed path, or an empty string when the copy failed.
inline QString gusuTestInstallTool(const QString& directory, const QString& name)
{
    const QDir root { directory };
    if (!QDir().mkpath(directory))
    {
        return {};
    }

    const QString target = root.filePath(name + gusuTestExecutableSuffix());
    if (QFileInfo::exists(target) && !QFile::remove(target))
    {
        return {};
    }
    if (!QFile::copy(gusuTestToolPath(), target))
    {
        return {};
    }
#if !defined(Q_OS_WIN)
    QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                                      QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther |
                                      QFileDevice::ExeOther);
#endif
    return target;
}

/// The host's null device.
inline QString gusuTestNullDevice()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("NUL");
#else
    return QStringLiteral("/dev/null");
#endif
}

/// The Python 3 interpreter used by the fake DAP adapter. Windows installations commonly
/// provide python.exe without a python3.exe alias.
inline QString gusuTestPythonExecutable()
{
    for (const QString& name : { QStringLiteral("python3"), QStringLiteral("python") })
    {
        const QString path = QStandardPaths::findExecutable(name);
        if (!path.isEmpty())
        {
            return path;
        }
    }
    return {};
}
