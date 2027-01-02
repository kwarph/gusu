// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include "SuPreferencesPage.h"

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QLabel;

/**
 * @class SuPreferencesOverviewPage
 * @brief The page shown for a preferences tree node that has no settings of its own.
 *
 * @details The preferences tree is built from page groups. Intermediate groups such as
 * `cpp/build` or `rust/build/systems` are needed to organize their children, but they have no
 * page to edit. This page fills that gap: it shows a short description of the group and a
 * hyperlink for every direct child page (or child group, which opens its own overview).
 *
 * `SuPreferenceCategories` registers one overview for every ancestor group that has no real
 * page, so every registered plugin gets a useful page without registering one itself.
 * Descriptions come from the same module; a group without a specific description
 * gets a generic sentence naming the group.
 *
 * The page edits no settings: loadSettings()/restoreDefaults() are intentionally no-ops.
 */
class GUSU_EXPORT SuPreferencesOverviewPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    /// @param children Direct child groups as (settings group, tree label), in display order.
    SuPreferencesOverviewPage(QString group,
                              QString title,
                              QString description,
                              QList<QPair<QString, QString>> children,
                              QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

    /// Replaces the overview's translated title, description and child links. Used when the
    /// preferences language changes; the page keeps its registered group.
    void setOverview(const QString& title,
                     const QString& description,
                     const QList<QPair<QString, QString>>& children);

private:
    void activateGroup(const QString& group);

    QString mGroup;
    QString mTitle;
    QString mDescription;
    QStringList mChildLabels;
    QLabel* mDescriptionLabel { nullptr };
    QLabel* mLinkLabel { nullptr };
};

QT_END_NAMESPACE
