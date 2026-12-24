/* The check every list has to pass, in the kernel and in front of the software path. Plain C, integers only. */
#ifndef HD2GL_CHECK_H
#define HD2GL_CHECK_H
#include "../include/hd2gl_abi.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { HD2GL_READ = 1, HD2GL_WRITE = 2 };

/*
 * Who owns the surfaces answers here: how many bytes surface (kind, id) really has, and what the caller may do with it.
 * 0 = there is no such surface, or it is not the caller's.
 */
typedef uint32_t (*hd2gl_resolve)(void *who, uint32_t kind, uint32_t id, uint32_t *access);

struct hd2gl_view {                 /* the tables inside a list that passed */
	const struct hd2gl_list *list;
	const struct hd2gl_surface *surface;
	const struct hd2gl_command *command;
	const struct hd2gl_vertex *vertex;
	const float (*argument)[4];
};

/*
 * list: a private copy; the caller of the kernel must not be able to change it afterwards. bytes: what was copied.
 * 0 = good, else the number of the rule that was broken (see the .c file); at = which surface, command or vertex.
 */
int hd2gl_check(const void *list, uint32_t bytes, hd2gl_resolve resolve, void *who, struct hd2gl_view *view, uint32_t *at);
uint32_t hd2gl_pixel_bytes(uint32_t format);        /* 0 = no such format */
#ifdef __cplusplus
}
#endif
#endif
