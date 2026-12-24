# Adds the Yellum brand bar and one-click updater to a plugin target.
#   yellum_brand(<target> PRODUCT "Yellum RoboPitch" REPO Yellum-RoboPitch KEY robopitch-win64)
# KEY names this exact build in the release's latest.json.
set(YELLUM_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(yellum_brand target)
    cmake_parse_arguments(Y "" "PRODUCT;REPO;KEY" "" ${ARGN})
    if (NOT TARGET YellumArt)
        juce_add_binary_data(YellumArt HEADER_NAME YellumArt.h NAMESPACE YellumArt
                             SOURCES "${YELLUM_DIR}/farmer-bar.png")
        set_target_properties(YellumArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endif()
    target_sources(${target} PRIVATE "${YELLUM_DIR}/YellumBar.cpp" "${YELLUM_DIR}/YellumUpdater.cpp")
    target_include_directories(${target} PRIVATE "${YELLUM_DIR}")
    target_compile_definitions(${target} PRIVATE
        YELLUM_PRODUCT="${Y_PRODUCT}" YELLUM_REPO="${Y_REPO}" YELLUM_KEY="${Y_KEY}" YELLUM_VERSION="${PROJECT_VERSION}")
    target_link_libraries(${target} PRIVATE YellumArt juce::juce_cryptography)
endfunction()
