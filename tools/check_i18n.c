#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>

static char *read_text_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    const long size = ftell(file);
    if (size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }

    char *text = malloc((size_t)size + 1);
    if (text == NULL) {
        fclose(file);
        return NULL;
    }
    if (fread(text, 1, (size_t)size, file) != (size_t)size) {
        free(text);
        fclose(file);
        return NULL;
    }
    text[size] = '\0';
    fclose(file);
    return text;
}

int main(int argc, char **argv)
{
    static i18n_t i18n;

    if (argc != 3) {
        fprintf(stderr, "usage: %s zh.txt en.txt\n", argv[0]);
        return 2;
    }
    char *chinese = read_text_file(argv[1]);
    char *english = read_text_file(argv[2]);
    if (chinese == NULL || english == NULL) {
        fprintf(stderr, "i18n: failed to read language files\n");
        free(chinese);
        free(english);
        return 1;
    }

    i18n_init(&i18n);
    if (!i18n_load(&i18n, I18N_LANGUAGE_ZH, chinese)) {
        fprintf(stderr, "i18n: malformed Chinese language pack\n");
        free(chinese);
        free(english);
        return 1;
    }
    if (!i18n_load(&i18n, I18N_LANGUAGE_EN, english)) {
        fprintf(stderr, "i18n: malformed English language pack\n");
        free(chinese);
        free(english);
        return 1;
    }
    free(chinese);
    free(english);
    if (!i18n_key_sets_equal(&i18n)) {
        fprintf(stderr, "i18n: Chinese and English key sets differ\n");
        return 1;
    }
    return 0;
}
