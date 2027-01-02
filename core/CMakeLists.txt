set(TARGET gusucore)

configure_file(common/SuVersion.h.in ${CMAKE_CURRENT_BINARY_DIR}/SuVersion.h @ONLY)

add_library(${TARGET} SHARED)

set_target_properties(${TARGET} PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON # -fPIC
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    EXPORT_NAME core
)
if(APPLE)
    set_target_properties(${TARGET} PROPERTIES INSTALL_RPATH "@loader_path")
endif()

target_sources(${TARGET}
    PRIVATE
        build/SuBuildArtifactScanner.cpp
        build/SuBuildGate.cpp
        build/SuBuildOutputParser.cpp
        build/SuBuildProblems.cpp
        build/SuBuildService.cpp
        build/SuBuildSettings.cpp
        build/SuBuildSettingsPage.cpp
        build/SuBuildSteps.cpp
        build/SuBuildStepsPage.cpp
        build/SuCompilerEntry.cpp
        build/SuCompilerScanner.cpp
        build/SuCompilerStore.cpp
        build/SuInterpreterEntry.cpp
        build/SuInterpreterStore.cpp
        build/SuToolDiscovery.cpp

        common/SuBoolUtils.cpp
        common/SuConsole.cpp
        common/SuIcons.cpp
        common/SuItemViewDefaults.cpp
        common/SuOutlineFilterItem.cpp
        common/SuOutlineModel.cpp
        common/SuOutlineProxyModel.cpp
        common/SuPathGlob.cpp
        common/SuProblemManager.cpp
        common/SuProcessRegistry.cpp
        common/SuProcessRunner.cpp
        common/SuPreferencesPage.cpp
        common/SuProcessStatusWidget.cpp
        common/SuSearchResultsService.cpp
        common/SuServices.cpp
        common/SuSplitToolButton.cpp
        common/SuTableView.cpp
        common/SuTextTemplate.cpp
        common/SuToolBar.cpp
        common/SuTreeView.cpp
        common/SuVersion.cpp

        editor/SuCompletionPopup.cpp
        editor/SuDiffEngine.cpp
        editor/SuDiffModel.cpp
        editor/SuDiffView.cpp
        editor/SuDocument.cpp
        editor/SuDocumentSyntax.cpp
        editor/SuEditor.cpp
        editor/SuEditorProblems.cpp
        editor/SuEditorService.cpp
        editor/SuEditorSettings.cpp
        editor/SuEditorTheme.cpp
        editor/SuEditorThemeManager.cpp
        editor/SuFileTypeRegistry.cpp
        editor/SuFindBar.cpp
        editor/SuFindController.cpp
        editor/SuFoldingController.cpp
        editor/SuHighlighter.cpp
        editor/SuImageViewer.cpp
        editor/SuNavigationHistory.cpp
        editor/SuOverviewRuler.cpp
        editor/SuPlainTextViewer.cpp
        editor/SuSearchResultApplier.cpp
        editor/SuLspOutlineModel.cpp
        editor/SuSyntaxSelection.cpp
        editor/SuSyntaxTree.cpp
        editor/SuTextEditor.cpp
        editor/SuTextEncoding.cpp
        editor/SuVimMode.cpp
        editor/SuTextViewer.cpp
        editor/SuTreeSitterHighlighter.cpp
        editor/SuTreeSitterLanguage.cpp
        editor/SuViewportHighlighter.cpp

        lsp/SuLspClient.cpp
        lsp/SuLspConversions.cpp
        lsp/SuLspEditorSupport.cpp
        lsp/SuLspFrameParser.cpp
        lsp/SuLspProblems.cpp
        lsp/SuLspSessionService.cpp
        lsp/SuReferenceFilter.cpp

        project/SuProject.cpp
        project/SuProjectCreatingDialog.cpp
        project/SuProjectCreatingPanel.cpp
        project/SuProjectCreator.cpp
        project/SuProjectBuildFileSync.cpp
        project/SuProjectFileOperations.cpp
        project/SuProjectIncludeSync.cpp
        project/SuProjectFilterDialog.cpp
        project/SuProjectFilters.cpp
        project/SuProjectItem.cpp
        project/SuProjectItemDelegate.cpp
        project/SuProjectManager.cpp
        project/SuProjectModel.cpp
        project/SuProjectPreferences.cpp
        project/SuProjectPreferencesPage.cpp
        project/SuProjectSettingsDialog.cpp
        project/SuProjectProxyModel.cpp
        project/SuProjectView.cpp
        project/SuWorkspace.cpp
        project/SuWorkspaceLock.cpp
        project/SuWorkspacePaths.cpp
        project/SuWorkspaceSettings.cpp

        resources/codicons.qrc
        resources/gusu.qrc

        run/SuBreakpointManager.cpp
        run/SuDapClient.cpp
        run/SuDebuggerEntry.cpp
        run/SuDebuggerPreferencesPage.cpp
        run/SuDebuggerProjectPreferencesPage.cpp
        run/SuDebuggerScanner.cpp
        run/SuDebuggerStore.cpp
        run/SuDebugLaunchDialog.cpp
        run/SuDebugService.cpp
        run/SuDebugSession.cpp
        run/SuLaunchConfiguration.cpp
        run/SuRunService.cpp

        vcs/SuVcsBranchDialog.cpp
        vcs/SuVcsChangesModel.cpp
        vcs/SuVcsCommandController.cpp
        vcs/SuVcsCommitDialog.cpp
        vcs/SuVcsDiffOpener.cpp
        vcs/SuVcsDiffView.cpp
        vcs/SuVcsHistoryOpener.cpp
        vcs/SuVcsRepositoryController.cpp
        vcs/SuVcsStashDialog.cpp
        vcs/SuVcsTagDialog.cpp

        workbench/SuPerspective.cpp
        workbench/SuAboutDialog.cpp
        workbench/SuAppIcon.cpp
        workbench/SuHelp.cpp
        workbench/SuProductInfo.cpp
        workbench/SuWindow.cpp
        workbench/SuWorkbench.cpp
        workbench/SuGlobalPreferencesPage.cpp
        workbench/SuPreferenceCategories.cpp
        workbench/SuPreferencesOverviewPage.cpp
        workbench/SuWelcomePage.cpp

        ${CMAKE_CURRENT_BINARY_DIR}/SuVersion.h
)

