#include <unity.h>

#include <cstring>
#include <string>

#include "pkce.h"

using namespace sp;

void setUp() {}
void tearDown() {}

static std::string hex(const uint8_t* d, size_t n) {
  static const char* k = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; ++i) {
    s += k[d[i] >> 4];
    s += k[d[i] & 15];
  }
  return s;
}

static bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

static void test_sha256_abc() {
  uint8_t out[32];
  sha256(reinterpret_cast<const uint8_t*>("abc"), 3, out);
  TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", hex(out, 32).c_str());
}

static void test_sha256_two_blocks() {
  // 56-byte message forces the padding into a second block.
  const char* msg = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  uint8_t out[32];
  sha256(reinterpret_cast<const uint8_t*>(msg), std::strlen(msg), out);
  TEST_ASSERT_EQUAL_STRING("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", hex(out, 32).c_str());
}

static void test_rfc7636_vector() {
  // RFC 7636 Appendix B.
  const uint8_t octets[32] = {116, 24,  223, 180, 151, 153, 224, 37, 79, 250, 96, 125, 216, 173, 187, 186,
                              22,  212, 37,  77,  105, 214, 191, 240, 91, 88,  5,  88,  83,  132, 141, 121};
  TEST_ASSERT_EQUAL_STRING("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk", makeCodeVerifier(octets).c_str());
  TEST_ASSERT_EQUAL_STRING("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM",
                           codeChallengeS256("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk").c_str());
}

static void test_verifier_length() {
  uint8_t zeros[32] = {};
  std::string v = makeCodeVerifier(zeros);
  TEST_ASSERT_EQUAL(43, v.size());
  for (char c : v) {
    bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    TEST_ASSERT_TRUE(ok);
  }
}

static void test_url_encode_roundtrip() {
  TEST_ASSERT_EQUAL_STRING("a%20b%2Fc%E5%91%A8", urlEncode("a b/c\xE5\x91\xA8").c_str());
  TEST_ASSERT_EQUAL_STRING("a b/c\xE5\x91\xA8", urlDecode("a%20b%2Fc%E5%91%A8").c_str());
  TEST_ASSERT_EQUAL_STRING("a b", urlDecode("a+b").c_str());
}

static void test_authorize_url() {
  std::string u = buildAuthorizeUrl("0123456789abcdef0123456789abcdef", "CHAL", "st8");
  TEST_ASSERT_TRUE(u.rfind("https://accounts.spotify.com/authorize?", 0) == 0);
  TEST_ASSERT_TRUE(contains(u, "client_id=0123456789abcdef0123456789abcdef"));
  TEST_ASSERT_TRUE(contains(u, "response_type=code"));
  TEST_ASSERT_TRUE(contains(u, "redirect_uri=http%3A%2F%2F127.0.0.1%3A8989%2Flogin"));
  TEST_ASSERT_TRUE(contains(u, "code_challenge_method=S256"));
  TEST_ASSERT_TRUE(contains(u, "code_challenge=CHAL"));
  TEST_ASSERT_TRUE(contains(u, "state=st8"));
  TEST_ASSERT_TRUE(contains(u, "scope=user-read-playback-state%20user-modify-playback-state"));
}

static void test_token_bodies() {
  TEST_ASSERT_EQUAL_STRING(
      "client_id=CID&grant_type=authorization_code&code=C0DE&redirect_uri=http%3A%2F%2F127.0.0.1%3A8989%2Flogin&code_"
      "verifier=VER",
      buildTokenExchangeBody("CID", "C0DE", "VER").c_str());
  TEST_ASSERT_EQUAL_STRING("client_id=CID&grant_type=refresh_token&refresh_token=R%2FT",
                           buildRefreshBody("CID", "R/T").c_str());
}

static void test_client_id() {
  TEST_ASSERT_TRUE(isValidClientId("0123456789abcdef0123456789ABCDEF"));
  TEST_ASSERT_FALSE(isValidClientId("0123456789abcdef0123456789abcde"));
  TEST_ASSERT_FALSE(isValidClientId("0123456789abcdef0123456789abcdeg"));
  TEST_ASSERT_FALSE(isValidClientId(" 0123456789abcdef0123456789abcdef"));
  TEST_ASSERT_FALSE(isValidClientId(""));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_sha256_abc);
  RUN_TEST(test_sha256_two_blocks);
  RUN_TEST(test_rfc7636_vector);
  RUN_TEST(test_verifier_length);
  RUN_TEST(test_url_encode_roundtrip);
  RUN_TEST(test_authorize_url);
  RUN_TEST(test_token_bodies);
  RUN_TEST(test_client_id);
  return UNITY_END();
}
