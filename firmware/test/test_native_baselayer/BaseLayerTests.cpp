#include "unity.h"
#include <stdio.h>
#include <string.h>
#include "BaseLayerCore.h"

// Its own suite directory, like test_native_textscroll: PlatformIO links every
// .cpp of a suite into one binary and each suite defines its own main.

void setUp(void) {}
void tearDown(void) {}

void test_transition_names(void) {
  TEST_ASSERT_EQUAL_UINT8(TRANSITION_WIPE, transitionFromName("wipe"));
  TEST_ASSERT_EQUAL_UINT8(TRANSITION_DISSOLVE, transitionFromName("dissolve"));
  TEST_ASSERT_EQUAL_UINT8(TRANSITION_CUT, transitionFromName("cut"));
  // A typo, an empty string and a missing key are all the boring answer.
  TEST_ASSERT_EQUAL_UINT8(TRANSITION_CUT, transitionFromName("Wipe"));
  TEST_ASSERT_EQUAL_UINT8(TRANSITION_CUT, transitionFromName(""));
  TEST_ASSERT_EQUAL_UINT8(TRANSITION_CUT, transitionFromName(nullptr));
}

// The whole point of the LFSR: with pixel 0 shown by hand, 4095 steps show
// every other pixel exactly once. A pixel missed would be left showing the old
// face; one shown twice is only wasted work.
void test_dissolve_visits_every_pixel_once(void) {
  static uint8_t seen[BASE_PIXELS];
  memset(seen, 0, sizeof(seen));
  seen[0] = 1;
  uint16_t s = DISSOLVE_SEED;
  for (int i = 0; i < BASE_PIXELS - 1; i++) {
    TEST_ASSERT_TRUE(s > 0 && s < BASE_PIXELS);
    TEST_ASSERT_EQUAL_UINT8(0, seen[s]);
    seen[s] = 1;
    s = dissolveNext(s);
  }
  for (int i = 0; i < BASE_PIXELS; i++) TEST_ASSERT_EQUAL_UINT8(1, seen[i]);
  TEST_ASSERT_EQUAL_UINT16(DISSOLVE_SEED, s);   // and it is back where it began
}

// The steps divide the panel exactly, so the last handful finishes it.
void test_dissolve_steps_cover_the_panel(void) {
  TEST_ASSERT_EQUAL_INT(BASE_PIXELS, DISSOLVE_STEPS * DISSOLVE_PER_STEP);
}

// Scattered, not a sweep: the first handful lands in every quarter of the panel.
void test_dissolve_is_scattered(void) {
  int quarter[4] = {0, 0, 0, 0};
  uint16_t s = DISSOLVE_SEED;
  for (int i = 0; i < DISSOLVE_PER_STEP; i++) {
    const int x = s % BASE_W, y = s / BASE_W;
    quarter[(y >= BASE_H / 2 ? 2 : 0) + (x >= BASE_W / 2 ? 1 : 0)]++;
    s = dissolveNext(s);
  }
  for (int q = 0; q < 4; q++) TEST_ASSERT_TRUE(quarter[q] >= DISSOLVE_PER_STEP / 8);
}

void test_opaque_pixels_are_the_sprites(void) {
  const uint16_t src[4] = {1, 2, 3, 4};
  uint16_t base[BASE_W];
  for (int i = 0; i < BASE_W; i++) base[i] = 100 + i;
  uint16_t out[4];
  TEST_ASSERT_EQUAL_UINT8(4, compositeSpriteLine(src, nullptr, base, 10, 4, out));
  TEST_ASSERT_EQUAL_UINT16_ARRAY(src, out, 4);
}

// 1010....: the first and third pixels are the sprite, the others are whatever
// the face drew there.
void test_see_through_pixels_are_the_base_layer(void) {
  const uint16_t src[4] = {1, 2, 3, 4};
  const uint8_t mask[1] = {0xA0};
  uint16_t base[BASE_W];
  for (int i = 0; i < BASE_W; i++) base[i] = 100 + i;
  uint16_t out[4];
  compositeSpriteLine(src, mask, base, 10, 4, out);
  const uint16_t want[4] = {1, 111, 3, 113};
  TEST_ASSERT_EQUAL_UINT16_ARRAY(want, out, 4);
}

