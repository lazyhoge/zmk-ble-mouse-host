// SPDX-License-Identifier: MIT
/* Host-side tests for key_diff.c using ZMK's real report descriptors. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zmk_ble_mouse_host/key_diff.h>
#include "zmk_desc.h"
#include "ist_pro_desc.h"

static int failures = 0;

#define CHECK(cond, msg)                                                      \
	do {                                                                  \
		if (!(cond)) {                                                \
			printf("  FAIL: %s\n", msg);                          \
			failures++;                                           \
		}                                                             \
	} while (0)

/* Records events as "+7:E0 " / "-C:CD " (press/release, page, usage in hex). */
static char log_buf[256];

static void rec(void *ctx, unsigned short page, unsigned short usage, unsigned char pressed)
{
	(void)ctx;
	sprintf(log_buf + strlen(log_buf), "%c%X:%X ", pressed ? '+' : '-', page, usage);
}

#define EXPECT(str, msg)                                                       \
	do {                                                                   \
		if (strcmp(log_buf, str) != 0)                                 \
			printf("  FAIL: %s: got \"%s\" want \"%s\"\n", msg, log_buf, str), failures++; \
		log_buf[0] = 0;                                                \
	} while (0)

static void test_6kro(void)
{
	KeyLayout kb;
	ConsumerLayout cc;
	HeldSet h = {{0}, 0};
	/* id, mods, reserved, 6 keys */
	unsigned char shift[]   = {1, 0x02, 0, 0, 0, 0, 0, 0, 0};
	unsigned char shift_a[] = {1, 0x02, 0, 0x04, 0, 0, 0, 0, 0};
	unsigned char a_only[]  = {1, 0x00, 0, 0x04, 0, 0, 0, 0, 0};
	unsigned char a_b[]     = {1, 0x00, 0, 0x04, 0x05, 0, 0, 0, 0};
	unsigned char b_only[]  = {1, 0x00, 0, 0x05, 0, 0, 0, 0, 0};
	unsigned char rollover[] = {1, 0x00, 0, 1, 1, 1, 1, 1, 1};
	unsigned char none[]    = {1, 0, 0, 0, 0, 0, 0, 0, 0};
	unsigned char other_id[] = {2, 0x02, 0, 0x04, 0, 0, 0, 0, 0};

	printf("test_6kro\n");
	log_buf[0] = 0;
	hid_parse_keys(zmk_desc_default, sizeof(zmk_desc_default), &kb, &cc);

	kd_keyboard(&h, &kb, shift, sizeof(shift), rec, 0);
	EXPECT("+7:E1 ", "left shift press (modifier usage 0xE1)");
	kd_keyboard(&h, &kb, shift, sizeof(shift), rec, 0);
	EXPECT("", "unchanged report -> no events");
	kd_keyboard(&h, &kb, shift_a, sizeof(shift_a), rec, 0);
	EXPECT("+7:4 ", "A pressed while shift held");
	kd_keyboard(&h, &kb, a_only, sizeof(a_only), rec, 0);
	EXPECT("-7:E1 ", "shift released, A stays");
	kd_keyboard(&h, &kb, a_b, sizeof(a_b), rec, 0);
	EXPECT("+7:5 ", "B pressed (roll-over)");
	kd_keyboard(&h, &kb, b_only, sizeof(b_only), rec, 0);
	EXPECT("-7:4 ", "A released, B stays");
	kd_keyboard(&h, &kb, rollover, sizeof(rollover), rec, 0);
	EXPECT("", "ErrorRollOver report ignored");
	kd_keyboard(&h, &kb, other_id, sizeof(other_id), rec, 0);
	EXPECT("", "wrong report id ignored");
	kd_keyboard(&h, &kb, none, sizeof(none), rec, 0);
	EXPECT("-7:5 ", "B released");

	/* release-all on disconnect: keys before modifiers, then set is empty */
	kd_keyboard(&h, &kb, shift_a, sizeof(shift_a), rec, 0);
	log_buf[0] = 0;
	kd_release_all(&h, KD_PAGE_KEYBOARD, rec, 0);
	EXPECT("-7:4 -7:E1 ", "release-all releases key then modifier");
	kd_release_all(&h, KD_PAGE_KEYBOARD, rec, 0);
	EXPECT("", "release-all on empty set");
	kd_keyboard(&h, &kb, shift_a, sizeof(shift_a), rec, 0);
	EXPECT("+7:E1 +7:4 ", "after release-all, a held key presses again (modifier first)");
}

