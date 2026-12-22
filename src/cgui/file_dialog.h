/*
 * file_dialog.h - native macOS open panel for picking an image.
 */
#ifndef LM_FILE_DIALOG_H
#define LM_FILE_DIALOG_H

#include <stdbool.h>
#include <stddef.h>

/* Shows the system open panel. Returns true and writes the file path when
 * the user picks an image. */
bool lm_pick_image(char *out, size_t size);

#endif
