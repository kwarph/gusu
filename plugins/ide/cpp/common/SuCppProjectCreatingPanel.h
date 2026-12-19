// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectCreatingPanel.h"
#include "SuCppProjectTypes.h"

#include <QVariantMap>
#include <qcontainerfwd.h>

QT_BEGIN_NAMESPACE

class QVBoxLayout;

class SuCppProjectCreatingPanelPrivate;

class SuCppProjectCreatingPanel : public SuProjectCreatingPanel
{
    Q_OBJECT

public:
    explicit SuCppProjectCreatingPanel(SuProjectCreator* creator, QWidget* parent = nullptr);
    ~SuCppProjectCreatingPanel() override;

    bool isCppProject() const;
    QString languageStandard() const;
    SuCppTargetType targetType() const;

    /// The type-specific fields; disabled for an existing/non-empty project directory.
    QWidget* extraDataWidget() const;

    QVariantMap extraData() const override
    {
        return { { "isCppProject", isCppProject() },
                 { "languageStandard", languageStandard() },
                 { "targetType", static_cast<int>(targetType()) } };
    }

protected:
    QVBoxLayout* extraDataLayout() const; // New widgets should be placed in this layout.
    int indexOfBottomSpacer() const;      // New widgets can be inserted before bottomSpacer

private:
    SuCppProjectCreatingPanelPrivate* impl;

    friend class SuCppProjectCreatingPanelPrivate;
};

QT_END_NAMESPACE