static void test_consumer_6kro_build(void)
{
	KeyLayout kb;
	ConsumerLayout cc;
	HeldSet h = {{0}, 0};
	unsigned char vol_up[] = {2, 0xE9, 0, 0, 0, 0, 0};
	unsigned char both[]   = {2, 0xE9, 0xEA, 0, 0, 0, 0};
	unsigned char none[]   = {2, 0, 0, 0, 0, 0, 0};

	printf("test_consumer_basic\n");
	log_buf[0] = 0;
	hid_parse_keys(zmk_desc_default, sizeof(zmk_desc_default), &kb, &cc);
	kd_consumer(&h, &cc, vol_up, sizeof(vol_up), rec, 0);
	EXPECT("+C:E9 ", "volume up press");
	kd_consumer(&h, &cc, both, sizeof(both), rec, 0);
	EXPECT("+C:EA ", "volume down added");
	kd_consumer(&h, &cc, none, sizeof(none), rec, 0);
	EXPECT("-C:EA -C:E9 ", "both released");
}

static void test_nkro_full(void)
{
	KeyLayout kb;
	ConsumerLayout cc;
	HeldSet kh = {{0}, 0}, ch = {{0}, 0};
	unsigned char k[1 + 2 + 13] = {1};
	unsigned char c[1 + 12] = {2};

	printf("test_nkro_full\n");
	log_buf[0] = 0;
	hid_parse_keys(zmk_desc_nkro_full, sizeof(zmk_desc_nkro_full), &kb, &cc);

	k[1] = 0x01;      /* left ctrl */
	k[3 + 0] = 0x10;  /* usage 4 (A): bit 4 of byte 0 of the bitmap */
	k[3 + 12] = 0x80; /* bit 103 = usage 0x67 (keypad =) */
	kd_keyboard(&kh, &kb, k, sizeof(k), rec, 0);
	EXPECT("+7:E0 +7:4 +7:67 ", "NKRO bitmap: ctrl, A, keypad =");
	k[1] = 0;
	k[3 + 0] = 0;
	kd_keyboard(&kh, &kb, k, sizeof(k), rec, 0);
	EXPECT("-7:4 -7:E0 ", "A and ctrl released, keypad = held");

	c[1] = 0xCD; /* play/pause 0x00CD */
	c[3] = 0x21; c[4] = 0x02; /* AC Search 0x0221, above 8 bits */
	kd_consumer(&ch, &cc, c, sizeof(c), rec, 0);
	EXPECT("+C:CD +C:221 ", "16-bit consumer usages");
	c[1] = 0;
	kd_consumer(&ch, &cc, c, sizeof(c), rec, 0);
	EXPECT("-C:CD ", "play/pause released");
	kd_release_all(&ch, KD_PAGE_CONSUMER, rec, 0);
	EXPECT("-C:221 ", "release-all consumer");
}

