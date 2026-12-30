# The tests run the real app, except for the parts that need a window or a GPU. FakePlatform.cpp replaces those.

set(THUNDERAUTO_TESTS_SRC ${THUNDERAUTO_SRC})
list(FILTER THUNDERAUTO_TESTS_SRC EXCLUDE REGEX "/src/(main\\.cpp|Platform/.*|Graphics/.*)$")

add_executable(ThunderAutoTests
  ${THUNDERAUTO_TESTS_SRC}
  "AppTests.cpp"
  "AutoModeProblemsTests.cpp"
  "FakePlatform.cpp"
  "ImGuiTestFixture.cpp"
  "PageTests.cpp"
  "PopupTests.cpp"
)

target_include_directories(ThunderAutoTests PRIVATE
  ${THUNDERAUTO_INC_DIR}
  "${CMAKE_BINARY_DIR}/res"
  ${iconfontcppheaders_SOURCE_DIR}
)

target_link_libraries(ThunderAutoTests ThunderLibCore imgui stb_image Catch2::Catch2WithMain)

target_compile_definitions(ThunderAutoTests PRIVATE ${THUNDERAUTO_DEF_LIST})

get_target_property(THUNDERAUTO_COMPILE_OPTIONS ${CMAKE_PROJECT_NAME} COMPILE_OPTIONS)
if(THUNDERAUTO_COMPILE_OPTIONS)
  target_compile_options(ThunderAutoTests PRIVATE ${THUNDERAUTO_COMPILE_OPTIONS})
endif()

add_test(NAME ThunderAutoTests COMMAND ThunderAutoTests)
