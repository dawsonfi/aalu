add_executable(AaluFlatLayoutTest
  AaluFlatLayoutTest.cpp
)

target_include_directories(AaluFlatLayoutTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/EpdFont
)

target_link_libraries(AaluFlatLayoutTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(AaluFlatLayoutTest)
