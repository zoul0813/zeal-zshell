// #include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <zos_errors.h>
#include <zos_sys.h>
#include <zos_video.h>
#include <core.h>
#include <keyboard.h>
#include "config.h"
#include "common.h"
#include "feedback.h"

dir_t cwd;
char paths[MAX_PATHS][PATH_MAX];
uint8_t path_count = 0;
zos_err_t last_status = ERR_SUCCESS;

const char *ERROR_STRINGS[] = {
    "ERR_SUCCESS",
    "ERR_FAILURE",
    "ERR_NOT_IMPLEMENTED",
    "ERR_NOT_SUPPORTED",
    "ERR_NO_SUCH_ENTRY",
    "ERR_INVALID_SYSCALL",
    "ERR_INVALID_PARAMETER",
    "ERR_INVALID_VIRT_PAGE",
    "ERR_INVALID_PHYS_ADDRESS",
    "ERR_INVALID_OFFSET",
    "ERR_INVALID_NAME",
    "ERR_INVALID_PATH",
    "ERR_INVALID_FILESYSTEM",
    "ERR_INVALID_FILEDEV",
    "ERR_PATH_TOO_LONG",
    "ERR_ALREADY_EXIST",
    "ERR_ALREADY_OPENED",
    "ERR_ALREADY_MOUNTED",
    "ERR_READ_ONLY",
    "ERR_BAD_MODE",
    "ERR_CANNOT_REGISTER_MORE",
    "ERR_NO_MORE_ENTRIES",
    "ERR_NO_MORE_MEMORY",
    "ERR_NOT_A_DIR",
    "ERR_NOT_A_FILE",
    "ERR_ENTRY_CORRUPTED",
    "ERR_DIR_NOT_EMPTY",
    "INVALID_ERROR_CODE",
};
const uint8_t ERROR_STRINGS_LEN = sizeof(ERROR_STRINGS) / sizeof(ERROR_STRINGS[0]);

int __exit(zos_err_t err) {
  (void)kb_mode_default();
  exit(err);
  return err;
}

void print_error(uint8_t code) {
    uint8_t c = code;
    if(c >= ERROR_STRINGS_LEN) c = ERROR_STRINGS_LEN-1;
    put_s("ERROR($");
    put_hex(code);
    put_s("): ");
    put_s(ERROR_STRINGS[c]);
    put_c(CH_NEWLINE);
    feedback_beep();
}

void handle_error(zos_err_t err, char *msg, uint8_t fatal) {
  if(err != ERR_SUCCESS) {
    if(msg != NULL) {
        put_s("failed to ");
        put_s(msg);
        put_s(", ");
    }
    print_error(err);
    if(fatal) __exit(err);
  }
}

static uint8_t is_quote_delimiter(char c, char quote) {
    return quote ? c == quote : (c == '\'' || c == '"');
}

const char* find_unquoted(const char* text, char delimiter) {
    char quote = CH_NULL;
    while (*text != CH_NULL) {
        char c = *text;
        if (!quote && c == delimiter)
            return text;
        if (is_quote_delimiter(c, quote))
            quote = quote ? CH_NULL : c;
        text++;
    }
    return quote ? NULL : text;
}

zos_err_t copy_unquoted(char* dest, const char* text, uint16_t length, uint16_t capacity) {
    char quote = CH_NULL;
    while (length--) {
        char c = *text++;
        if (is_quote_delimiter(c, quote)) {
            quote = quote ? CH_NULL : c;
        } else {
            if (capacity <= 1)
                return ERR_PATH_TOO_LONG;
            *dest++ = c;
            capacity--;
        }
    }
    *dest = CH_NULL;
    return quote ? ERR_INVALID_PARAMETER : ERR_SUCCESS;
}

void normalize_spaces(char* str) {
    char* read = str;
    char* write = str;
    char quote = CH_NULL;

    while(*read == CH_SPACE) read++;

    while(*read != CH_NULL) {
        if(!quote && *read == CH_SPACE) {
            while(*read == CH_SPACE) read++;
            if(*read == CH_NULL) break;
            *write++ = CH_SPACE;
        } else {
            char c = *read++;
            if (is_quote_delimiter(c, quote))
                quote = quote ? CH_NULL : c;
            *write++ = c;
        }
    }

    *write = CH_NULL;
}

#if CONFIG_COLOR_SUPPORT
void setcolor(uint8_t fg, uint8_t bg) {
    ioctl(DEV_STDOUT, CMD_SET_COLORS, TEXT_COLOR(fg, bg));
}
#endif
