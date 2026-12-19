set(TARGET gsvcsdiffview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuVcsDiffViewCreator.cpp
    SuVcsDiffViewCreator.h
    gsvcsdiffview.json
)