// The mask runs past one byte for anything wider than 8 pixels.
void test_mask_bits_past_the_first_byte(void) {
  uint16_t src[12], out[12], base[BASE_W];
  for (int i = 0; i < 12; i++) src[i] = 1;
  for (int i = 0; i < BASE_W; i++) base[i] = 7;
  const uint8_t mask[2] = {0x00, 0x30};   // only pixels 10 and 11 opaque
  compositeSpriteLine(src, mask, base, 0, 12, out);
  for (int i = 0; i < 10; i++) TEST_ASSERT_EQUAL_UINT16(7, out[i]);
  TEST_ASSERT_EQUAL_UINT16(1, out[10]);
  TEST_ASSERT_EQUAL_UINT16(1, out[11]);
}

// With no base layer (the 8 KB was not there) a sprite is the opaque box it
// always was, and a sprite hanging off the panel never reads past the row.
void test_no_base_layer_and_off_panel(void) {
  const uint16_t src[4] = {1, 2, 3, 4};
  const uint8_t mask[1] = {0x00};
  uint16_t out[4];
  compositeSpriteLine(src, mask, nullptr, 10, 4, out);
  TEST_ASSERT_EQUAL_UINT16_ARRAY(src, out, 4);
  uint16_t base[BASE_W];
  for (int i = 0; i < BASE_W; i++) base[i] = 100 + i;
  compositeSpriteLine(src, mask, base, 62, 4, out);
  const uint16_t want[4] = {162, 163, 3, 4};   // columns 64 and 65 do not exist
  TEST_ASSERT_EQUAL_UINT16_ARRAY(want, out, 4);
  compositeSpriteLine(src, mask, base, -2, 4, out);
  const uint16_t want2[4] = {1, 2, 100, 101};
  TEST_ASSERT_EQUAL_UINT16_ARRAY(want2, out, 4);
  TEST_ASSERT_EQUAL_UINT8(0, compositeSpriteLine(nullptr, mask, base, 0, 4, out));
}

void test_clip(void) {
  int16_t x = -3, y = 60, w = 10, h = 10;
  TEST_ASSERT_TRUE(clipToBase(x, y, w, h));
  TEST_ASSERT_EQUAL_INT16(0, x); TEST_ASSERT_EQUAL_INT16(60, y);
  TEST_ASSERT_EQUAL_INT16(7, w); TEST_ASSERT_EQUAL_INT16(4, h);
  x = 64; y = 0; w = 5; h = 5;
  TEST_ASSERT_FALSE(clipToBase(x, y, w, h));
  x = 0; y = 0; w = 0; h = 5;
  TEST_ASSERT_FALSE(clipToBase(x, y, w, h));
  x = -10; y = 0; w = 10; h = 5;
  TEST_ASSERT_FALSE(clipToBase(x, y, w, h));
  x = 0; y = 0; w = 200; h = 200;
  TEST_ASSERT_TRUE(clipToBase(x, y, w, h));
  TEST_ASSERT_EQUAL_INT16(64, w); TEST_ASSERT_EQUAL_INT16(64, h);
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_transition_names);
  RUN_TEST(test_dissolve_visits_every_pixel_once);
  RUN_TEST(test_dissolve_steps_cover_the_panel);
  RUN_TEST(test_dissolve_is_scattered);
  RUN_TEST(test_opaque_pixels_are_the_sprites);
  RUN_TEST(test_see_through_pixels_are_the_base_layer);
  RUN_TEST(test_mask_bits_past_the_first_byte);
  RUN_TEST(test_no_base_layer_and_off_panel);
  RUN_TEST(test_clip);
  return UNITY_END();
}