/* ELECOM IST PRO: key array and bitmap in one report, 28 bytes + report id. */
static void test_ist_pro(void)
{
	KeyLayout kb;
	ConsumerLayout cc;
	MouseLayout m;
	HeldSet h = {{0}, 0}, ch = {{0}, 0};
	unsigned char none[29] = {1};
	unsigned char arr[29] = {1, 0x08, 0, 0x2B};  /* GUI + Tab in the array */
	unsigned char bmp[29] = {1, 0x08};           /* GUI + Tab in the bitmap */
	unsigned char both[29] = {1, 0x08, 0, 0x2B};
	unsigned char mods[29] = {1, 0x08};
	unsigned char roll[29] = {1, 0x08, 0, 1, 1, 1, 1, 1, 1};
	unsigned char errbits[29] = {1};
	unsigned char vol[] = {6, 0xE9, 0x00}, vol0[] = {6, 0, 0};
	unsigned short n;

	printf("test_ist_pro\n");
	log_buf[0] = 0;
	hid_parse_mouse(ist_pro_desc, sizeof(ist_pro_desc), &m);
	CHECK(m.mouseReportId == 2 && m.x.bitOffset == 16 && m.hwheel.bitOffset == 56, "mouse layout");
	hid_parse_keys(ist_pro_desc, sizeof(ist_pro_desc), &kb, &cc);
	CHECK(kb.valid && kb.reportId == 1 && kb.hasMods && kb.modOffset == 8, "modifiers");
	CHECK(!kb.isBitmap && kb.keysOffset == 24 && kb.keysCount == 6, "key array");
	CHECK(kb.extraOffset == 80 && kb.extraCount == 152 && kb.extraBase == 0, "key bitmap");
	CHECK(cc.valid && cc.reportId == 6 && cc.offset == 8 && cc.size == 16 && cc.count == 1,
	      "consumer");

	bmp[10 + 0x2B / 8] = both[10 + 0x2B / 8] = 1u << (0x2B % 8);
	errbits[10] = 0x0F;

	kd_keyboard(&h, &kb, arr, sizeof(arr), rec, 0);
	EXPECT("+7:E3 +7:2B ", "array: GUI then Tab");
	kd_keyboard(&h, &kb, both, sizeof(both), rec, 0);
	EXPECT("", "same key in array and bitmap -> once");
	kd_keyboard(&h, &kb, bmp, sizeof(bmp), rec, 0);
	EXPECT("", "moves to the bitmap -> still held");
	kd_keyboard(&h, &kb, roll, sizeof(roll), rec, 0);
	EXPECT("", "ErrorRollOver keeps the state");
	kd_keyboard(&h, &kb, mods, sizeof(mods), rec, 0);
	EXPECT("-7:2B ", "Tab released, GUI held");
	kd_keyboard(&h, &kb, none, sizeof(none), rec, 0);
	EXPECT("-7:E3 ", "GUI released");
	kd_keyboard(&h, &kb, bmp, 1 + 20, rec, 0);
	EXPECT("+7:E3 +7:2B ", "report cut at 20 bytes (ATT MTU 23) still decodes");
	kd_keyboard(&h, &kb, none, 1 + 20, rec, 0);
	EXPECT("-7:2B -7:E3 ", "release in a cut report: key then GUI");
	kd_keyboard(&h, &kb, errbits, sizeof(errbits), rec, 0);
	EXPECT("", "bitmap usages 0-3 are not keys");
	kd_consumer(&ch, &cc, vol, sizeof(vol), rec, 0);
	EXPECT("+C:E9 ", "volume up");
	kd_consumer(&ch, &cc, vol0, sizeof(vol0), rec, 0);
	EXPECT("-C:E9 ", "volume up released");

	/* a descriptor cut anywhere must not read out of bounds (run with ASan) */
	for (n = 0; n <= sizeof(ist_pro_desc); n++) {
		unsigned char *cut = malloc(n ? n : 1);
		memcpy(cut, ist_pro_desc, n);
		hid_parse_keys(cut, n, &kb, &cc);
		kd_keyboard(&h, &kb, bmp, sizeof(bmp), rec, 0);
		kd_release_all(&h, KD_PAGE_KEYBOARD, rec, 0);
		log_buf[0] = 0;
		free(cut);
	}
}

