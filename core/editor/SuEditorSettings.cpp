// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorSettings.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuTextViewer.h"

#include <QcwSettings.h>
#include <QcwTopicService.h>

#include <QAction>
#include <QFontDatabase>
#include <QFontInfo>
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
    result.showWhitespace = settings.value(ShowWhitespaceKey, result.showWhitespace).toBool();
    result.lineNumbers = settings.value(LineNumbersKey, result.lineNumbers).toBool();
    result.overviewRuler = settings.value(OverviewRulerKey, result.overviewRuler).toBool();
    result.autoCompletion = settings.value(AutoCompletionKey, result.autoCompletion).toBool();
    result.completionMinChars = qBound(1, settings.value(CompletionMinCharsKey, result.completionMinChars).toInt(), 10);
    result.problemsInline = settings.value(ProblemsInlineKey, result.problemsInline).toBool();
    result.problemGutter = settings.value(ProblemsGutterKey, result.problemGutter).toBool();
    result.problemLines = settings.value(ProblemLinesKey, result.problemLines).toBool();
    result.informationProblems = settings.value(InformationProblemsKey, result.informationProblems).toBool();
    result.defaultEncoding = settings.value(DefaultEncodingKey, result.defaultEncoding).toString();
    result.newFileBom = settings.value(NewFileBomKey, result.newFileBom).toBool();
    result.newFileLineEnding = settings.value(NewFileLineEndingKey, result.newFileLineEnding).toString();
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
    store.setValue(ShowWhitespaceKey, settings.showWhitespace);
    store.setValue(LineNumbersKey, settings.lineNumbers);
    store.setValue(OverviewRulerKey, settings.overviewRuler);
    store.setValue(AutoCompletionKey, settings.autoCompletion);
    store.setValue(CompletionMinCharsKey, qBound(1, settings.completionMinChars, 10));
    store.setValue(ProblemsInlineKey, settings.problemsInline);
    store.setValue(ProblemsGutterKey, settings.problemGutter);
    store.setValue(ProblemLinesKey, settings.problemLines);
    store.setValue(InformationProblemsKey, settings.informationProblems);
    store.setValue(DefaultEncodingKey, settings.defaultEncoding);
    store.setValue(NewFileBomKey, settings.newFileBom);
    store.setValue(NewFileLineEndingKey, settings.newFileLineEnding);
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
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (QFontInfo { font }.fixedPitch())
    {
        return font;
    }

    // Some platform themes (notably the offscreen theme without a fontconfig-style
    // "monospace" alias) return a family name that the font database resolves to a
    // proportional fallback. An editor needs a real fixed-pitch face for tabs and cells
    // to line up, so pick the first installed fixed-pitch family instead.
    for (const QString& family : QFontDatabase::families())
    {
        if (!QFontDatabase::isFixedPitch(family))
        {
            continue;
        }
        font.setFamily(family);
        if (QFontInfo { font }.fixedPitch())
        {
            return font;
        }
    }
    return font;
}

void SuEditorSettings::applyTo(SuTextViewer* viewer, int zoomPercent) const
{
    if (!viewer)
    {
        return;
    }

    QFont viewerFont = resolvedFont();
    const int percent = qBound(MinZoomPercent, zoomPercent, MaxZoomPercent);
    if (percent != 100)
    {
        if (viewerFont.pixelSize() > 0)
        {
            viewerFont.setPixelSize(qMax(1, qRound(viewerFont.pixelSize() * percent / 100.0)));
        }
        else if (viewerFont.pointSizeF() > 0.0)
        {
            viewerFont.setPointSizeF(qMax(1.0, viewerFont.pointSizeF() * percent / 100.0));
        }
    }
    viewer->setFont(viewerFont);
    viewer->setTabStopDistance(QFontMetricsF { viewerFont }.horizontalAdvance(QLatin1Char { ' ' }) *
                               qMax(1, tabWidth));
}

QAction* SuEditorSettings::createWordWrapAction(QObject* parent)
{
    auto* action = new QAction { parent };
    action->setCheckable(true);
    action->setChecked(load().wordWrap);
    action->setIcon(SuIcons::icon(SuIconNames::WordWrap));
    QObject::connect(action, &QAction::toggled, action, [](bool checked)
    {
        SuEditorSettings settings = load();
        if (settings.wordWrap == checked)
        {
            return;
        }
        settings.wordWrap = checked;
        save(settings);
        publishChanged();
    });
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString { ChangedTopic }, action, [action](const QVariantMap&)
        {
            const QSignalBlocker blocker { action };
            action->setChecked(load().wordWrap);
        });
    }
    return action;
}

void SuEditorSettings::publishChanged()
{
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString { ChangedTopic });
    }
}

QT_END_NAMESPACE
