// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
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

/// Normalizes a path the same way the product does: absolute, clean and with forward slashes.
/// Debug adapters may report a source path with native separators or different drive-letter
/// case, so tests compare debugger-provided paths through these helpers.
inline QString gusuTestNormalizedPath(const QString& path)
{
    return QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

/// Compares two paths after normalization. Windows paths are case-insensitive, so the same file
/// reported with different drive-letter or file-name casing is not a mismatch.
inline bool gusuTestSamePath(const QString& left, const QString& right)
{
#if defined(Q_OS_WIN)
    return gusuTestNormalizedPath(left).compare(gusuTestNormalizedPath(right), Qt::CaseInsensitive) == 0;
#else
    return gusuTestNormalizedPath(left) == gusuTestNormalizedPath(right);
#endif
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
/// provide python.exe without a python3.exe alias; the executable may however be the Microsoft
/// Store app execution alias, which exits with an error instead of running Python. Probe the
/// candidate before handing it to a test.
inline bool gusuTestPythonExecutableWorks(const QString& path)
{
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(
        path, { QStringLiteral("-c"), QStringLiteral("import sys; sys.exit(0 if sys.version_info[0] == 3 else 1)") });
    if (!process.waitForStarted(3000))
    {
        return false;
    }
    if (!process.waitForFinished(5000))
    {
        process.kill();
        process.waitForFinished(1000);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

inline QString gusuTestPythonExecutable()
{
    for (const QString& name : { QStringLiteral("python3"), QStringLiteral("python") })
    {
        const QString path = QStandardPaths::findExecutable(name);
        if (!path.isEmpty() && gusuTestPythonExecutableWorks(path))
        {
            return path;
        }
    }
    return {};
}

/// The interpreter directory of a virtual environment on this host (`bin` or `Scripts`).
inline QString gusuTestVenvBinDirectory(const QString& environment)
{
#if defined(Q_OS_WIN)
    return QDir { environment }.filePath(QStringLiteral("Scripts"));
#else
    return QDir { environment }.filePath(QStringLiteral("bin"));
#endif
}

/// The interpreter executable of a virtual environment on this host.
inline QString gusuTestVenvPython(const QString& environment)
{
#if defined(Q_OS_WIN)
    return QDir { gusuTestVenvBinDirectory(environment) }.filePath(QStringLiteral("python.exe"));
#else
    return QDir { gusuTestVenvBinDirectory(environment) }.filePath(QStringLiteral("python"));
#endif
}

/// Creates a real virtual environment with @p python. Returns false when the interpreter cannot
/// create one (it lacks the venv module or the process fails); callers then skip the test.
inline bool gusuTestCreateVenv(const QString& python, const QString& environment)
{
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(python,
                  { QStringLiteral("-m"), QStringLiteral("venv"), QStringLiteral("--without-pip"), environment });
    if (!process.waitForStarted(5000))
    {
        return false;
    }
    if (!process.waitForFinished(120000))
    {
        process.kill();
        process.waitForFinished(2000);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0 &&
           QFileInfo::exists(gusuTestVenvPython(environment));
}
