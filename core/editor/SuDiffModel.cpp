// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDiffModel.h"

QT_BEGIN_NAMESPACE

namespace
{
bool exceedsCaps(const QString& text)
{
    return text.toUtf8().size() > SuDiffModel::MaxBytesPerSide ||
           text.count(QLatin1Char { '\n' }) + 1 > SuDiffModel::MaxLinesPerSide;
}
} // namespace

SuDiffModel::SuDiffModel(QObject* parent) :
    QObject { parent }
{
}

SuDiffModel::~SuDiffModel() = default;

void SuDiffModel::setTexts(const QString& leftText, const QString& rightText)
{
    setTexts(leftText, rightText, {}, {});
}

void SuDiffModel::setTexts(const QString& leftText,
                           const QString& rightText,
                           const QString& leftLabel,
                           const QString& rightLabel)
{
    mLeftText = leftText;
    mRightText = rightText;
    mLeftLabel = leftLabel;
    mRightLabel = rightLabel;
    recompute();
}

void SuDiffModel::setOptions(const SuDiffOptions& options)
{
    mOptions = options;
    recompute();
}

void SuDiffModel::setSideLabels(const QString& leftLabel, const QString& rightLabel)
{
    if (mLeftLabel == leftLabel && mRightLabel == rightLabel)
    {
        return;
    }
    mLeftLabel = leftLabel;
    mRightLabel = rightLabel;
    emit changed();
}

QString SuDiffModel::leftText() const
{
    return mLeftText;
}

QString SuDiffModel::rightText() const
{
    return mRightText;
}

QString SuDiffModel::leftLabel() const
{
    return mLeftLabel;
}

QString SuDiffModel::rightLabel() const
{
    return mRightLabel;
}

SuDiffOptions SuDiffModel::options() const
{
    return mOptions;
}

const QList<SuDiffRow>& SuDiffModel::rows() const
{
    return mRows;
}

const QList<SuDiffHunk>& SuDiffModel::hunks() const
{
    return mHunks;
}

SuDiffStats SuDiffModel::stats() const
{
    return mStats;
}

bool SuDiffModel::isTooLarge() const
{
    return mTooLarge;
}

bool SuDiffModel::isCoarse() const
{
    return mCoarse;
}

QString SuDiffModel::errorText() const
{
    return mError;
}

void SuDiffModel::recompute()
{
    mRows.clear();
    mHunks.clear();
    mStats = {};
    mError.clear();
    mCoarse = false;
    mTooLarge = exceedsCaps(mLeftText) || exceedsCaps(mRightText);
    if (mTooLarge)
    {
        mError = tr("The inputs are too large to compare (limit: %1 MiB and %2 lines per side).")
                     .arg(MaxBytesPerSide / (1024 * 1024))
                     .arg(MaxLinesPerSide);
        emit changed();
        return;
    }

    const SuDiffResult result = SuDiffEngine::compute(mLeftText, mRightText, mOptions);
    mRows = result.rows;
    mHunks = result.hunks;
    mStats = result.stats;
    mCoarse = result.coarse;
    mError = result.error;
    emit changed();
}

QT_END_NAMESPACE
