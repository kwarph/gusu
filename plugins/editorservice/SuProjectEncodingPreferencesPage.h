// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QComboBox;
class QLabel;

/**
 * @class SuProjectEncodingPreferencesPage
 * @brief The project-level text encoding override.
 *
 * @details The value is stored in the project INI under `gusu/editor/encoding/project`; an
 * empty value inherits the workspace default. It is the fallback for files that have no BOM
 * and are not strict UTF-8, and a document can always be reopened with another encoding from
 * its editor.
 */
class SuProjectEncodingPreferencesPage : public SuPreferencesPage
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
    void populateEncodingCombo();
    void writeSettings();

    QComboBox* mEncoding { nullptr };
    QLabel* mEncodingLabel { nullptr };
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
