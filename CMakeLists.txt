cmake_minimum_required(VERSION 3.15)
project(KillAffSet CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
    add_executable(rgboff
        rgboff.cpp
        smbus_backend.cpp
        device_descriptor.cpp
        windows_backend.cpp
    )

    target_compile_definitions(rgboff PRIVATE _WIN32)

elseif(UNIX AND NOT APPLE)
    add_executable(rgboff
        rgboff.cpp
        smbus_backend.cpp
        device_descriptor.cpp
        linux_backend.cpp
    )

    target_compile_definitions(rgboff PRIVATE __linux__)

endif()

if(WIN32 AND TARGET rgboff)
    if(EXISTS "${CMAKE_SOURCE_DIR}/WinRing0x64.dll" AND EXISTS "${CMAKE_SOURCE_DIR}/WinRing0x64.sys")
        add_custom_command(TARGET rgboff POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${CMAKE_SOURCE_DIR}/WinRing0x64.dll
                ${CMAKE_SOURCE_DIR}/WinRing0x64.sys
                $<TARGET_FILE_DIR:rgboff>
        )
    endif()
endif()

if(MSVC)
    target_compile_options(rgboff PRIVATE /W4)
    set_target_properties(rgboff PROPERTIES
        LINK_FLAGS "/MANIFESTUAC:level='requireAdministrator'"
    )
else()
    target_compile_options(rgboff PRIVATE -Wall -Wextra -pedantic)
    set_target_properties(rgboff PROPERTIES
        LINK_FLAGS "-static"
    )
endif()

install(TARGETS rgboff
    RUNTIME DESTINATION bin
)

if(WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/WinRing0x64.dll" AND EXISTS "${CMAKE_SOURCE_DIR}/WinRing0x64.sys")
    install(FILES
        ${CMAKE_SOURCE_DIR}/WinRing0x64.dll
        ${CMAKE_SOURCE_DIR}/WinRing0x64.sys
        DESTINATION bin
    )
endif()
