set(TARGET gsdiffview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuDiffFiles.h
    SuDiffViewCreator.cpp
    SuDiffViewCreator.h
    SuDiffServiceImpl.cpp
    SuDiffServiceImpl.h
    gsdiffview.json
)
