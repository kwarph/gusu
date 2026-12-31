// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildDiagnosticParser.h"
#include "SuGlobal.h"
#include "SuTextEncoding.h"

#include <QByteArray>
#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuBuildOutputParser
 * @brief Extracts compiler/build-system diagnostics from stdout or stderr chunks.
 *
 * @details The parser decodes each stream with the configured tool output encoding and buffers
 * incomplete lines. Console and log consumers still receive the decoded output separately.
 * It recognizes the common GNU-style diagnostic shape; adapters extend parseLine() for
 * build-system-specific lines.
 */
class GUSU_EXPORT SuBuildOutputParser : public SuBuildDiagnosticParser
{
public:
    /**
     * @param sourceId Diagnostic source label used for configure-phase diagnostics. Empty uses
     *        the default label (`cmake`); an adapter passes its own id so Meson configure
     *        output is not attributed to CMake. Build-phase compiler/linker diagnostics keep
     *        `compiler` regardless; an adapter that recognizes its own build-tool lines sets the
     *        source explicitly.
     */
    explicit SuBuildOutputParser(QString projectDirectory = {}, QString sourceId = {});

    void reset() override;
    QList<SuBuildDiagnostic> consume(SuBuildStream stream, SuBuildPhase phase, const QByteArray& data) override;

protected:
    /// Parses one complete line. Subclasses extend the generic GNU-style grammar and call the
    /// base implementation first, so compiler output keeps working in every adapter.
    virtual QList<SuBuildDiagnostic> parseLine(const QString& line, SuBuildPhase phase) const;

    /// Diagnostic source for @p phase: the explicit source id while configuring, `compiler`
    /// for build/clean/install phases.
    QString sourceFor(SuBuildPhase phase) const;

    /// Resolves a diagnostic path against the project directory, as the generic parser does.
    QString absolutePath(const QString& path) const;

    /// Removes ANSI colour escapes before matching.
    static QString withoutAnsi(const QString& text);

private:
    QString mProjectDirectory;
    QString mSourceId;
    SuTextStreamDecoder mStdoutDecoder { SuTextEncoding::toolEncoding() };
    SuTextStreamDecoder mStderrDecoder { SuTextEncoding::toolEncoding() };
    QString mStdout;
    QString mStderr;
};

QT_END_NAMESPACE
