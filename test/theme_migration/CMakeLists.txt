add_executable(ThemeMigrationTest
  ThemeMigrationTest.cpp
)

target_link_libraries(ThemeMigrationTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ThemeMigrationTest)
