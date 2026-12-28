/* leo-weather: answers the questions of iOS 6's Weather.framework with data from open-meteo.com */
#ifndef LEO_WEATHER_CORE_H
#define LEO_WEATHER_CORE_H
#include <stddef.h>

struct text { char *p; size_t n, room; int bad; };
void text_add(struct text *t, const char *s, size_t n);
void text_str(struct text *t, const char *s);
void text_fmt(struct text *t, const char *format, ...) __attribute__((format(printf, 2, 3)));
void text_free(struct text *t);

/* one GET over http; the body in *body (malloc, zero terminated). Returns the HTTP status, or 0 when there is no answer. */
typedef int (*fetch_fn)(void *context, const char *host, const char *path, char **body, size_t *length);

struct leo_weather {
	fetch_fn fetch;
	void *context;
	const unsigned char *data;    /* cities.bin, made by tools/make_cities.py */
	size_t data_length;
};

/* one line in the phone's log for something that went wrong, never a city or its number; the program then ends with 2. In main.c. */
void leo_note(const char *what, const char *host, int number);

/* query = what comes behind '?' in Apple's request. 1: *out is the XML answer; 0: no answer from the network, say nothing. */
int leo_weather_answer(const struct leo_weather *w, const char *query, struct text *out);
#endif
