// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuOutlineModel.h"

#include <QString>

QT_BEGIN_NAMESPACE

class SuCmakeFileModel;

/**
 * @class SuCmakeOutlineModel
 * @brief The CMake Outline rows: `function`/`macro` definitions and the targets with their
 *        literal sources.
 *
 * @details The model parses the current document text with SuCmakeFileModel (the same model the
 * project synchronizer uses) and rebuilds the rows. Rows carry no filter keys, so the generic
 * proxy shows every kind.
 */
class SuCmakeOutlineModel : public SuOutlineModel
{
    Q_OBJECT
public:
    explicit SuCmakeOutlineModel(QObject* parent = nullptr);

    /// Rebuilds the rows from the parsed @p model.
    void rebuild(const SuCmakeFileModel& model);
};

QT_END_NAMESPACE
