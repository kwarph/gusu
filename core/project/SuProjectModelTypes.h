// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuVcsTypes.h"

#include <Qt>

QT_BEGIN_NAMESPACE

/// The compact VCS state the project tree shows. It is the shared summary vocabulary from
/// SuVcsTypes; the historic name stays as an alias for the project layer.
using SuVcsStatus = SuVcsSummaryStatus;

struct SuProjectItemRoles
{
    static constexpr int VcsStatusRole { Qt::UserRole + 10 };
    static constexpr int VirtualNodeRole { Qt::UserRole + 11 };
    static constexpr int NodeTypeRole { Qt::UserRole + 12 };  // file/directory
    /// The VCS branch decoration of a project node, shown by the item delegate next to the
    /// name. It also carries the unpushed/pending commit counts (`↑n`/`↓n`) so they stay
    /// visible when the working tree is clean and the Changes view has no repository row. It is
    /// a separate role on purpose: the node's DisplayRole/edit name stays the plain project
    /// name, so sorting, filtering, rename and the saved expansion labels never depend on VCS.
    static constexpr int VcsBranchRole { Qt::UserRole + 13 };
};

QT_END_NAMESPACE
