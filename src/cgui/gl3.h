/*
 * gl3.h - OpenGL 3.2 core include.
 *
 * macOS has the system header. Windows loads the functions through GLFW
 * (glad). One file, gfx.c, defines GLAD_GL_IMPLEMENTATION.
 */
#ifndef LM_GL3_H
#define LM_GL3_H

#ifdef _WIN32
#include "glad/gl.h"
#else
#include <OpenGL/gl3.h>
#endif

#endif
