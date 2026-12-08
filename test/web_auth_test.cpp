#include <gtest/gtest.h>

#include "WebAuth.h"

// "warehouse:s3cret" in base64.
const char* const kGood = "Basic d2FyZWhvdXNlOnMzY3JldA==";

TEST(WebAuthTest, AcceptsTheRightUserAndPassword)
{
    EXPECT_TRUE(basicAuthAllows(kGood, "warehouse", "s3cret"));
}

TEST(WebAuthTest, SchemeNameIsCaseInsensitive)
{
    EXPECT_TRUE(basicAuthAllows("basic d2FyZWhvdXNlOnMzY3JldA==", "warehouse", "s3cret"));
}

TEST(WebAuthTest, RefusesAWrongPasswordOrUser)
{
    EXPECT_FALSE(basicAuthAllows(kGood, "warehouse", "s3cret!"));
    EXPECT_FALSE(basicAuthAllows(kGood, "warehouse", "s3cre"));
    EXPECT_FALSE(basicAuthAllows(kGood, "admin", "s3cret"));
}

TEST(WebAuthTest, RefusesMissingOrMalformedHeaders)
{
    EXPECT_FALSE(basicAuthAllows("", "warehouse", "s3cret"));
    EXPECT_FALSE(basicAuthAllows("Basic ", "warehouse", "s3cret"));
    EXPECT_FALSE(basicAuthAllows("Bearer d2FyZWhvdXNlOnMzY3JldA==", "warehouse", "s3cret"));
    EXPECT_FALSE(basicAuthAllows("Basic not*base64", "warehouse", "s3cret"));
}

TEST(WebAuthTest, AnEmptyPasswordNeverMatches)
{
    // "warehouse:" in base64.
    EXPECT_FALSE(basicAuthAllows("Basic d2FyZWhvdXNlOg==", "warehouse", ""));
}

TEST(WebAuthTest, DecodesBase64WithAndWithoutPadding)
{
    std::string out;
    ASSERT_TRUE(decodeBase64("aGk=", out));
    EXPECT_EQ(out, "hi");
    ASSERT_TRUE(decodeBase64("aGk", out));
    EXPECT_EQ(out, "hi");
    ASSERT_TRUE(decodeBase64("", out));
    EXPECT_EQ(out, "");
    EXPECT_FALSE(decodeBase64("a", out));
    EXPECT_FALSE(decodeBase64("aGk===", out));
}