target_sources(${TARGET}
    PUBLIC
    FILE_SET headers_build TYPE HEADERS
        BASE_DIRS build
        FILES
            build/SuBuildActionIds.h
            build/SuBuildArtifactScanner.h
            build/SuBuildGate.h
            build/SuBuildOutputParser.h
            build/SuBuildDiagnosticParser.h
            build/SuBuildProblems.h
            build/SuBuildDescriptors.h
            build/SuBuildService.h
            build/SuBuildSettingField.h
            build/SuBuildSettings.h
            build/SuBuildSettingsPage.h
            build/SuBuildSteps.h
            build/SuBuildStepsPage.h
            build/SuCompilerEntry.h
            build/SuCompilerScanner.h
            build/SuCompilerStore.h
            build/SuInterpreterEntry.h
            build/SuInterpreterStore.h
            build/SuToolDiscovery.h
            build/SuBuildSystem.h
            build/SuToolchainProvider.h
            build/SuBuildTypes.h

    FILE_SET headers_common TYPE HEADERS
        BASE_DIRS common
        FILES
            common/SuBoolUtils.h
            common/SuConsole.h
            common/SuGlobal.h
            common/SuIcons.h
            common/SuItemViewDefaults.h
            common/SuOutlineEntry.h
            common/SuOutlineFilterItem.h
            common/SuOutlineModel.h
            common/SuOutlineProxyModel.h
            common/SuPathGlob.h
            common/SuProblemManager.h
            common/SuProblemVisuals.h
            common/SuPreferencesPage.h
            common/SuProcessRegistry.h
            common/SuProcessRunner.h
            common/SuProcessStatusWidget.h
            common/SuSearchResultsService.h
            common/SuSearchTypes.h
            common/SuService.h
            common/SuServices.h
            common/SuSplitToolButton.h
            common/SuTableView.h
            common/SuTextSearch.h
            common/SuTextTemplate.h
            common/SuToolBar.h
            common/SuTreeView.h

    FILE_SET headers_contracts TYPE HEADERS
        BASE_DIRS contracts
        FILES
            contracts/SuDiffService.h
            contracts/SuEditorActionIds.h
            contracts/SuEditorTopics.h
            contracts/SuFindInFilesService.h
            contracts/SuIconNames.h
            contracts/SuNamedFolders.h
            contracts/SuNavigateActionIds.h
            contracts/SuPathChangeSink.h
            contracts/SuProblems.h
            contracts/SuProcessViewTypes.h
            contracts/SuSelectionKeys.h
            contracts/SuTextTypes.h
            contracts/SuColorScheme.h
            contracts/SuVcsStatusColors.h
            contracts/SuVcsTypes.h
            contracts/SuVcsViewTypes.h
            contracts/SuWindowActionIds.h

    FILE_SET headers_editor TYPE HEADERS
        BASE_DIRS editor
        FILES
            editor/SuCompletionPopup.h
            editor/SuDiffEngine.h
            editor/SuDiffModel.h
            editor/SuDiffView.h
            editor/SuDocument.h
            editor/SuDocumentSyntax.h
            editor/SuLspOutlineModel.h
            editor/SuEditor.h
            editor/SuEditorProblems.h
            editor/SuEditorService.h
            editor/SuEditorSettings.h
            editor/SuFileHeader.h
            editor/SuEditorTheme.h
            editor/SuEditorThemeManager.h
            editor/SuFileTypeRegistry.h
            editor/SuFindBar.h
            editor/SuFindController.h
            editor/SuFoldingController.h
            editor/SuHighlighter.h
            editor/SuImageViewer.h
            editor/SuNavigationHistory.h
            editor/SuOverviewRuler.h
            editor/SuPlainTextViewer.h
            editor/SuSearchResultApplier.h
            editor/SuSyntaxSelection.h
            editor/SuSyntaxTree.h
            editor/SuTextEditor.h
            editor/SuTextEncoding.h
            editor/SuVimMode.h
            editor/SuTextHighlight.h
            editor/SuViewportHighlighter.h
            editor/SuTextViewer.h
            editor/SuTreeSitterHighlighter.h
            editor/SuTreeSitterLanguage.h

    FILE_SET headers_lsp TYPE HEADERS
        BASE_DIRS lsp
        FILES
            lsp/SuLanguageService.h
            lsp/SuLanguageTypes.h
            lsp/SuLspClient.h
            lsp/SuLspConversions.h
            lsp/SuLspEditorSupport.h
            lsp/SuReferenceFilter.h
            lsp/SuLspFrameParser.h
            lsp/SuLspProblems.h
            lsp/SuLspSessionService.h
            lsp/SuLspTypes.h

    FILE_SET headers_project TYPE HEADERS
        BASE_DIRS project
        FILES
            project/SuProjectCreatingDialog.h
            project/SuProjectCreatingPanel.h
            project/SuProjectCreator.h
            project/SuProjectBuildFileSync.h
            project/SuProjectFileOperations.h
            project/SuProjectIncludeSync.h
            project/SuProjectResourceSink.h
            project/SuProjectFilterDialog.h
            project/SuProjectFilters.h
            project/SuProject.h
            project/SuProjectItemDelegate.h
            project/SuProjectItem.h
            project/SuProjectManager.h
            project/SuProjectModel.h
            project/SuProjectModelTypes.h
            project/SuProjectPreferences.h
            project/SuProjectPreferencesPage.h
            project/SuProjectSettingsDialog.h
            project/SuProjectProxyModel.h
            project/SuProjectView.h
            project/SuWorkspace.h
            project/SuWorkspaceLock.h
            project/SuWorkspacePaths.h
            project/SuWorkspaceSettings.h

    FILE_SET headers_run TYPE HEADERS
        BASE_DIRS run
        FILES
            run/SuBreakpointManager.h
            run/SuDapClient.h
            run/SuDebuggerEntry.h
            run/SuDebuggerPreferencesPage.h
            run/SuDebuggerProjectPreferencesPage.h
            run/SuDebuggerScanner.h
            run/SuDebuggerStore.h
            run/SuDebugLaunchDialog.h
            run/SuDebugService.h
            run/SuDebugSession.h
            run/SuDebugTypes.h
            run/SuRunActionIds.h
            run/SuLaunchConfiguration.h
            run/SuRunService.h
            run/SuRunTypes.h

    FILE_SET headers_vcs TYPE HEADERS
        BASE_DIRS vcs
        FILES
            vcs/SuVcsActionIds.h
            vcs/SuVcsBranchDialog.h
            vcs/SuVcsChangesModel.h
            vcs/SuVcsChangesTarget.h
            vcs/SuVcsCommandController.h
            vcs/SuVcsCommitDialog.h
            vcs/SuVcsDiffOpener.h
            vcs/SuVcsDiffView.h
            vcs/SuVcsHistoryOpener.h
            vcs/SuVcsHistoryTarget.h
            vcs/SuVcsRepositoryController.h
            vcs/SuVcsService.h
            vcs/SuVcsStashDialog.h
            vcs/SuVcsTagDialog.h

    FILE_SET headers_workbench TYPE HEADERS
        BASE_DIRS workbench
        FILES
            workbench/SuPerspective.h
            workbench/SuAboutDialog.h
            workbench/SuAppIcon.h
            workbench/SuHelp.h
            workbench/SuProductInfo.h
            workbench/SuWindowCreator.h
            workbench/SuWindow.h
            workbench/SuWelcomePage.h
            workbench/SuWorkbench.h
            workbench/SuGlobalPreferencesPage.h
            workbench/SuPreferenceCategories.h
            workbench/SuPreferencesOverviewPage.h
)

target_link_libraries(${TARGET} PUBLIC
    Qt6::Widgets
    QCW::qcw
    QCWDOCK::qcwdocking
)

target_link_libraries(${TARGET} PRIVATE
    Qt6::Svg
    Qt6::Concurrent
    Qt6::Core5Compat
    treesitterruntime
)

target_include_directories(${TARGET} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/gusu>
)

target_compile_definitions(${TARGET} PRIVATE GUSU_LIBRARY QT_DEPRECATED_WARNINGS)

install(TARGETS ${TARGET}
    EXPORT gusuTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${GUSU_LIBRARY_RUNTIME_INSTALL_DIR}
    FILE_SET headers_build DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
    FILE_SET headers_common DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
    FILE_SET headers_contracts DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
    FILE_SET headers_editor DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
    FILE_SET headers_lsp DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
    FILE_SET headers_project DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
    FILE_SET headers_run DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
    FILE_SET headers_vcs DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
    FILE_SET headers_workbench DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/SuVersion.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gusu
)
