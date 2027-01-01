// #include <stdio.h>
// #include <string.h>
#include <stddef.h>
#include <stdint.h>
#include <zos_errors.h>
#include <zos_sys.h>
#include <zos_vfs.h>
#include <zos_video.h>
#include <core.h>

#include "config.h"
#include "common.h"
#include "keyboard.h"
#include "builtin.h"
#include "process.h"
#include "paths.h"
#include "history.h"
#include "batch.h"

static zos_err_t copy_checked(unsigned char* dst, const unsigned char* src, uint16_t capacity)
{
    uint16_t len = str_len(src);
    if (len >= capacity)
        return ERR_PATH_TOO_LONG;

    str_cpyn(dst, src, len);
    dst[len] = CH_NULL;
    return ERR_SUCCESS;
}

static zos_err_t return_status(zos_err_t status)
{
    last_status = status;
    return status;
}

static zos_err_t find_with_extension(unsigned char* name, const char* extension, uint8_t shallow,
                                     unsigned char* result_path)
{
    zos_stat_t zos_stat;
    unsigned char path[PATH_MAX];
    zos_err_t err;
    uint16_t name_len = str_len(name);
    uint16_t ext_len = extension ? str_len(extension) : 0;

    // A guessed suffix may exceed the filename limit even when another fits
    // (for example, a 13-character name can have .zs but cannot have .bin).
    // Skip only impossible guesses; explicit names still reach stat unchanged.
    unsigned char* filename = str_chrr(name, PATH_SEP);
    filename = filename ? filename + 1 : name;
    if (ext_len && str_len(filename) + ext_len > FILENAME_LEN_MAX)
        return ERR_NO_SUCH_ENTRY;

    // Try in current location first
    if (shallow) {
        if (name_len + ext_len >= PATH_MAX)
            return ERR_PATH_TOO_LONG;
        str_cpyn(path, name, name_len);
        str_cpyn(path + name_len, extension, ext_len);
        path[name_len + ext_len] = CH_NULL;
        err = stat(path, &zos_stat);
        if (err)
            return err;
        if (D_ISFILE(zos_stat.s_flags))
            return copy_checked(result_path, path, PATH_MAX);
        return ERR_NO_SUCH_ENTRY;
    }

    // Try in all paths
    for (uint8_t i = 0; i < path_count; i++) {
        uint16_t base_len = str_len(paths[i]);
        if (base_len + name_len + ext_len >= PATH_MAX)
            continue;
        str_cpyn(path, paths[i], base_len);
        str_cpyn(path + base_len, name, name_len);
        str_cpyn(path + base_len + name_len, extension, ext_len);
        path[base_len + name_len + ext_len] = CH_NULL;
        err = stat(path, &zos_stat);
        if (err == ERR_NO_SUCH_ENTRY)
            continue;
        if (err)
            return err;
        if (D_ISFILE(zos_stat.s_flags))
            return copy_checked(result_path, path, PATH_MAX);
    }

    return ERR_NO_SUCH_ENTRY;
}

zos_err_t find_exec(unsigned char* name, uint8_t shallow)
{
    unsigned char path[PATH_MAX];
    zos_err_t err;

    // Check if the name already has an extension
    unsigned char* dot   = str_chrr(name, '.');
    unsigned char* slash = str_chrr(name, PATH_SEP);

    // If there's a dot after the last slash (or no slash), it has an extension
    int has_extension = (dot != NULL && (slash == NULL || dot > slash));

    // Try without extension
    err = find_with_extension(name, "", shallow, path);
    if (!err) {
        return copy_checked(name, path, PATH_MAX);
    }
    if (err != ERR_NO_SUCH_ENTRY)
        return err;

    // Only try with extensions if not shallow and the original name doesn't have one
    if (!shallow && !has_extension) {
        // Try with .bin extension
        err = find_with_extension(name, ".bin", shallow, path);
        if (!err) {
            return copy_checked(name, path, PATH_MAX);
        }
        if (err != ERR_NO_SUCH_ENTRY)
            return err;

        // Try with .zs extension
        err = find_with_extension(name, ".zs", shallow, path);
        if (!err) {
            return copy_checked(name, path, PATH_MAX);
        }
        if (err != ERR_NO_SUCH_ENTRY)
            return err;
    }

    return ERR_NO_SUCH_ENTRY;
}

static zos_err_t run_external(const char* cmd, const char* text, uint16_t length)
{
    char args[PATH_MAX];
    str_cpyn(args, text, length);
    args[length] = CH_NULL;
    const char* argv = args;
    zos_err_t child_status = ERR_SUCCESS;
    zos_err_t exec_err = exec(EXEC_PRESERVE_PROGRAM, cmd, &argv, &child_status);
    zos_err_t keyboard_err = kb_mode_non_block_raw();

    if (exec_err)
        return return_status(exec_err);
    if (keyboard_err)
        return return_status(keyboard_err);
    return return_status(child_status);
}

zos_err_t run(const char* arg)
{
    // Allow the relative-path prefix in addition to the filesystem path.
    unsigned char cmd[PATH_MAX + 2];
    const char* separator = find_unquoted(arg, CH_SPACE);
    if (!separator)
        return return_status(ERR_INVALID_PARAMETER);

    zos_err_t err = copy_unquoted(cmd, arg, separator - arg, sizeof(cmd));
    if (err)
        return return_status(err);
    if (cmd[0] == CH_NULL)
        return return_status(ERR_PATH_TOO_LONG);

    const char* args = separator;
    while (*args == CH_SPACE)
        args++;
    const char* args_end = find_unquoted(args, CH_NULL);
    if (!args_end)
        return return_status(ERR_INVALID_PARAMETER);

    uint16_t command_len = str_len(cmd);
    uint8_t shallow = command_len > 3 && cmd[1] == ':' && cmd[2] == PATH_SEP;
    if (command_len > 2 && cmd[0] == '.' && cmd[1] == PATH_SEP) {
        shallow = 1;
        for (uint16_t i = 0; i <= command_len - 2; i++)
            cmd[i] = cmd[i + 2];
        command_len -= 2;
    }
    if (command_len >= PATH_MAX)
        return return_status(ERR_PATH_TOO_LONG);

    if (!shallow) {
        if (builtin(cmd, args, &err) == BUILTIN_MATCHED)
            return return_status(err);
    }

    if (args_end - args >= PATH_MAX)
        return return_status(ERR_PATH_TOO_LONG);

    err = find_exec(cmd, shallow);
    if (err)
        return return_status(err);

    // Check if file is .zs and use batch_process() instead of exec()
    unsigned char* dot = str_chrr(cmd, '.');
    if (dot != NULL && str_cmp(dot, ".zs") == 0) {
        if (args[0] != CH_NULL)
            return return_status(ERR_INVALID_PARAMETER);
        err = batch_process(cmd, BATCH_QUIET);
        return return_status(err);
    }

    return run_external(cmd, args, args_end - args);
}
