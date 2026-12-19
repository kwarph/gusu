// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDiffEngine.h"
#include "SuGlobal.h"

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuDiffModel
 * @brief The two text snapshots of one comparison and the rows computed from them.
 *
 * @details The model owns copies of both texts, so the caller may change or destroy its files,
 * editors or documents immediately after setTexts(). It applies the input caps and calls
 * SuDiffEngine synchronously. The view borrows the model and never takes ownership.
 */
class GUSU_EXPORT SuDiffModel : public QObject
{
    Q_OBJECT
public:
    /// The largest input side the model will compare, in UTF-8 bytes.
    static constexpr qint64 MaxBytesPerSide = 8 * 1024 * 1024;
    /// The largest input side in lines.
    static constexpr int MaxLinesPerSide = 200000;

    explicit SuDiffModel(QObject* parent = nullptr);
    ~SuDiffModel() override;

    /// Replaces both sides (and clears the labels); the comparison is recomputed immediately.
    void setTexts(const QString& leftText, const QString& rightText);

    /// Replaces both sides and their display labels.
    void
    setTexts(const QString& leftText, const QString& rightText, const QString& leftLabel, const QString& rightLabel);

    /// Changes the comparison options and recomputes.
    void setOptions(const SuDiffOptions& options);

    /// Display-only labels (paths, revisions, file names); they do not affect the comparison.
    void setSideLabels(const QString& leftLabel, const QString& rightLabel);

    QString leftText() const;
    QString rightText() const;
    QString leftLabel() const;
    QString rightLabel() const;
    SuDiffOptions options() const;

    const QList<SuDiffRow>& rows() const;
    const QList<SuDiffHunk>& hunks() const;
    SuDiffStats stats() const;

    /// True when one side exceeded MaxBytesPerSide or MaxLinesPerSide; rows are then empty.
    bool isTooLarge() const;

    /// True when the engine had to fall back to a coarse pairing.
    bool isCoarse() const;

    /// A human-readable reason when the model could not compare the inputs.
    QString errorText() const;

signals:
    /// The rows, hunks or labels changed; the view must rebuild.
    void changed();

private:
    void recompute();

    QString mLeftText;
    QString mRightText;
    QString mLeftLabel;
    QString mRightLabel;
    SuDiffOptions mOptions;
    QList<SuDiffRow> mRows;
    QList<SuDiffHunk> mHunks;
    SuDiffStats mStats;
    QString mError;
    bool mTooLarge { false };
    bool mCoarse { false };
};

QT_END_NAMESPACE
