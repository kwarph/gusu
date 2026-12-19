// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppToolchainProvider.h"

#include "PluginInfo.h"
#include "SuCompilerPreferencesPage.h"

#include <QcwPreferencesManager.h>

QT_BEGIN_NAMESPACE

QCW_PLUGIN_IMPLEMENT(SuCppToolchainProvider, "gusu.SuCppToolchainProvider")

SuToolchainDescriptor SuCppToolchainProvider::descriptor() const
{
    SuToolchainDescriptor descriptor;
    descriptor.id = QStringLiteral("cpp");
    descriptor.displayName = tr("C/C++");
    descriptor.languageId = QStringLiteral("cpp");

    SuBuildToolSpec cCompiler;
    cCompiler.id = QStringLiteral("cc");
    cCompiler.label = tr("C compiler:");
    cCompiler.executableNames = { QStringLiteral("cc"), QStringLiteral("gcc"), QStringLiteral("clang") };
    cCompiler.environmentVariable = QStringLiteral("CC");
    cCompiler.required = false;

    SuBuildToolSpec cppCompiler;
    cppCompiler.id = QStringLiteral("c++");
    cppCompiler.label = tr("C++ compiler:");
    cppCompiler.executableNames = { QStringLiteral("c++"), QStringLiteral("g++"), QStringLiteral("clang++") };
    cppCompiler.environmentVariable = QStringLiteral("CXX");
    cppCompiler.required = false;

    SuBuildSettingField toolchainFile;
    toolchainFile.key = QStringLiteral("toolchainFile");
    toolchainFile.label = tr("CMake toolchain file:");
    toolchainFile.toolTip = tr("Passed as -DCMAKE_TOOLCHAIN_FILE when the build system supports it.");
    toolchainFile.kind = SuBuildSettingKind::File;

    SuBuildSettingField sysroot;
    sysroot.key = QStringLiteral("sysroot");
    sysroot.label = tr("Sysroot:");
    sysroot.toolTip = tr("Optional compiler sysroot for cross-compilation.");
    sysroot.kind = SuBuildSettingKind::Text;

    SuBuildSettingField target;
    target.key = QStringLiteral("target");
    target.label = tr("Target triple:");
    target.toolTip = tr("Optional target triple for cross-compilation.");
    target.kind = SuBuildSettingKind::Text;

    SuCompilerKind gcc;
    gcc.id = QStringLiteral("gcc");
    gcc.displayName = QStringLiteral("GCC");
    gcc.cCompilerNames = { QStringLiteral("gcc"), QStringLiteral("cc") };
    gcc.cxxCompilerNames = { QStringLiteral("g++"), QStringLiteral("c++") };

    SuCompilerKind clang;
    clang.id = QStringLiteral("clang");
    clang.displayName = QStringLiteral("Clang");
    clang.cCompilerNames = { QStringLiteral("clang") };
    clang.cxxCompilerNames = { QStringLiteral("clang++") };

    SuCompilerKind mingw;
    mingw.id = QStringLiteral("mingw");
    mingw.displayName = QStringLiteral("MinGW");
    mingw.cCompilerNames = { QStringLiteral("mingw32-gcc"), QStringLiteral("x86_64-w64-mingw32-gcc") };
    mingw.cxxCompilerNames = { QStringLiteral("mingw32-g++"), QStringLiteral("x86_64-w64-mingw32-g++") };

    SuCompilerKind msvc;
    msvc.id = QStringLiteral("msvc");
    msvc.displayName = QStringLiteral("MSVC");
    msvc.cCompilerNames = { QStringLiteral("cl") };
    msvc.cxxCompilerNames = { QStringLiteral("cl") };
    msvc.versionArgument = QStringLiteral("/Bv");
    msvc.targetArgument = QStringLiteral("/Bv");

    descriptor.tools = { cCompiler, cppCompiler };
    descriptor.options = { toolchainFile, sysroot, target };
    descriptor.compilerKinds = { gcc, clang, mingw, msvc };
    return descriptor;
}

void SuCppToolchainProvider::doRegisterContributions()
{
    const SuToolchainDescriptor toolchainDescriptor = descriptor();
    const QString group = QStringLiteral("cpp/build/toolchains");
    if (!preferencesManager->getPage(group))
    {
        auto* page = new SuCompilerPreferencesPage { toolchainDescriptor, group };
        if (!preferencesManager->registerPage(page))
        {
            delete page;
        }
    }

}

QT_END_NAMESPACE
