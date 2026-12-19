// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QPair>
#include <QString>
#include <QWidget>
#include <QVariantMap>
#include <qcontainerfwd.h>

QT_BEGIN_NAMESPACE

class QScrollArea;
class SuProject;
class SuProjectCreator;
class SuProjectCreatingPanelPrivate;

/**
 * @class SuProjectCreatingPanel
 * @brief Collects the input for one project type and delegates to its creator.
 *
 * @details The base panel owns the fields every project type needs: the project name, the
 * project directory, a directory chooser and an error label. A concrete panel adds its own
 * fields to customArea() and keeps their values for its concrete creator.
 *
 * The panel performs no project checks and creates no project files. validate() forwards the
 * name and location to SuProjectCreator::validateTarget(); create() forwards them to
 * SuProjectCreator::createOrAdd(). One New Project flow therefore covers both a new directory
 * and an existing project. The panel only reports the result, updates the error label and
 * emits readyToCreate() when the creator's answer changes.
 *
 * Type-specific values stay between a concrete panel and its concrete creator; they are not
 * passed through SuProjectContext.
 *
 * The dialog owns the panel through its QStackedWidget; the plugin manager owns the creator
 * passed to the constructor, so both outlive the panel.
 */
class GUSU_EXPORT SuProjectCreatingPanel : public QWidget
{
    Q_OBJECT
public:
    explicit SuProjectCreatingPanel(SuProjectCreator* creator, QWidget* parent = nullptr);
    ~SuProjectCreatingPanel() override;

    /**
     * @brief Asks the creator to create a new project or add an existing project.
     * @return The project on success, or nullptr with the creator's error message.
     *
     * @details The project is owned by the caller; the dialog hands it to
     * SuProjectManager::add() and discards it when that call refuses it.
     */
    QPair<SuProject*, QString> create();

    /// Whether the creator currently accepts the assembled context.
    bool canCreate() const;

    /// Forwards a failed project to the creator's cleanup hook before deleting it.
    void discardProject(SuProject* project);

    /**
     * @brief Validates the name and location through the creator.
     * @return True with an empty message when the creator accepts the input.
     */
    QPair<bool, QString> validate() const;

    virtual QVariantMap extraData() const
    {
        return {};
    }

signals:
    /// Emitted after a field changed and the creator's answer became valid or invalid.
    void readyToCreate(bool ready);

protected:
    /// Re-runs validate(), updates the error label and emits readyToCreate().
    void updateReadyState();

    /// The scroll area a derived panel fills with its type-specific fields.
    QScrollArea* customArea();

    /// The trimmed project name currently entered.
    QString projectName() const;

    /// The trimmed project directory currently entered.
    QString projectDirectory() const;

private:
    SuProjectCreatingPanelPrivate* impl;
};

QT_END_NAMESPACE
