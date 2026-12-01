add_executable(SeriesGroupingTest
  SeriesGroupingTest.cpp
  ${REPO_ROOT}/src/activities/home/SeriesGrouping.cpp
)

target_include_directories(SeriesGroupingTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(SeriesGroupingTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SeriesGroupingTest)
