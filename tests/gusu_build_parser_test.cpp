// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The generic build diagnostic parser behind SuBuildDiagnosticParser.

#include "SuBuildOutputParser.h"
#include "SuBuildDiagnosticParser.h"

#include <QCoreApplication>
#include <QTextStream>

#include <memory>

namespace
{

int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

QList<SuBuildDiagnostic> feed(SuBuildDiagnosticParser& parser,
                              SuBuildStream stream,
                              SuBuildPhase phase,
                              const QByteArray& data)
{
    return parser.consume(stream, phase, data);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    std::unique_ptr<SuBuildDiagnosticParser> parser =
        std::make_unique<SuBuildOutputParser>(QStringLiteral("/project"));

    QList<SuBuildDiagnostic> diagnostics =
        feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "/project/a.cpp:10:5: error: bad\n");
    check(diagnostics.size() == 1, QStringLiteral("absolute GCC error line is parsed"));
    const SuBuildDiagnostic& error = diagnostics.first();
    check(error.path == QStringLiteral("/project/a.cpp") && error.line == 10 && error.column == 5,
          QStringLiteral("path, line and column are captured"));
    check(error.severity == SuBuildSeverity::Error && error.message == QStringLiteral("bad"),
          QStringLiteral("severity and message are captured"));
    check(error.source == QStringLiteral("compiler") && error.category == QStringLiteral("compile"),
          QStringLiteral("building phase maps to compiler/compile"));

    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "src/b.cpp:2: warning: careful\n");
    check(diagnostics.size() == 1, QStringLiteral("missing column is accepted"));
    check(diagnostics.first().path == QStringLiteral("/project/src/b.cpp") && diagnostics.first().column == 0,
          QStringLiteral("relative paths resolve against the project directory"));
    check(diagnostics.first().severity == SuBuildSeverity::Warning, QStringLiteral("warning severity is captured"));

    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Configuring, "CMakeLists.txt:1: error: cfg\n");
    check(diagnostics.size() == 1 && diagnostics.first().source == QStringLiteral("cmake") &&
              diagnostics.first().category == QStringLiteral("configure"),
          QStringLiteral("configure phase maps to cmake/configure"));

    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building,
                       "a.cpp:1:1: error: \x1b[31mred\x1b[0m\n");
    check(diagnostics.size() == 1 && diagnostics.first().message == QStringLiteral("red"),
          QStringLiteral("ANSI escapes are stripped"));

    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "a.cpp:4: note: n\r\n");
    check(diagnostics.size() == 1 && diagnostics.first().message == QStringLiteral("n"),
          QStringLiteral("CRLF lines are accepted"));

    check(feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "a.cpp:5:5: error: wait").isEmpty(),
          QStringLiteral("incomplete line produces nothing"));
    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "\n");
    check(diagnostics.size() == 1 && diagnostics.first().message == QStringLiteral("wait"),
          QStringLiteral("completed line is parsed on the next chunk"));

    feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "a.cpp:6:1: error: out");
    diagnostics = feed(*parser, SuBuildStream::Stderr, SuBuildPhase::Building, "b.cpp:7:1: error: err\n");
    check(diagnostics.size() == 1 && diagnostics.first().path == QStringLiteral("/project/b.cpp"),
          QStringLiteral("stdout and stderr buffers are independent"));
    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "\n");
    check(diagnostics.size() == 1 && diagnostics.first().path == QStringLiteral("/project/a.cpp"),
          QStringLiteral("stdout partial line completes independently"));

    feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "partial");
    parser->reset();
    check(feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building, "partial\n").isEmpty(),
          QStringLiteral("reset drops buffered partial lines"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
