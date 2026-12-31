// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;

/**
 * @class SuProjectEncodingPreferencesPage
 * @brief The project-level text encoding fallback and path encoding rules.
 *
 * @details The project encoding is stored in the project INI under
 * `gusu/editor/encoding/project`; an empty value inherits the workspace default. The path rules
 * are a JSON array under `gusu/editor/encoding/rules`; the first rule whose glob matches the
 * project-relative path overrides the project fallback. BOM detection and a document's
 * explicit Reopen with Encoding still take precedence.
 */
class GUSU_EXPORT SuProjectEncodingPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuProjectEncodingPreferencesPage(QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    struct RuleRow
    {
        QString pattern;
        QString encoding;
    };

    void populateEncodingCombo();
    void writeSettings();
    void rebuildRuleTable();
    void addRule();
    void removeRule();
    void moveRule(int delta);
    void updateRuleValidity(int row);

    QComboBox* mEncoding { nullptr };
    QLabel* mEncodingLabel { nullptr };
    QLabel* mRulesLabel { nullptr };
    QLabel* mRulesHint { nullptr };
    QTableWidget* mRuleTable { nullptr };
    QPushButton* mAddRule { nullptr };
    QPushButton* mRemoveRule { nullptr };
    QPushButton* mRuleUp { nullptr };
    QPushButton* mRuleDown { nullptr };
    QList<RuleRow> mRules;
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
