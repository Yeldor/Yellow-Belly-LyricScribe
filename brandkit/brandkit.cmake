# The family's brand bar and one-click updater, for any plugin target.
#   brandkit_add(<target> PRODUCT "${BRAND} RoboPitch" REPO ${BRAND_SLUG}-RoboPitch KEY robopitch-win64)
# KEY names this exact build in the release's latest.json.

# The family name. This is the only place the build takes it from.
set(BRAND "Yellow Belly")
string(REPLACE " " "-" BRAND_SLUG "${BRAND}")

set(BRANDKIT_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(brandkit_add target)
    cmake_parse_arguments(B "" "PRODUCT;REPO;KEY" "" ${ARGN})
    if (NOT TARGET BrandkitArt)
        juce_add_binary_data(BrandkitArt HEADER_NAME BrandkitArt.h NAMESPACE BrandkitArt
                             SOURCES "${BRANDKIT_DIR}/farmer-bar.png")
        set_target_properties(BrandkitArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endif()
    target_sources(${target} PRIVATE "${BRANDKIT_DIR}/BrandBar.cpp" "${BRANDKIT_DIR}/BrandUpdater.cpp")
    target_include_directories(${target} PRIVATE "${BRANDKIT_DIR}")
    target_compile_definitions(${target} PRIVATE
        BRANDKIT_NAME="${BRAND}" BRANDKIT_PRODUCT="${B_PRODUCT}" BRANDKIT_REPO="${B_REPO}"
        BRANDKIT_KEY="${B_KEY}" BRANDKIT_VERSION="${PROJECT_VERSION}")
    target_link_libraries(${target} PRIVATE BrandkitArt juce::juce_cryptography)
endfunction()
