// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

struct SuMesonSource
{
    QString value;
    int start { 0 };
    int end { 0 };
    int valueStart { 0 };
    int valueEnd { 0 };
    bool inFiles { false };
};

struct SuMesonTarget
{
    QString function;
    QString name;
    int nameEnd { 0 };
    int insertAt { 0 };
    QList<SuMesonSource> sources;
    bool dynamic { false };
};

/// The editable subset of meson.build: one executable/library target with literal sources,
/// optionally inside files('...'). Variables, lists and generated sources are marked dynamic.
class SuMesonFileModel
{
public:
    explicit SuMesonFileModel(QString text);

    const QList<SuMesonTarget>& targets() const { return mTargets; }
    const QList<SuMesonSource>& sources() const;
    bool hasErrors() const { return !mError.isEmpty(); }
    QString error() const { return mError; }

    QString withSourceAdded(const QString& relativePath) const;
    QString withSourceRemoved(const SuMesonSource& source) const;
    QString withSourceReplaced(const SuMesonSource& source, const QString& relativePath) const;
    const SuMesonSource* sourceFor(const QString& normalizedPath) const;

    static bool isSourcePath(const QString& path);
    static QString normalizePath(QString path);

private:
    void parse();
    void parseCall(int openParen);

    QString mText;
    QList<SuMesonTarget> mTargets;
    QString mError;
};

QT_END_NAMESPACE
