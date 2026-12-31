// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Small native helper for the test suite.
//
// It has two jobs:
//   1. Be a real native executable fixture for artifact scanners and build-system tests.
//   2. Emulate the handful of external tools the tests use, without shell scripts.
//
// Tool emulation is selected from argv[0] (gcc, g++, gdb, lldb, rustc, rustup, cmake) or from
// GUSU_TEST_TOOL_* environment variables. With no tool name it accepts the generic process-script
// flags used by the process/build-step tests.

#include <QCoreApplication>
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStringList>
#include <QThread>

#include <cstdio>
#include <iostream>
#include <iterator>
#include <string>

#if defined(Q_OS_WIN)
#include <fcntl.h>
#include <io.h>
#endif

namespace
{

void writeText(FILE* stream, const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    if (!bytes.isEmpty())
    {
        std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stream);
    }
    std::fflush(stream);
}

QString toolVersion(const QString& base)
{
    if (base == QLatin1String("gcc"))
    {
        return QStringLiteral("gcc (GCC) 13.2.0\n");
    }
    if (base == QLatin1String("g++"))
    {
        return QStringLiteral("g++ (GCC) 13.2.0\n");
    }
    if (base == QLatin1String("c++") || base == QLatin1String("clang++"))
    {
        return QStringLiteral("clang version 18.1.0\n");
    }
    if (base == QLatin1String("clang") || base == QLatin1String("cc"))
    {
        return QStringLiteral("clang version 18.1.0\n");
    }
    if (base == QLatin1String("cmake"))
    {
        return QStringLiteral("cmake version 9.9.9\n");
    }
    if (base == QLatin1String("gdb") || base == QLatin1String("gdb-old"))
    {
        return base == QLatin1String("gdb-old") ? QStringLiteral("GNU gdb (GDB) 12.1\n") :
                                                  QStringLiteral("GNU gdb (GDB) 15.0.50\n");
    }
    if (base.startsWith(QLatin1String("lldb-dap")))
    {
        if (base.endsWith(QLatin1String("-19")))
        {
            return QStringLiteral("lldb-dap 19.1.0\n");
        }
        if (base.endsWith(QLatin1String("-18")))
        {
            return QStringLiteral("lldb-dap 18.1.8\n");
        }
        if (base.endsWith(QLatin1String("-14")))
        {
            return QStringLiteral("lldb-dap 14.0.6\n");
        }
        return QStringLiteral("lldb-dap 18.1.0\n");
    }
    if (base.startsWith(QLatin1String("lldb-vscode")))
    {
        return base.endsWith(QLatin1String("-14")) ? QStringLiteral("lldb-vscode 14.0.6\n") :
                                                     QStringLiteral("lldb-vscode 18.1.0\n");
    }
    if (base.startsWith(QLatin1String("lldb")))
    {
        if (base.endsWith(QLatin1String("-18")))
        {
            return QStringLiteral("lldb version 18.1.8\n");
        }
        if (base.endsWith(QLatin1String("-14")))
        {
            return QStringLiteral("lldb version 14.0.6\n");
        }
        return QStringLiteral("lldb version 18.1.0\n");
    }
    if (base == QLatin1String("ruff"))
    {
        return QStringLiteral("ruff 0.14.0\n");
    }
    if (base == QLatin1String("black"))
    {
        return QStringLiteral("black, 25.9.0 (compiled: yes)\n");
    }
    return {};
}

QString targetTriple()
{
    const QString configured = qEnvironmentVariable("GUSU_TEST_TOOL_TARGET");
    return configured.isEmpty() ? QStringLiteral("x86_64-linux-gnu") : configured;
}

QString rustcVersion()
{
    return QStringLiteral("rustc 1.83.0 (90b35a623 2024-11-26)\n"
                          "binary: rustc\n"
                          "host: x86_64-unknown-linux-gnu\n"
                          "release: 1.83.0\n");
}

QString rustcSibling()
{
    const QFileInfo self { QCoreApplication::applicationFilePath() };
    const QString suffix = self.suffix();
    const QString fileName = QStringLiteral("rustc") + (suffix.isEmpty() ? QString {} : QLatin1Char('.') + suffix);
    return self.absoluteDir().filePath(fileName);
}

QString rustupToolchains()
{
    return QStringLiteral("stable-x86_64-unknown-linux-gnu (default)\n"
                          "1.83.0-x86_64-unknown-linux-gnu\n");
}

