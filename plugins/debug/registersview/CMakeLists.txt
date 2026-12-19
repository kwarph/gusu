set(TARGET gsregistersview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuRegistersModel.cpp
    SuRegistersModel.h
    SuRegistersView.cpp
    SuRegistersView.h
    SuRegistersViewCreator.cpp
    SuRegistersViewCreator.h
    gsregistersview.json
)
