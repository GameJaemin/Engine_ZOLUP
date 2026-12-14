add_executable(HakkoFurViewer WIN32
        main.cpp
        WinAdapter.cpp
        GameService.cpp
        Fur.cpp
        )

target_include_directories(HakkoFurViewer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(HakkoFurViewer PRIVATE Hakko user32.lib gdi32.lib comdlg32.lib)

hakko_deploy(HakkoFurViewer)

add_custom_command(TARGET HakkoFurViewer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/res"
        "$<TARGET_FILE_DIR:HakkoFurViewer>/res"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/shader"
        "$<TARGET_FILE_DIR:HakkoFurViewer>/shader"
)

if(HAKKO_BUILD_TOOLS)
    add_dependencies(HakkoFurViewer HakkoIBLBake)

    add_custom_command(TARGET HakkoFurViewer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:HakkoIBLBake>"
            "$<TARGET_FILE_DIR:HakkoFurViewer>"
    )
endif()
