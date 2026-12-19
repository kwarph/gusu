// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QcwDockingTypes.h>
#include <QcwPerspective.h>

#include <QMap>

QT_BEGIN_NAMESPACE

class GUSU_EXPORT SuPerspective : public QcwPerspective
{
    Q_OBJECT
public:
    explicit SuPerspective(QcwWindow* window);

    void createInitialLayout() override;

    QcwTabFolder* getFolder(const QLatin1String& folderName) const
    {
        return mNamedFolders.value(folderName);
    }

    /**
     * @brief The folder of this perspective that currently shows a view of @p viewType.
     * @return The folder, or nullptr when no such view is laid out here.
     *
     * @details `getFolder()` only knows the folders `createInitialLayout()` built: a restored
     * perspective recreates its folders from the saved state, which carries no folder name, so
     * the named map is empty after a restart. This helper answers the restore-safe question a
     * tool view asks when it must insert itself next to an existing one: which folder shows the
     * Problems view, for example. Docked folders, floating folders and folders parked in a fast
     * view tool bar are all considered.
     */
    QcwTabFolder* folderOfViewType(QLatin1String viewType) const;

    /**
     * @brief Ensures a view type is created and placed next to @p nearViewType.
     *
     * @details A restored perspective only recreates the views named in its saved state, so a
     * view type not present in that state is absent until the layout is reset. The VCS console
     * uses this to insert itself into the folder that already holds the Build console when a
     * remote Git command starts. Returns the existing window view, the newly inserted view, or
     * null when no anchor folder or creator is available.
     */
    QcwView* ensureViewInFolder(const QString& viewType, QLatin1String nearViewType);

    /**
     * @brief Creates a named splitter folder relative to @p reference.
     *
     * @details A profile perspective uses this for a folder it wants to address by name
     * during the initial layout (the C/C++ Executables folder below Left, for example).
     * Restored perspectives recreate folders from saved state and do not populate the name
     * map, so callers must not assume the map survives a restart.
     */
    QcwTabFolder* createNamedFolder(const QLatin1String& name,
                                    QcwTabFolder* reference,
                                    qcw::DockArea area);

protected:
    virtual bool isRightLeftSameHeight() const
    {
        return false;
    }

private:
    QMap<QLatin1String, QcwTabFolder*> mNamedFolders;
};

QT_END_NAMESPACE
