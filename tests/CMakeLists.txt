add_executable(updater_tests
  test_path_safety.cpp
  test_hash.cpp
  test_inventory.cpp
  test_manifest.cpp
  test_planner.cpp
  test_hdiff.cpp
  test_apply.cpp
  test_e2e.cpp
  test_sign.cpp
  test_download.cpp
  test_client.cpp
)
target_include_directories(updater_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/lib)
target_link_libraries(updater_tests PRIVATE updater::updater GTest::gtest_main)
target_compile_definitions(updater_tests PRIVATE UPDATER_PACK="$<TARGET_FILE:updater-pack>")

include(GoogleTest)
gtest_discover_tests(updater_tests)
