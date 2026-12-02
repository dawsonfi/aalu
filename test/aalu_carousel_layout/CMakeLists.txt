add_executable(AaluCarouselLayoutTest
  AaluCarouselLayoutTest.cpp
)

target_include_directories(AaluCarouselLayoutTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/EpdFont
)

target_link_libraries(AaluCarouselLayoutTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(AaluCarouselLayoutTest)
