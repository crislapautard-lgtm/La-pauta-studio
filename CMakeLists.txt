
cmake_minimum_required(VERSION 3.22)

# La Pauta Studio es una aplicación de escritorio exclusiva para Windows.
if(NOT WIN32)
    message(FATAL_ERROR "La Pauta Studio solo se puede configurar para Windows.")
endif()

# Runtime estático de MSVC.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(LaPautaStudio VERSION 0.1.0 LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# SDK ASIO opcional.
set(LAPAUTA_ASIO_SDK "" CACHE PATH "Carpeta del SDK de ASIO (opcional)")

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.8
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# ICONO
# ---------------------------------------------------------------------------

set(LAPAUTA_ICON "")
set(LAPAUTA_ICON_CANDIDATES "")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.ico")
    list(APPEND LAPAUTA_ICON_CANDIDATES
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.ico")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png")
    list(APPEND LAPAUTA_ICON_CANDIDATES
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png")
endif()

file(GLOB LAPAUTA_OTHER_ICONS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.ico"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.ico"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.png"
)

list(APPEND LAPAUTA_ICON_CANDIDATES ${LAPAUTA_OTHER_ICONS})
list(REMOVE_DUPLICATES LAPAUTA_ICON_CANDIDATES)

list(LENGTH LAPAUTA_ICON_CANDIDATES LAPAUTA_ICON_COUNT)

if(LAPAUTA_ICON_COUNT GREATER 0)
    list(GET LAPAUTA_ICON_CANDIDATES 0 LAPAUTA_ICON)
    message(STATUS "Icono de La Pauta Studio: ${LAPAUTA_ICON}")
else()
    message(WARNING "No se encontro icono PNG/ICO.")
endif()

set(LAPAUTA_JUCE_ICON_ARGS "")
set(LAPAUTA_ICON_RESOURCE "")

if(LAPAUTA_ICON)
    get_filename_component(
        LAPAUTA_ICON_EXT "${LAPAUTA_ICON}" LAST_EXT
    )
    string(TOLOWER "${LAPAUTA_ICON_EXT}" LAPAUTA_ICON_EXT)

    if(LAPAUTA_ICON_EXT STREQUAL ".png")
        set(LAPAUTA_JUCE_ICON_ARGS
            ICON_BIG "${LAPAUTA_ICON}"
            ICON_SMALL "${LAPAUTA_ICON}"
        )

    elseif(LAPAUTA_ICON_EXT STREQUAL ".ico")
        file(TO_CMAKE_PATH
            "${LAPAUTA_ICON}"
            LAPAUTA_ICON_RC_PATH
        )

        set(LAPAUTA_ICON_RESOURCE
            "${CMAKE_CURRENT_BINARY_DIR}/lapauta_icon.rc"
        )

        file(WRITE "${LAPAUTA_ICON_RESOURCE}"
            "1 ICON \"${LAPAUTA_ICON_RC_PATH}\"\n"
        )
    endif()
endif()

# ---------------------------------------------------------------------------
# APLICACIÓN
# ---------------------------------------------------------------------------

juce_add_gui_app(LaPautaStudio
    PRODUCT_NAME "La Pauta Studio"
    COMPANY_NAME "La Pauta"
    BUNDLE_ID "com.lapauta.lapautastudio"
    VERSION 0.1.0
    ${LAPAUTA_JUCE_ICON_ARGS}
)

juce_generate_juce_header(LaPautaStudio)

# ---------------------------------------------------------------------------
# ARCHIVOS FUENTE
# Solo se agregan archivos que realmente existen.
# ---------------------------------------------------------------------------

set(LAPAUTA_SOURCE_FILES
    Source/Main.cpp
    Source/Mp3Writer.cpp
    Source/Mp3Writer.h
    Source/JSFX.h
    Source/Engine.h
    Source/Midi.h
    Source/PianoRoll.h
    Source/PluginHost.h
    Source/UI.h
)

set(LAPAUTA_EXISTING_SOURCES "")

foreach(FILE_PATH IN LISTS LAPAUTA_SOURCE_FILES)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${FILE_PATH}")
        list(APPEND LAPAUTA_EXISTING_SOURCES "${FILE_PATH}")
    else()
        message(STATUS "Archivo no encontrado, se omite: ${FILE_PATH}")
    endif()
endforeach()

target_sources(LaPautaStudio PRIVATE
    ${LAPAUTA_EXISTING_SOURCES}
)

if(LAPAUTA_ICON_RESOURCE)
    target_sources(LaPautaStudio PRIVATE
        "${LAPAUTA_ICON_RESOURCE}"
    )
endif()

# ---------------------------------------------------------------------------
# CONFIGURACIÓN JUCE
# ---------------------------------------------------------------------------

target_compile_definitions(LaPautaStudio PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_APPLICATION_NAME_STRING="La Pauta Studio"
    JUCE_APPLICATION_VERSION_STRING="0.1.0"
)

# ---------------------------------------------------------------------------
# ASIO OPCIONAL
# ---------------------------------------------------------------------------

if(LAPAUTA_ASIO_SDK)

    if(NOT EXISTS "${LAPAUTA_ASIO_SDK}/common")
        message(FATAL_ERROR
            "LAPAUTA_ASIO_SDK no parece ser una ruta valida: ${LAPAUTA_ASIO_SDK}"
        )
    endif()

    target_compile_definitions(LaPautaStudio PRIVATE
        JUCE_ASIO=1
    )

    target_include_directories(LaPautaStudio PRIVATE
        "${LAPAUTA_ASIO_SDK}/common"
    )

else()

    target_compile_definitions(LaPautaStudio PRIVATE
        JUCE_ASIO=0
    )

endif()

# ---------------------------------------------------------------------------
# COMPILADOR
# ---------------------------------------------------------------------------

if(MSVC)
    target_compile_options(LaPautaStudio PRIVATE /utf-8)
endif()

# ---------------------------------------------------------------------------
# LIBRERÍAS
# ---------------------------------------------------------------------------

target_link_libraries(LaPautaStudio
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_gui_extra

        mfplat
        mfreadwrite
        mfuuid
        ole32

        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