int emulateTool(const QString& base, const QStringList& arguments)
{
    if (base == QLatin1String("gcc") || base == QLatin1String("g++") || base == QLatin1String("c++") ||
        base == QLatin1String("clang") || base == QLatin1String("clang++") || base == QLatin1String("cc"))
    {
        if (arguments.contains(QStringLiteral("-dumpmachine")))
        {
            writeText(stdout, targetTriple() + QLatin1Char('\n'));
            return 0;
        }
        if (arguments.contains(QStringLiteral("--version")))
        {
            writeText(stdout, toolVersion(base));
            return 0;
        }
        return 0;
    }

    if (base == QLatin1String("cmake") || base.startsWith(QLatin1String("gdb")) ||
        base.startsWith(QLatin1String("lldb")))
    {
        if (arguments.contains(QStringLiteral("--version")))
        {
            writeText(stdout, toolVersion(base));
        }
        return 0;
    }

    if (base == QLatin1String("ruff") || base == QLatin1String("black"))
    {
        if (arguments.contains(QStringLiteral("--version")))
        {
            writeText(stdout, toolVersion(base));
            return 0;
        }
        std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
        QString text = QString::fromUtf8(input.c_str(), int(input.size()));
        text.replace(QLatin1Char { '\t' }, QStringLiteral("    "));
        writeText(stdout, text);
        return 0;
    }

    if (base == QLatin1String("rustc"))
    {
        if (arguments.contains(QStringLiteral("-vV")))
        {
            writeText(stdout, rustcVersion());
        }
        else if (arguments.contains(QStringLiteral("--version")))
        {
            writeText(stdout, QStringLiteral("rustc 1.83.0 (90b35a623 2024-11-26)\n"));
        }
        return 0;
    }

    if (base == QLatin1String("rustup"))
    {
        if (arguments.size() >= 2 && arguments.at(0) == QLatin1String("toolchain") &&
            arguments.at(1) == QLatin1String("list"))
        {
            writeText(stdout, rustupToolchains());
            return 0;
        }
        if (!arguments.isEmpty() && arguments.at(0) == QLatin1String("which"))
        {
            const QString configured = qEnvironmentVariable("GUSU_TEST_TOOL_RUSTC");
            writeText(stdout, (configured.isEmpty() ? rustcSibling() : configured) + QLatin1Char('\n'));
            return 0;
        }
        if (!arguments.isEmpty() && arguments.at(0) == QLatin1String("run"))
        {
            writeText(stdout, rustcVersion());
            return 0;
        }
        return 0;
    }

    return 0;
}

bool appendText(const QString& path, const QString& text)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
    {
        return false;
    }
    return file.write(text.toUtf8()) == text.toUtf8().size();
}

int runConfiguredProgram(const QString& program, const QStringList& arguments)
{
    QStringList childArguments;
    const int extraCount = qEnvironmentVariableIntValue("GUSU_TEST_TOOL_EXEC_ARG_COUNT");
    for (int index = 1; index <= extraCount; ++index)
    {
        childArguments.append(
            qEnvironmentVariable(qPrintable(QStringLiteral("GUSU_TEST_TOOL_EXEC_ARG_%1").arg(index))));
    }
    childArguments.append(arguments);

    QProcess child;
    child.setProgram(program);
    child.setArguments(childArguments);
    child.setProcessChannelMode(QProcess::ForwardedChannels);
    child.setInputChannelMode(QProcess::ForwardedInputChannel);
    child.start();
    if (!child.waitForStarted(-1))
    {
        return 127;
    }
    child.waitForFinished(-1);
    return child.exitStatus() == QProcess::NormalExit ? child.exitCode() : 1;
}

