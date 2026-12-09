#include "host_test.h"
#include "i18n.h"

#include <stdio.h>

static void chinese_is_default_and_missing_keys_fall_back_to_the_key(void)
{
    i18n_t i18n;

    i18n_init(&i18n);
    HOST_TEST_ASSERT_STREQ("home.ready", i18n_translate(&i18n, "home.ready"));
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_ZH,
                                    "home.ready=就绪\n"));
    HOST_TEST_ASSERT_STREQ("就绪", i18n_translate(&i18n, "home.ready"));
    HOST_TEST_ASSERT_STREQ("home.missing", i18n_translate(&i18n, "home.missing"));
}

static void language_switch_falls_back_through_english_then_the_key(void)
{
    i18n_t i18n;

    i18n_init(&i18n);
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_ZH,
                                    "chinese.only=仅中文\n"));
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_EN,
                                    "english.only=English only\n"));
    HOST_TEST_ASSERT_STREQ("English only",
                           i18n_translate(&i18n, "english.only"));
    HOST_TEST_ASSERT_TRUE(i18n_set_language(&i18n, I18N_LANGUAGE_EN));
    HOST_TEST_ASSERT_STREQ("English only",
                           i18n_translate(&i18n, "english.only"));
    HOST_TEST_ASSERT_STREQ("chinese.only",
                           i18n_translate(&i18n, "chinese.only"));
    HOST_TEST_ASSERT_TRUE(!i18n_set_language(&i18n, I18N_LANGUAGE_COUNT));
    HOST_TEST_ASSERT_STREQ("English only",
                           i18n_translate(&i18n, "english.only"));
}

static void parser_handles_multiple_lines_comments_blank_lines_and_whitespace(void)
{
    i18n_t i18n;
    const char *text =
        "\n"
        "   # comment=ignored\n"
        "  ; another comment\n"
        " home.ready = 就绪 \n"
        "home.needs.sync=需要同步\r\n"
        "common.ok = OK";

    i18n_init(&i18n);
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_ZH, text));
    HOST_TEST_ASSERT_STREQ("就绪", i18n_translate(&i18n, "home.ready"));
    HOST_TEST_ASSERT_STREQ("需要同步",
                           i18n_translate(&i18n, "home.needs.sync"));
    HOST_TEST_ASSERT_STREQ("OK", i18n_translate(&i18n, "common.ok"));
    HOST_TEST_ASSERT_STREQ("# comment=ignored",
                           i18n_translate(&i18n, "# comment=ignored"));
}

static void malformed_or_duplicate_keys_reject_the_whole_pack_atomically(void)
{
    i18n_t i18n;
    static const char *const invalid_packs[] = {
        "missing separator\n",
        "home.ready=新值\nbroken\n",
        "home.ready=一\nhome.ready=二\n",
        "Home.ready=bad\n",
        "home..ready=bad\n",
        "home_ready=bad\n",
        "home.ready.=bad\n",
        ".home.ready=bad\n",
        "home.re ady=bad\n",
    };

    i18n_init(&i18n);
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_ZH,
                                    "home.ready=旧值\n"));
    for (size_t i = 0; i < sizeof(invalid_packs) / sizeof(invalid_packs[0]); ++i) {
        HOST_TEST_ASSERT_TRUE(!i18n_load(&i18n, I18N_LANGUAGE_ZH,
                                         invalid_packs[i]));
        HOST_TEST_ASSERT_STREQ("旧值", i18n_translate(&i18n, "home.ready"));
    }
}

static void parser_decodes_value_escapes_and_rejects_unknown_escapes(void)
{
    i18n_t i18n;
    const char *text =
        "message.multiline=第一行\\n第二行\n"
        "message.escaped=等号\\=反斜杠\\\\井号\\#分号\\;制表\\t回车\\r\n";

    i18n_init(&i18n);
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_ZH, text));
    HOST_TEST_ASSERT_STREQ("第一行\n第二行",
                           i18n_translate(&i18n, "message.multiline"));
    HOST_TEST_ASSERT_STREQ("等号=反斜杠\\井号#分号;制表\t回车\r",
                           i18n_translate(&i18n, "message.escaped"));
    HOST_TEST_ASSERT_TRUE(!i18n_load(&i18n, I18N_LANGUAGE_ZH,
                                     "message.bad=未知\\q转义\n"));
    HOST_TEST_ASSERT_TRUE(!i18n_load(&i18n, I18N_LANGUAGE_ZH,
                                     "message.bad=末尾反斜杠\\\n"));
    HOST_TEST_ASSERT_STREQ("第一行\n第二行",
                           i18n_translate(&i18n, "message.multiline"));
}

