cmake_minimum_required(VERSION 3.24)

# En Mac compila para Intel y Apple Silicon a la vez.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

project(TempoMapBPM VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.10
    GIT_SHALLOW ON)
FetchContent_Declare(signalsmith-stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG 1.4.0
    GIT_SHALLOW ON
    GIT_SUBMODULES "")
FetchContent_MakeAvailable(JUCE signalsmith-stretch)

# Formatos: VST3 en todos lados, AU solo en Mac (Logic), y una app independiente.
set(TEMPOMAP_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND TEMPOMAP_FORMATS AU)
endif()

# Fabricante: sin tilde a propósito (algunos sistemas no la aceptan en este campo).
# Los códigos no se cambian: identifican al plugin en los proyectos ya guardados.
juce_add_plugin(TempoMapBPM
    COMPANY_NAME "Juan Simon Arias"
    BUNDLE_ID com.juansimonarias.tempomapbpm
    PLUGIN_MANUFACTURER_CODE Mest
    PLUGIN_CODE Tmbp
    FORMATS ${TEMPOMAP_FORMATS}
    PRODUCT_NAME "TempoMap BPM"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Analyzer Tools
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(TempoMapBPM PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

target_compile_definitions(TempoMapBPM PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:TempoMapBPM,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:TempoMapBPM,JUCE_VERSION>")

# Los textos del código están en UTF-8 (tildes y ñ); MSVC lo necesita explícito.
if(MSVC)
    target_compile_options(TempoMapBPM PRIVATE /utf-8)
endif()

target_link_libraries(TempoMapBPM
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        signalsmith-stretch
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Pruebas de la parte de audio (sin JUCE).
option(TEMPOMAP_TESTS "Compilar las pruebas" ON)
if(TEMPOMAP_TESTS)
    add_executable(core_test tests/core_test.cpp)
    target_link_libraries(core_test PRIVATE signalsmith-stretch)
    if(NOT MSVC)
        target_compile_options(core_test PRIVATE -O2)
    endif()
    if(MSVC)
        target_compile_options(core_test PRIVATE /utf-8)
    endif()
endif()

# Prueba local del procesador completo (se activa con -DTEMPOMAP_PLUGIN_TEST=ON).
option(TEMPOMAP_PLUGIN_TEST "Prueba local del procesador" OFF)
if(TEMPOMAP_PLUGIN_TEST)
    add_executable(plugin_test tests/plugin_test.cpp)
    target_link_libraries(plugin_test PRIVATE TempoMapBPM juce::juce_audio_utils)
endif()
