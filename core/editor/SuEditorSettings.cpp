// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorSettings.h"

#include "SuTextViewer.h"

#include <QcwSettings.h>
#include <QcwTopicService.h>

#include <QFontDatabase>
#include <QFontMetricsF>

QT_BEGIN_NAMESPACE

SuEditorSettings SuEditorSettings::defaults()
{
    return {};
}

SuEditorSettings SuEditorSettings::load()
{
    const QSettings settings = QcwSettings::get();
    SuEditorSettings result = defaults();
    result.font = settings.value(FontKey).toString();
    result.onlyMonospacedFonts = settings.value(OnlyMonospacedFontsKey, result.onlyMonospacedFonts).toBool();
    result.tabWidth = qBound(1, settings.value(TabWidthKey, result.tabWidth).toInt(), 16);
    result.insertSpaces = settings.value(InsertSpacesKey, result.insertSpaces).toBool();
    result.vim = settings.value(VimKey, result.vim).toBool();
    result.wordWrap = settings.value(WordWrapKey, result.wordWrap).toBool();
    result.lineNumbers = settings.value(LineNumbersKey, result.lineNumbers).toBool();
    result.overviewRuler = settings.value(OverviewRulerKey, result.overviewRuler).toBool();
    result.autoCompletion = settings.value(AutoCompletionKey, result.autoCompletion).toBool();
    result.completionMinChars = qBound(1, settings.value(CompletionMinCharsKey, result.completionMinChars).toInt(), 10);
    result.problemsInline = settings.value(ProblemsInlineKey, result.problemsInline).toBool();
    result.problemGutter = settings.value(ProblemsGutterKey, result.problemGutter).toBool();
    result.problemLines = settings.value(ProblemLinesKey, result.problemLines).toBool();
    result.informationProblems = settings.value(InformationProblemsKey, result.informationProblems).toBool();
    return result;
}

void SuEditorSettings::save(const SuEditorSettings& settings)
{
    QSettings store = QcwSettings::get();
    store.setValue(FontKey, settings.font);
    store.setValue(OnlyMonospacedFontsKey, settings.onlyMonospacedFonts);
    store.setValue(TabWidthKey, qBound(1, settings.tabWidth, 16));
    store.setValue(InsertSpacesKey, settings.insertSpaces);
    store.setValue(VimKey, settings.vim);
    store.setValue(WordWrapKey, settings.wordWrap);
    store.setValue(LineNumbersKey, settings.lineNumbers);
    store.setValue(OverviewRulerKey, settings.overviewRuler);
    store.setValue(AutoCompletionKey, settings.autoCompletion);
    store.setValue(CompletionMinCharsKey, qBound(1, settings.completionMinChars, 10));
    store.setValue(ProblemsInlineKey, settings.problemsInline);
    store.setValue(ProblemsGutterKey, settings.problemGutter);
    store.setValue(ProblemLinesKey, settings.problemLines);
    store.setValue(InformationProblemsKey, settings.informationProblems);
}

QFont SuEditorSettings::resolvedFont() const
{
    if (!font.trimmed().isEmpty())
    {
        QFont configured;
        if (configured.fromString(font) && !configured.family().isEmpty())
        {
            return configured;
        }
    }

    return systemFont();
}

QFont SuEditorSettings::systemFont()
{
    return QFontDatabase::systemFont(QFontDatabase::FixedFont);
}

void SuEditorSettings::applyTo(SuTextViewer* viewer) const
{
    if (!viewer)
    {
        return;
    }

    const QFont viewerFont = resolvedFont();
    viewer->setFont(viewerFont);
    viewer->setTabStopDistance(QFontMetricsF { viewerFont }.horizontalAdvance(QLatin1Char { ' ' }) *
                               qMax(1, tabWidth));
}

void SuEditorSettings::publishChanged()
{
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString { ChangedTopic });
    }
}

QT_END_NAMESPACE
