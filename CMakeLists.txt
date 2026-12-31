cmake_minimum_required(VERSION 3.26)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(EstrattoreStrumentale VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE 9.0.6: si puo' indicare una copia gia' presente, altrimenti viene scaricata
set(ES_JUCE_DIR "" CACHE PATH "Cartella di JUCE (vuota = scaricala)")
option(ES_DEV "Build di sviluppo senza LTO (link piu' veloce)" OFF)
option(ES_TESTS "Compila un programma di prova per ogni Test/*.cpp" OFF)

if (ES_JUCE_DIR)
    add_subdirectory("${ES_JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.6 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")

# ONNX Runtime DirectML 1.24.4 e DirectML 1.15.4 (pacchetti NuGet ufficiali Microsoft)
set(ES_ORT "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/onnxruntime")
add_library(onnxruntime SHARED IMPORTED)
set_target_properties(onnxruntime PROPERTIES
    IMPORTED_LOCATION "${ES_ORT}/bin/onnxruntime.dll"
    IMPORTED_IMPLIB "${ES_ORT}/lib/onnxruntime.lib"
    INTERFACE_INCLUDE_DIRECTORIES "${ES_ORT}/include;${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/directml/include")

juce_add_binary_data(EstrattoreData SOURCES Resources/logo.png)

# Tutti i .cpp in queste cartelle entrano da soli: basta aggiungerli
file(GLOB_RECURSE ES_CORE_SOURCES CONFIGURE_DEPENDS
    Source/Core/*.cpp Source/Core/*.h
    Source/Engine/*.cpp Source/Engine/*.h
    Source/Jobs/*.cpp Source/Jobs/*.h)
file(GLOB_RECURSE ES_UI_SOURCES CONFIGURE_DEPENDS Source/UI/*.cpp Source/UI/*.h)

function(es_configure target)
    juce_generate_juce_header(${target})
    target_compile_definitions(${target} PRIVATE
        JUCE_WASAPI=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_MP3AUDIOFORMAT=1)
    target_link_libraries(${target} PRIVATE
        EstrattoreData
        onnxruntime
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    if (MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
        # FFT e sangue dell'interfaccia in Blood gia' compilati: sorgente e ricostruisci.ps1 in ThirdParty/blood
        target_link_libraries(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/blood/suono.lib" synchronization)
        target_link_options(${target} PRIVATE /NOIMPLIB /NOEXP)   # la .lib esporta suono_otto: niente file in piu' accanto all'exe
    endif()
    if (NOT ES_DEV)
        target_link_libraries(${target} PRIVATE juce::juce_recommended_lto_flags)
    endif()
    # models/ e tools/ (ffmpeg.exe) non stanno nel repository: si copiano dallo zip pubblicato
    # Bersaglio separato e non POST_BUILD: un modello aggiunto dopo viene copiato anche senza ricompilare
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/models" "${CMAKE_CURRENT_SOURCE_DIR}/tools")
    set(out "$<TARGET_FILE_DIR:${target}>")
    add_custom_target(${target}_files ALL
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${out}/models" "${out}/tools"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different "${CMAKE_CURRENT_SOURCE_DIR}/models" "${out}/models"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different "${CMAKE_CURRENT_SOURCE_DIR}/tools" "${out}/tools"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${ES_ORT}/bin/onnxruntime.dll"
            "${ES_ORT}/bin/onnxruntime_providers_shared.dll"
            "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/directml/bin/DirectML.dll"
            "${out}"
        COMMENT "Copio modelli, strumenti e librerie accanto a ${target}"
        VERBATIM)
endfunction()

juce_add_gui_app(EstrattoreStrumentale
    PRODUCT_NAME "ESTRATTORE STRUMENTALE"
    COMPANY_NAME "BACKQUALIZER"
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)
target_sources(EstrattoreStrumentale PRIVATE Source/Main.cpp ${ES_CORE_SOURCES} ${ES_UI_SOURCES})
target_compile_definitions(EstrattoreStrumentale PRIVATE D3D11CreateDevice=schedaCrea)   # Source/UI/Scheda.cpp
target_include_directories(EstrattoreStrumentale PRIVATE Source/UI/Scheda)
es_configure(EstrattoreStrumentale)

# cmake --build build --config Release --target dist -> cartella pronta da copiare
set(ES_DIST "${CMAKE_CURRENT_SOURCE_DIR}/dist/ESTRATTORE STRUMENTALE")
add_custom_target(dist
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${ES_DIST}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different "$<TARGET_FILE_DIR:EstrattoreStrumentale>" "${ES_DIST}"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different "${CMAKE_CURRENT_SOURCE_DIR}/licenze" "${ES_DIST}/licenze"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/LEGGIMI.md" "${ES_DIST}"
    COMMENT "Preparo ${ES_DIST}"
    VERBATIM)
add_dependencies(dist EstrattoreStrumentale_files)

if (ES_TESTS)
    # Test/Nome.cpp -> programma da riga di comando "Nome" con Core, Engine e Jobs dentro (senza UI)
    file(GLOB ES_TEST_SOURCES CONFIGURE_DEPENDS Test/*.cpp)
    foreach(test_source IN LISTS ES_TEST_SOURCES)
        get_filename_component(test_name "${test_source}" NAME_WE)
        juce_add_console_app(${test_name} PRODUCT_NAME "${test_name}")
        target_sources(${test_name} PRIVATE "${test_source}" ${ES_CORE_SOURCES})
        es_configure(${test_name})
    endforeach()
endif()