int genericCommand(const QStringList& arguments)
{
    int exitCode = 0;
    bool ok = true;

    for (int index = 0; index < arguments.size(); ++index)
    {
        const QString& argument = arguments.at(index);

        if (argument == QLatin1String("--print") && index + 1 < arguments.size())
        {
            writeText(stdout, arguments.at(++index));
        }
        else if (argument == QLatin1String("--print-line") && index + 1 < arguments.size())
        {
            writeText(stdout, arguments.at(++index) + QLatin1Char('\n'));
        }
        else if (argument == QLatin1String("--err") && index + 1 < arguments.size())
        {
            writeText(stderr, arguments.at(++index));
        }
        else if (argument == QLatin1String("--err-line") && index + 1 < arguments.size())
        {
            writeText(stderr, arguments.at(++index) + QLatin1Char('\n'));
        }
        else if (argument == QLatin1String("--append") && index + 2 < arguments.size())
        {
            const QString path = arguments.at(++index);
            ok = appendText(path, arguments.at(++index)) && ok;
        }
        else if (argument == QLatin1String("--append-line") && index + 2 < arguments.size())
        {
            const QString path = arguments.at(++index);
            ok = appendText(path, arguments.at(++index) + QLatin1Char('\n')) && ok;
        }
        else if (argument == QLatin1String("--sleep-ms") && index + 1 < arguments.size())
        {
            bool parsed = false;
            const int milliseconds = arguments.at(++index).toInt(&parsed);
            if (parsed && milliseconds > 0)
            {
                QThread::msleep(static_cast<unsigned long>(milliseconds));
            }
        }
        else if (argument == QLatin1String("--increment") && index + 2 < arguments.size())
        {
            const QString path = arguments.at(++index);
            const QString prefix = arguments.at(++index);
            qint64 value = 0;
            {
                QFile input { path };
                if (input.open(QIODevice::ReadOnly))
                {
                    bool parsed = false;
                    value = input.readAll().trimmed().toLongLong(&parsed);
                    if (!parsed)
                    {
                        value = 0;
                    }
                }
            }
            ++value;
            QFile output { path };
            if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate))
            {
                ok = false;
            }
            else
            {
                ok = output.write(QByteArray::number(value)) == QByteArray::number(value).size() && ok;
            }
            writeText(stdout, prefix + QString::number(value));
        }
        else if (argument == QLatin1String("--exit") && index + 1 < arguments.size())
        {
            bool parsed = false;
            const int code = arguments.at(++index).toInt(&parsed);
            ok = parsed && ok;
            if (parsed)
            {
                exitCode = code;
            }
        }
        else if (argument == QLatin1String("--read-line") && index + 1 < arguments.size())
        {
            QString prefix = arguments.at(++index);
            std::string line;
            std::getline(std::cin, line);
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            writeText(stdout, prefix + QString::fromLocal8Bit(line.c_str()));
        }
        else if (argument == QLatin1String("--read-line-raw") && index + 1 < arguments.size())
        {
            const QByteArray prefix = arguments.at(++index).toUtf8();
            std::string line;
            std::getline(std::cin, line);
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            std::fwrite(prefix.constData(), 1, size_t(prefix.size()), stdout);
            std::fwrite(line.data(), 1, line.size(), stdout);
            std::fflush(stdout);
        }
        else if (argument == QLatin1String("--stdin"))
        {
            std::string input((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
            writeText(stdout, QString::fromUtf8(input.c_str(), int(input.size())));
        }
    }

    return ok ? exitCode : 1;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

#if defined(Q_OS_WIN)
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#endif

    const QStringList arguments = app.arguments();
    const QString program = arguments.value(0);
    const QString base = QFileInfo { program }.completeBaseName().toLower();
    const QStringList toolArguments = arguments.mid(1);

    const QString logPath = qEnvironmentVariable("GUSU_TEST_TOOL_LOG");
    if (!logPath.isEmpty() && arguments.size() > 1)
    {
        appendText(logPath, toolArguments.join(QLatin1Char(' ')) + QLatin1Char('\n'));
    }

    const int sleepMs = qEnvironmentVariableIntValue("GUSU_TEST_TOOL_SLEEP_MS");
    if (sleepMs > 0)
    {
        QThread::msleep(static_cast<unsigned long>(sleepMs));
    }

    // A wrapper that returns success but prints fixed text (the KARE shim shape) is a real
    // failure mode of discovered tools. Tests that model it set the output explicitly.
    const QString fixedOutput = qEnvironmentVariable("GUSU_TEST_TOOL_STDOUT");
    if (!fixedOutput.isEmpty())
    {
        writeText(stdout, fixedOutput);
    }

    if (qEnvironmentVariableIsSet("GUSU_TEST_TOOL_EXIT"))
    {
        return qEnvironmentVariableIntValue("GUSU_TEST_TOOL_EXIT");
    }

    const QString execProgram = qEnvironmentVariable("GUSU_TEST_TOOL_EXEC_PROGRAM");
    if (!execProgram.isEmpty())
    {
        return runConfiguredProgram(execProgram, toolArguments);
    }

    const QString version = toolVersion(base);
    if (!version.isEmpty() || base == QLatin1String("gcc") || base == QLatin1String("g++") ||
        base == QLatin1String("c++") || base == QLatin1String("clang") || base == QLatin1String("clang++") ||
        base == QLatin1String("cc") || base == QLatin1String("rustc") || base == QLatin1String("rustup"))
    {
        return emulateTool(base, toolArguments);
    }

    return genericCommand(toolArguments);
}