/* Telling reports apart by notification length. */
static void test_report_lens(void)
{
	/* two 2-byte reports (ids 1, 2) and a 1-byte one (id 3) */
	static const unsigned char same[] = {0x75, 0x08, 0x95, 0x02, 0x85, 0x01, 0x81, 0x02,
					     0x85, 0x02, 0x81, 0x02, 0x95, 0x01, 0x85, 0x03,
					     0x81, 0x02};
	unsigned char many[HID_MAX_INPUT_REPORTS * 4 + 8] = {0x75, 0x08, 0x95, 0x01};
	HidReportLens l;
	unsigned short n;

	printf("test_report_lens\n");
	hid_parse_report_lens(ist_pro_desc, sizeof(ist_pro_desc), &l);
	CHECK(l.n == 5 && hid_report_lens_unique(&l), "IST PRO: 5 reports, all lengths differ");
	CHECK(hid_report_id_by_len(&l, 28) == 1, "28 bytes = keyboard");
	CHECK(hid_report_id_by_len(&l, 20) == 1, "20 bytes = keyboard cut by the MTU");
	CHECK(hid_report_id_by_len(&l, 7) == 2, "7 bytes = mouse");
	CHECK(hid_report_id_by_len(&l, 5) == 4, "5 bytes = system control");
	CHECK(hid_report_id_by_len(&l, 2) == 6, "2 bytes = consumer");
	CHECK(hid_report_id_by_len(&l, 16) == 9, "16 bytes = vendor");
	CHECK(hid_report_id_by_len(&l, 0) == -1 && hid_report_id_by_len(&l, 3) == -1 &&
	      hid_report_id_by_len(&l, 19) == -1 && hid_report_id_by_len(&l, 29) == -1,
	      "other lengths = unknown");

	hid_parse_report_lens(same, sizeof(same), &l);
	CHECK(l.n == 3 && !hid_report_lens_unique(&l), "same length twice is ambiguous");
	CHECK(hid_report_id_by_len(&l, 2) == -1 && hid_report_id_by_len(&l, 1) == 3,
	      "only the ambiguous length is unknown");

	for (n = 0; n <= HID_MAX_INPUT_REPORTS; n++) {
		many[4 + n * 4] = 0x85;
		many[5 + n * 4] = (unsigned char)(n + 1);
		many[6 + n * 4] = 0x81;
		many[7 + n * 4] = 0x02;
	}
	hid_parse_report_lens(many, sizeof(many), &l);
	CHECK(l.n == 0 && !hid_report_lens_unique(&l) && hid_report_id_by_len(&l, 1) == -1,
	      "too many reports = unknown");

	for (n = 0; n <= sizeof(ist_pro_desc); n++) {
		unsigned char *cut = malloc(n ? n : 1);
		memcpy(cut, ist_pro_desc, n);
		hid_parse_report_lens(cut, n, &l);
		free(cut);
	}
}

/* The same pair of fields in the other order. */
static void test_bitmap_then_array(void)
{
	static const unsigned char d[] = {
		0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07,
		0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
		0x19, 0x00, 0x29, 0x0F, 0x95, 0x10, 0x81, 0x02,
		0x19, 0x00, 0x29, 0xFF, 0x25, 0xFF, 0x75, 0x08, 0x95, 0x02, 0x81, 0x00, 0xC0};
	KeyLayout kb;
	ConsumerLayout cc;
	HeldSet h = {{0}, 0};
	unsigned char r[] = {0x01, 0x10, 0x00, 0x2B, 0x00};

	printf("test_bitmap_then_array\n");
	log_buf[0] = 0;
	hid_parse_keys(d, sizeof(d), &kb, &cc);
	CHECK(!kb.isBitmap && kb.keysOffset == 24 && kb.keysCount == 2 && kb.extraOffset == 8 &&
	      kb.extraCount == 16, "array in keys, bitmap in extra");
	kd_keyboard(&h, &kb, r, sizeof(r), rec, 0);
	EXPECT("+7:E0 +7:2B +7:4 ", "both fields decoded");
}

int main(void)
{
	test_ist_pro();
	test_report_lens();
	test_bitmap_then_array();
	test_6kro();
	test_consumer_6kro_build();
	test_nkro_full();
	if (failures == 0) {
		printf("\nALL KEY DIFF TESTS PASSED\n");
		return 0;
	}
	printf("\n%d TEST(S) FAILED\n", failures);
	return 1;
}
