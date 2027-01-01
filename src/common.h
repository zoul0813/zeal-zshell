#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include <zos_errors.h>
#include "config.h"
#include "paths.h"

#define CH_NULL    '\0'
#define CH_NEWLINE '\n'
#define CH_SPACE   ' '

extern dir_t cwd;
extern char paths[MAX_PATHS][PATH_MAX];
extern uint8_t path_count;
extern zos_err_t last_status;

int fflush_stdout(void); // defined in ZOS

int __exit(zos_err_t err);
void print_error(uint8_t code);
void handle_error(zos_err_t err, char* msg, uint8_t fatal);
void normalize_spaces(char* str);
const char* find_unquoted(const char* text, char delimiter);
zos_err_t copy_unquoted(char* dest, const char* text, uint16_t length, uint16_t capacity);

#if CONFIG_COLOR_SUPPORT
void setcolor(uint8_t fg, uint8_t bg);
#else
#define setcolor(fg, bg)
#endif

#endif
