// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

/**
 * @brief The environment a test-side `git` process must run with.
 *
 * @details The VCS provider already runs every command with `GIT_OPTIONAL_LOCKS=0`
 * (see `SuGitCommand::baseEnvironment()`), so its status refreshes never write
 * `.git/index.lock`. A test that polls `git status --porcelain` in a `waitUntil()` loop does not
 * inherit that rule, and a `git status` without it refreshes the index and takes the lock. When
 * that happens while the provider runs a mutation, git can fail halfway: `git stash push`, for
 * example, writes the stash commit and then fails to reset the worktree, leaving both a stash and
 * a dirty tree behind. The observable test failure is a stash entry that exists while the file it
 * should have removed is still there, followed by a failing `git stash pop`.
 *
 * Tests must therefore start every git process with this environment. `ctest` also exports the
 * variable (`tests/CMakeLists.txt`), which covers any helper that forgets.
 *
 * @return The current environment with `GIT_OPTIONAL_LOCKS=0` added.
 */
inline QProcessEnvironment gitTestEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));
    return environment;
}