static void formatter_replaces_numbered_placeholders_and_checks_capacity(void)
{
    i18n_t i18n;
    char output[64];
    char small[8];
    const char *const arguments[] = {"2", "5"};

    i18n_init(&i18n);
    HOST_TEST_ASSERT_TRUE(i18n_load(
        &i18n, I18N_LANGUAGE_ZH,
        "run.progress=第 {0} 步，共 {1} 步\n"
        "run.repeat={0}/{0}\n"
        "run.unknown=保持 {name}\n"
        "common.ok=确定\n"));
    HOST_TEST_ASSERT_TRUE(i18n_format(&i18n, "run.progress", arguments, 2,
                                      output, sizeof(output)));
    HOST_TEST_ASSERT_STREQ("第 2 步，共 5 步", output);
    HOST_TEST_ASSERT_TRUE(i18n_format(&i18n, "run.repeat", arguments, 2,
                                      output, sizeof(output)));
    HOST_TEST_ASSERT_STREQ("2/2", output);
    HOST_TEST_ASSERT_TRUE(i18n_format(&i18n, "common.ok", NULL, 0,
                                      output, sizeof(output)));
    HOST_TEST_ASSERT_STREQ("确定", output);
    HOST_TEST_ASSERT_TRUE(i18n_format(&i18n, "run.unknown", NULL, 0,
                                      output, sizeof(output)));
    HOST_TEST_ASSERT_STREQ("保持 {name}", output);

    HOST_TEST_ASSERT_TRUE(!i18n_format(&i18n, "run.progress", arguments, 1,
                                       output, sizeof(output)));
    HOST_TEST_ASSERT_STREQ("", output);
    HOST_TEST_ASSERT_TRUE(!i18n_format(&i18n, "run.progress", arguments, 2,
                                       small, sizeof(small)));
    HOST_TEST_ASSERT_STREQ("", small);
    HOST_TEST_ASSERT_TRUE(!i18n_format(&i18n, "common.ok", NULL, 0, NULL, 0));
}

static void chinese_and_english_key_sets_must_match_regardless_of_order(void)
{
    i18n_t i18n;

    i18n_init(&i18n);
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_ZH,
                                    "home.ready=就绪\ncommon.ok=确定\n"));
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_EN,
                                    "common.ok=OK\nhome.ready=Ready\n"));
    HOST_TEST_ASSERT_TRUE(i18n_key_sets_equal(&i18n));
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_EN,
                                    "home.ready=Ready now\ncommon.ok=Confirm\n"));
    HOST_TEST_ASSERT_TRUE(i18n_key_sets_equal(&i18n));
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_EN,
                                    "home.ready=Ready\n"));
    HOST_TEST_ASSERT_TRUE(!i18n_key_sets_equal(&i18n));
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_EN,
                                    "home.ready=Ready\ncommon.ok=OK\nextra.key=Extra\n"));
    HOST_TEST_ASSERT_TRUE(!i18n_key_sets_equal(&i18n));
}

static void language_pack_accepts_the_additional_scan_strings(void)
{
    i18n_t i18n;
    char text[8192];
    size_t used = 0;
    for (size_t i = 0; i < 202; ++i) {
        const int written = snprintf(text + used, sizeof(text) - used,
                                     "scan.key.%03d=value%03d\n", (int)i, (int)i);
        HOST_TEST_ASSERT_TRUE(written > 0 && (size_t)written < sizeof(text) - used);
        used += (size_t)written;
    }

    i18n_init(&i18n);
    HOST_TEST_ASSERT_TRUE(i18n_load(&i18n, I18N_LANGUAGE_ZH, text));
    HOST_TEST_ASSERT_STREQ("value201", i18n_translate(&i18n, "scan.key.201"));
}

int main(void)
{
    HOST_TEST_RUN(chinese_is_default_and_missing_keys_fall_back_to_the_key);
    HOST_TEST_RUN(language_switch_falls_back_through_english_then_the_key);
    HOST_TEST_RUN(parser_handles_multiple_lines_comments_blank_lines_and_whitespace);
    HOST_TEST_RUN(malformed_or_duplicate_keys_reject_the_whole_pack_atomically);
    HOST_TEST_RUN(parser_decodes_value_escapes_and_rejects_unknown_escapes);
    HOST_TEST_RUN(formatter_replaces_numbered_placeholders_and_checks_capacity);
    HOST_TEST_RUN(chinese_and_english_key_sets_must_match_regardless_of_order);
    HOST_TEST_RUN(language_pack_accepts_the_additional_scan_strings);

    return host_test_report("i18n");
}
