# The family's brand bar and one-click updater, for any plugin target.
#   brandkit_add(<target> PRODUCT "${BRAND} RoboPitch" REPO ${BRAND_SLUG}-RoboPitch KEY robopitch-win64)
# Add NOTICE to open the legal notice by itself the first time the plugin is opened on a computer.
# KEY names this exact build in the release's latest.json. On a Mac "-win64" becomes "-mac".

# The family name. This is the only place the build takes it from.
set(BRAND "Yellow Belly")
string(REPLACE " " "-" BRAND_SLUG "${BRAND}")

set(BRANDKIT_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(brandkit_add target)
    cmake_parse_arguments(B "NOTICE" "PRODUCT;REPO;KEY" "" ${ARGN})
    if (APPLE)
        string(REPLACE "-win64" "-mac" B_KEY "${B_KEY}")
        # mac-build.sh reads these to learn what this repo builds.
        if (TARGET ${target}_VST3)      # not the test programs
            file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/brandkit/${B_KEY}.txt" CONTENT "${target}|${B_PRODUCT}|${B_KEY}|${PROJECT_VERSION}|${BRAND_SLUG}\n")
        endif()
    endif()
    if (NOT TARGET BrandkitArt)
        juce_add_binary_data(BrandkitArt HEADER_NAME BrandkitArt.h NAMESPACE BrandkitArt
                             SOURCES "${BRANDKIT_DIR}/farmer-bar.png")
        set_target_properties(BrandkitArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endif()
    target_sources(${target} PRIVATE "${BRANDKIT_DIR}/BrandBar.cpp" "${BRANDKIT_DIR}/BrandNotice.cpp" "${BRANDKIT_DIR}/BrandUpdater.cpp")
    target_include_directories(${target} PRIVATE "${BRANDKIT_DIR}")
    target_compile_definitions(${target} PRIVATE
        BRANDKIT_NAME="${BRAND}" BRANDKIT_PRODUCT="${B_PRODUCT}" BRANDKIT_REPO="${B_REPO}"
        BRANDKIT_KEY="${B_KEY}" BRANDKIT_VERSION="${PROJECT_VERSION}" BRANDKIT_NOTICE=$<BOOL:${B_NOTICE}>)
    target_link_libraries(${target} PRIVATE BrandkitArt juce::juce_cryptography)
endfunction()
