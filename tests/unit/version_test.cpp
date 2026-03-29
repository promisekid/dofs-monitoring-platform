#include <string>

#include <gtest/gtest.h>

#include "version.h"

TEST(VersionTest, ReturnsSemanticVersionString) {
  EXPECT_EQ(std::string(dofs::common::version()), "0.2.0");
}
