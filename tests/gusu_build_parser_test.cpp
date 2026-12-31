// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The generic build diagnostic parser behind SuBuildDiagnosticParser.

#include "SuBuildOutputParser.h"
#include "SuBuildDiagnosticParser.h"
#include "SuTextEncoding.h"

#include <QCoreApplication>
#include <QSettings>
#include <QTextStream>

#include <QcwSettings.h>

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

    // MSVC compiler output uses `path(line,column): error Cxxxx: message`, optionally behind
    // MSBuild's project prefix.
    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building,
                       "/project/main.cpp(10,5): error C2065: 'x': undeclared identifier\n");
    check(diagnostics.size() == 1, QStringLiteral("an MSVC error line with a column is parsed"));
    if (diagnostics.size() == 1)
    {
        const SuBuildDiagnostic& diagnostic = diagnostics.first();
        check(diagnostic.path == QStringLiteral("/project/main.cpp") && diagnostic.line == 10 &&
                  diagnostic.column == 5,
              QStringLiteral("MSVC path, line and column are captured"));
        check(diagnostic.severity == SuBuildSeverity::Error && diagnostic.code == QStringLiteral("C2065") &&
                  diagnostic.message == QStringLiteral("'x': undeclared identifier"),
              QStringLiteral("MSVC severity, code and message are captured"));
        check(diagnostic.source == QStringLiteral("compiler") && diagnostic.category == QStringLiteral("compile"),
              QStringLiteral("MSVC build-phase diagnostics keep compiler/compile"));
    }

    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building,
                       "1>src/main.cpp(3): warning C4101: 'y': unreferenced local variable\n");
    check(diagnostics.size() == 1 && diagnostics.first().path == QStringLiteral("/project/src/main.cpp") &&
              diagnostics.first().line == 3 && diagnostics.first().column == 0 &&
              diagnostics.first().severity == SuBuildSeverity::Warning &&
              diagnostics.first().code == QStringLiteral("C4101"),
          QStringLiteral("an MSBuild-prefixed MSVC warning without a column is parsed"));

    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building,
                       "/project/inc.h(1): fatal error C1083: Cannot open include file\n");
    check(diagnostics.size() == 1 && diagnostics.first().severity == SuBuildSeverity::Error &&
              diagnostics.first().code == QStringLiteral("C1083"),
          QStringLiteral("an MSVC fatal error is an error diagnostic"));

    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Building,
                       "foo.obj : error LNK2019: unresolved external symbol x\n");
    check(diagnostics.size() == 1 && diagnostics.first().path == QStringLiteral("/project/foo.obj") &&
              diagnostics.first().line == 0 && diagnostics.first().code == QStringLiteral("LNK2019") &&
              diagnostics.first().severity == SuBuildSeverity::Error,
          QStringLiteral("an MSVC linker error without a line is parsed as a compiler diagnostic"));

    diagnostics = feed(*parser, SuBuildStream::Stdout, SuBuildPhase::Configuring,
                       "/project/CMakeLists.txt(7): error C0000: configure-time MSVC shape\n");
    check(diagnostics.size() == 1 && diagnostics.first().source == QStringLiteral("cmake") &&
              diagnostics.first().category == QStringLiteral("configure"),
          QStringLiteral("MSVC shapes follow the configure-phase source/category"));

    // A non-UTF-8 MSVC diagnostic is decoded with the configured tool output encoding, and a
    // multi-byte character split across process chunks survives the parser's stream decoder.
    QSettings toolStore { QcwSettings::get() };
    const QVariant previousToolEncoding = toolStore.value(SuTextEncoding::ToolEncodingKey);
    toolStore.setValue(SuTextEncoding::ToolEncodingKey, QStringLiteral("GBK"));
    auto gbkParser = std::make_unique<SuBuildOutputParser>(QStringLiteral("/project"));
    if (previousToolEncoding.isValid() && !previousToolEncoding.toString().isEmpty())
    {
        toolStore.setValue(SuTextEncoding::ToolEncodingKey, previousToolEncoding);
    }
    else
    {
        toolStore.remove(SuTextEncoding::ToolEncodingKey);
    }
    bool encoded = false;
    const QByteArray gbkLine = SuTextEncoding::encode(QString::fromUtf8("main.cpp(1): error C2001: 中文\n"),
                                                      QStringLiteral("GBK"), false, &encoded);
    check(encoded && gbkLine.contains(QByteArray::fromHex("d6d0")),
          QStringLiteral("the GBK parser fixture is encoded"));
    const int split = gbkLine.indexOf(QByteArray::fromHex("d6d0")) + 1;
    check(feed(*gbkParser, SuBuildStream::Stdout, SuBuildPhase::Building, gbkLine.left(split)).isEmpty(),
          QStringLiteral("a chunk ending inside a GBK character produces no diagnostic yet"));
    diagnostics = feed(*gbkParser, SuBuildStream::Stdout, SuBuildPhase::Building, gbkLine.mid(split));
    check(diagnostics.size() == 1 && diagnostics.first().path == QStringLiteral("/project/main.cpp") &&
              diagnostics.first().message == QString::fromUtf8("中文"),
          QStringLiteral("a GBK MSVC diagnostic decodes across chunk boundaries"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
