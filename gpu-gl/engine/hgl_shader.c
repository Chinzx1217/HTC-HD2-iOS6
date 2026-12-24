/*
 * QuartzCore writes its shaders as text, from a fixed set of pieces. There is no shader compiler here: the text is taken apart
 * line by line, and it is accepted only if every line of both main functions is one we know. Anything else is refused with the line
 * that was not understood, never guessed.
 */
#include <stdio.h>
#include <string.h>
#include "hgl.h"

static const struct { const char *text; int program; } expressions[] = {
	{ "color0", HD2GL_P_COLOR }, { "s0", HD2GL_P_TEX }, { "color0 * s0", HD2GL_P_COLOR_TEX }, { "color0 * s0 * s1.a", HD2GL_P_MASK },
	{ "color0 * s0 * (1.0 - s1.a)", HD2GL_P_MASK_INV }, { "mix(s1, s0, color0.a)", HD2GL_P_MIX_COLOR_A },
	{ "mix(color0, s0, function_arg.x)", HD2GL_P_MIX_ARG }, { "mix(color0 * s0.a, s0, function_arg.x)", HD2GL_P_MIX_ARG_A },
	{ "mix(s1, s0, s2.a)", HD2GL_P_MIX_TEX }, { "color0 * s0.a", HD2GL_P_COLOR_TEXA }, { "color0 * (1.0 - s0.a)", HD2GL_P_COLOR_TEXA_INV },
	{ "scaleAlpha(s0, color0, function_arg.x)", HD2GL_P_SCALE_ALPHA }, { "color0 * color1.a", HD2GL_P_COLOR_COLORA }, { "mix(s1, s2, s0.a)", HD2GL_P_MIX_MASK },
	{ "vec4(s0.rgb + color0.rgb*s0.a, s0.a)", HD2GL_P_ADD_COLOR }, { "vec4(s0.rgb - color0.rgb*s0.a, s0.a)", HD2GL_P_SUB_COLOR },
	{ "vec4(vec3(dot(s0.rgb, vec3(.2125, .7154, .0721))), s0.a)", HD2GL_P_LUMINANCE }, { "colorMonochrome(s0, color0, function_arg)", HD2GL_P_MONOCHROME },
	{ "vec4(s0.r * color_matrix[0] + s0.g * color_matrix[1] + s0.b * color_matrix[2], s0.a)", HD2GL_P_MATRIX3 },
	{ "vec4(s0.r * color_matrix[0] + s0.g * color_matrix[1] + s0.b * color_matrix[2] + s0.a * color_matrix[3], s0.a)", HD2GL_P_MATRIX34 },
	{ "colorMatrix4x4Bias(s0)", HD2GL_P_MATRIX4 },
};
/* "lowp vec4 sN = " + this, where # is N */
static const struct { const char *text; uint8_t swizzle; } swizzles[] = {
	{ "vec4(t#.rgb, 1.)", HD2GL_OPAQUE }, { "t#.yxwz", HD2GL_YXWZ }, { "vec4(t#.yxw, 1.)", HD2GL_YXW1 }, { "t#.zyxw", HD2GL_ZYXW },
	{ "vec4(t#.zyx, 1.)", HD2GL_ZYX1 }, { "vec4(0., 0., 0., t#.a)", HD2GL_ONLY_A }, { "vec4(0.)", HD2GL_ZERO4 }, { "vec4(t#.r)", HD2GL_RRRR },
	{ "vec4(t#.a)", HD2GL_AAAA },
};

/* The programs for making smaller and for blurring are fixed texts: known by a sum over the two main functions, blanks left out */
static const struct { uint64_t vertex, fragment; uint8_t program, taps; int8_t tap[8][2]; } fixed[] = {
	{ 0xcb6156cf0e0a77dbull, 0x39f0a551d9899f82ull, HD2GL_P_TAPS4, 4, { { 1, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 } } },
	{ 0x84c014464e7c2172ull, 0x8cad8619d0d588e3ull, HD2GL_P_TAPS6, 6, { { -3, 2 }, { -2, 1 }, { -1, 0 }, { 1, 0 }, { 2, 1 }, { 3, 2 } } },
	{ 0x82d242d42bdd63e6ull, 0x19113e100bfefbbaull, HD2GL_P_TAPS7, 7, { { -4, 3 }, { -3, 2 }, { -2, 1 }, { 0, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 } } },
	{ 0x176d01dffa74d1ffull, 0x2745b02190d49fe2ull, HD2GL_P_TAPS4, 4, { { -2, 1 }, { -1, 0 }, { 1, 0 }, { 2, 1 } } },
	{ 0x176d01dffa74d1ffull, 0x9c44707861e7238eull, HD2GL_P_TAPS6, 6, { { -3, 2 }, { -2, 1 }, { -1, 0 }, { 1, 0 }, { 2, 1 }, { 3, 2 } } },
	{ 0x176d01dffa74d1ffull, 0xee35fea48d2cc3c2ull, HD2GL_P_TAPS8, 8, { { -4, 3 }, { -3, 2 }, { -2, 1 }, { -1, 0 }, { 1, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 } } },
};

static int is_word(int c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

int hgl_has_word(const char *text, const char *word)
{
	size_t n = strlen(word);
	const char *p = text;
	while ((p = strstr(p, word))) {
		if ((p == text || !is_word(p[-1])) && !is_word(p[n])) return 1;
		p += n;
	}
	return 0;
}

/* the next line without the blanks around it; 0 at the end of the text */
static int next_line(const char **at, char *line, size_t size)
{
	const char *p = *at, *e;
	size_t n;
	if (!*p) return 0;
	e = p + strcspn(p, "\n");
	*at = *e ? e + 1 : e;
	while (p < e && (*p == ' ' || *p == '\t')) p++;
	while (e > p && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) e--;
	n = (size_t) (e - p) < size - 1 ? (size_t) (e - p) : size - 1;
	memcpy(line, p, n);
	line[n] = 0;
	return 1;
}

static const char *main_body(const char *text)
{
	const char *p = strstr(text, "void main");
	p = p ? strchr(p, '{') : 0;
	return p ? p + 1 : 0;
}

static uint64_t sum_of(const char *text)
{
	const char *p = main_body(text);
	uint64_t h = 0xcbf29ce484222325ull;             /* FNV-1a */
	for (; p && *p; p++) if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') h = (h ^ (uint8_t) *p) * 0x100000001b3ull;
	return h;
}

/* text == pattern, with # = the digit n in the pattern */
static int same(const char *text, const char *pattern, int n)
{
	for (; *pattern; pattern++, text++)
		if (*text != (*pattern == '#' ? '0' + n : *pattern)) return 0;
	return !*text;
}

static int refuse(struct hgl_shader_info *o, const char *what, const char *line)
{
	o->program = -1;
	snprintf(o->why, sizeof(o->why), "%s: %.190s", what, line);
	return 0;
}

/* line = pattern; every # in it is one digit, which goes to d */
static int form(const char *line, const char *pattern, int *d)
{
	for (; *pattern; pattern++, line++) {
		if (*pattern == '#') { if (*line < '0' || *line > '9') return 0; *d++ = *line - '0'; }
		else if (*line != *pattern) return 0;
	}
	return !*line;
}

static int read_vertex(const char *text, struct hgl_shader_info *o)
{
	char line[256];
	const char *p = main_body(text);
	int position = 0, d[8];
	if (!p) return refuse(o, "vertex", "no main");
	while (next_line(&p, line, sizeof(line))) {
		if (!line[0]) continue;
		if (!strcmp(line, "}")) return position ? 1 : refuse(o, "vertex", "no position");
		if (!strcmp(line, "gl_Position = vertex_matrix * vertex_position;")) { position = 1; continue; }
		if (!strcmp(line, "color0 = vertex_color0;") || !strcmp(line, "color1 = vertex_color1;") || !strcmp(line, "normal = vertex_normal;")) continue;
		if (position && !strcmp(line, "texcoordD = vec3(gl_Position.xy * texmatD.xy + texmatD.zw * gl_Position.w, gl_Position.w);")) continue;
		if (form(line, "texcoord#_0 = vertex_texcoord# * texmat#.xy + texmat#.zw;", d) && d[0] < (int) HD2GL_UNITS && d[0] == d[1] && d[0] == d[2] && d[0] == d[3]) continue;
		if (form(line, "texcoord#_1 = texcoord#_0 * chroma_matrix#.xy + chroma_matrix#.zw;", d) && d[0] < (int) HD2GL_UNITS && d[0] == d[1] && d[0] == d[2] && d[0] == d[3]) {
			o->special.scaled[d[0]] = 1;
			continue;
		}
		if (form(line, "texcoord#_1 = texcoord#_0;", d) && d[0] < (int) HD2GL_UNITS && d[0] == d[1]) continue;
		return refuse(o, "vertex", line);
	}
	return refuse(o, "vertex", "no end");
}

/* Blend functions of QuartzCore. Up to 0x14 and 0x23 the text is all of R; from 0x15 on it is what is added to R.rgb = D*(1. - S.a) + S*(1. - D.a) */
static const char *const blends[] = {
	"vec4(0.)", "S", "S + D*(1. - S.a)", "S*D.a", "S*(1. - D.a)", "S*D.a + D*(1. - S.a)", "S*(1. - D.a) + D", "D*S.a", "D*(1. - S.a)", "S*(1. - D.a) + D*S.a",
	"S*(1. - D.a) + D*(1. - S.a)", "S + D", "D - S", "S - D", "S*D", "S + D", "mixLin(D, blend_color, S)", "soverLin(blend_color, D, S)", "soverLinGray(blend_color, D, S)",
	"D*(1. - S.a) + S*(1. - D.a) + D*S", "D + S - D*S",
	"mix(2.*D.rgb*S.rgb, 2.*(S.rgb*D.a + D.rgb*(S.a - S.rgb)) - S.a*D.a, step(.5*D.a, D.rgb))", "min(D.rgb*S.a, S.rgb*D.a)", "max(D.rgb*S.a, S.rgb*D.a)",
	"mix(S.aaa, D.rgb*S.a*S.a/max(S.a - S.rgb, 1e-5), step(1e-5, S.a - S.rgb))", "step(1e-5, S.rgb) * (D.a*S.a - S.a*S.a*(D.a - D.rgb)/max(S.rgb, 1e-5))",
	"2.*D.rgb*S.rgb - (D.rgb / max(D.a, 1e-5))*D.rgb*(2.*S.rgb - S.a)", "mix(2.*D.rgb*S.rgb, S.a*D.a - 2.*(D.a - D.rgb)*(S.a - S.rgb), step(.5*S.a, S.rgb))",
	"abs(D.rgb*S.a - S.rgb*D.a)", "D.rgb*S.a + S.rgb*(D.a - 2.*D.rgb)", "S.rgb*D.a - D.rgb*S.a", "D.rgb*S.a - D.a*(S.a-S.rgb)", "D.rgb*S.a + S.rgb*D.a",
	"D.rgb*S.a - D.a*(S.a - 2.*S.rgb)", "mix(min(D.rgb*S.a, 2.*S.rgb*D.a), max(D.rgb*S.a, 2.*S.rgb*D.a - D.a*S.a), step(.5*S.a, S.rgb))", "color0",
};

/* the next line that is not empty; "" at the end */
static const char *line_of(const char **p, char *line, size_t size)
{
	line[0] = 0;
	while (next_line(p, line, size) && !line[0]) ;
	return line;
}
static int is(const char **p, char *line, size_t size, const char *want) { return !strcmp(line_of(p, line, size), want); }

/* The lines of a blend function; at the end, line has the first one behind it. -1 = not one we know, line is it */
static int read_blend(const char **p, char *line, size_t size, uint8_t *least)
{
	char want[256];
	int f, from = 0, to = 0x15;
	*least = 0;
	if (is(p, line, size, "lowp vec4 R = D*(1. - S.a) + S*(1. - D.a);")) { from = 0x15; to = 0x23; line_of(p, line, size); }
	for (f = from; f < to; f++) if (f != 0xf) {
		snprintf(want, sizeof(want), "%s%s;", from ? "R.rgb += " : "lowp vec4 R = ", blends[f]);
		if (!strcmp(line, want)) break;
	}
	if (f == to) {
		if (from || strcmp(line, "lowp vec4 R = color0;")) return -1;
		f = HGL_NO_BLEND;
	}
	line_of(p, line, size);
	if (f == 0xb && !strcmp(line, "R.rgb = R.a - R.rgb;")) {        /* 0xf begins like 0xb */
		if (!is(p, line, size, "R = clamp(R, 0., 1.);") || !is(p, line, size, "R.rgb = R.a - R.rgb;")) return -1;
		f = 0xf;
		line_of(p, line, size);
	}
	if (from) {
		if (strcmp(line, "R.a += D.a*S.a;")) return -1;
		line_of(p, line, size);
	}
	if (!strcmp(line, "R.rgb = min(R.rgb, R.a);")) { *least = 1; line_of(p, line, size); }
	return f;
}

/* functions that the list does not have; needs: bit n = s<n> */
static const struct { const char *text; uint8_t function, needs; } more[] = {
	{ "mixLin(s1, s2, vec4(s0.a))", 14, 7 }, { "mixLin(s1, s2, s0.rgbg)", 15, 7 }, { "specular(s0)", 26, 1 }, { "blendLight(s0*color0, s1*color1)", 27, 3 },
};

static int read_fragment(const char *text, struct hgl_shader_info *o)
{
	static const uint8_t units[HD2GL_PROGRAMS] = HD2GL_PROGRAM_UNITS;
	static const char *const video[] = { "r.r = dot(y, ycbcr_matrix#[0]);", "r.g = dot(y, ycbcr_matrix#[1]);", "r.b = dot(y, ycbcr_matrix#[2]);", "r += ycbcr_matrix#[3];" };
	struct hgl_special *q = &o->special;
	char line[256], expr[200];
	const char *p = main_body(text), *v;
	int made[HD2GL_UNITS][2] = { { 0 } }, n, k, need = 0, program = -1, blend = 0, d[8];
	size_t len;
	if (!p) return refuse(o, "fragment", "no main");
	o->program = -1;
	q->blend = HGL_NO_BLEND;
#define NEXT(want) is(&p, line, sizeof(line), want)
	for (line_of(&p, line, sizeof(line)); strcmp(line, "}"); line_of(&p, line, sizeof(line))) {
		if (!line[0]) return refuse(o, "fragment", "no end");
		len = strlen(line);
		if (need) {                             /* behind the colour: only blending with what is underneath */
			if (blend || q->over || q->dest == HGL_D_NONE || strcmp(line, "{") || !NEXT("lowp vec4 S = gl_FragData[0];") || !NEXT("lowp vec4 D = d0;")) return refuse(o, "after the colour", line);
			if ((k = read_blend(&p, line, sizeof(line), &q->least)) < 0 || strcmp(line, "gl_FragData[0] = R;") || !NEXT("}")) return refuse(o, "blend function", line);
			q->blend = (uint8_t) k;
			blend = 1;
			continue;
		}
		if (!strcmp(line, "lowp vec4 d0 = gl_LastFragData[0];")) { q->dest = HGL_D_TARGET; continue; }
		if (form(line, "lowp vec4 d0 = texture2DProj(texture#, texcoordD);", d) && d[0] < HGL_TEXTURES) { q->dest = HGL_D_TEXTURE; q->dest_unit = (uint8_t) d[0]; continue; }
		if (form(line, "mediump vec2 tc#_# = radialCoord(texcoord#_#);", d) && d[0] < (int) HD2GL_UNITS && d[1] < 2 && d[0] == d[2] && d[1] == d[3]) {
			made[d[0]][d[1]] = q->coord[d[0]] = HGL_RADIAL;
			continue;
		}
		if (form(line, "mediump vec2 tc#_# = envMapCoord(normal, texmat#);", d) && d[0] < (int) HD2GL_UNITS && d[1] < 2 && d[0] == d[2]) {
			made[d[0]][d[1]] = q->coord[d[0]] = HGL_ENV_MAP;
			continue;
		}
		if (!strcmp(line, "lowp vec4 s1 = color0;")) { q->s[1].used = 1; q->s[1].how = HGL_ONE_COLOR; continue; }
		if (!strcmp(line, "lowp vec4 s2;") && q->dest != HGL_D_NONE) {
			if (!q->s[1].used || !NEXT("{") || !NEXT("lowp vec4 S = s1, D = d0;") || (k = read_blend(&p, line, sizeof(line), &q->least)) < 0 ||
			    strcmp(line, "s2 = R; s1 = d0;") || !NEXT("}")) return refuse(o, "blend function", line);
			q->blend = (uint8_t) k;
			q->over = q->s[2].used = 1;
			continue;
		}
		if (form(line, "lowp vec4 s#;", d) && d[0] < (int) HD2GL_UNITS) {          /* video: Y and CbCr in two textures */
			n = d[0];
			if (!NEXT("{") || !form(line_of(&p, line, sizeof(line)), "lowp vec3 y = vec3(t#.r, t#.ba), r;", d) || d[0] >= HGL_TEXTURES || d[1] >= HGL_TEXTURES ||
			    !q->t[d[0]].used || !q->t[d[1]].used) return refuse(o, "video", line);
			q->s[n].used = 1; q->s[n].how = HGL_YCBCR; q->s[n].a = (uint8_t) d[0]; q->s[n].b = (uint8_t) d[1];
			for (k = 0; k < 4; k++) {
				if (!form(line_of(&p, line, sizeof(line)), video[k], d) || d[0] >= (int) HD2GL_UNITS || (k && d[0] != q->s[n].matrix)) return refuse(o, "video", line);
				q->s[n].matrix = (uint8_t) d[0];
			}
			if (!same(line_of(&p, line, sizeof(line)), "s# = vec4(clamp(r, 0., 1.), 1.);", n) || !NEXT("}")) return refuse(o, "video", line);
			continue;
		}
		v = !strncmp(line, "mediump ", 8) ? line + 8 : !strncmp(line, "lowp ", 5) ? line + 5 : 0;
		if (v && (!strncmp(v, "vec4 s", 6) || !strncmp(v, "vec4 t", 6)) && strstr(v, "texture2D")) {
			int tc = form(v + 6, "# = texture2D(texture#, tc#_#);", d);
			if ((!tc && !form(v + 6, "# = texture2D(texture#, texcoord#_#);", d)) || d[0] >= (v[5] == 's' ? (int) HD2GL_UNITS : HGL_STRAIGHT) || d[1] >= HGL_TEXTURES ||
			    d[2] >= (int) HD2GL_UNITS || d[3] > 1 || (tc ? made[d[2]][d[3]] == HGL_UV : q->coord[d[2]] != HGL_UV)) return refuse(o, "texture", line);
			n = v[5] == 's' ? HGL_STRAIGHT + d[0] : d[0];
			q->t[n].used = 1; q->t[n].unit = (uint8_t) d[1]; q->t[n].image = (uint8_t) d[2]; q->t[n].sub = (uint8_t) d[3];
			if (v[5] == 's') { q->s[d[0]].used = 1; q->s[d[0]].how = HD2GL_TEXEL; q->s[d[0]].a = (uint8_t) n; }
			continue;
		}
		if (v && !strncmp(v, "vec4 s", 6) && v[6] >= '0' && v[6] < '0' + (int) HD2GL_UNITS && !strncmp(v + 7, " = ", 3) && line[len - 1] == ';') {
			int from = 0;
			n = v[6] - '0';
			snprintf(expr, sizeof(expr), "%.*s", (int) (strlen(v + 10) - 1), v + 10);
			for (k = 0; k < (int) (sizeof(swizzles) / sizeof(swizzles[0])); k++) {
				for (from = 0; from < HGL_TEXTURES && !same(expr, swizzles[k].text, from); from++) ;
				if (from < HGL_TEXTURES) break;
			}
			if (k == (int) (sizeof(swizzles) / sizeof(swizzles[0])) || (swizzles[k].swizzle != HD2GL_ZERO4 && !q->t[from].used)) return refuse(o, "texel", line);
			q->s[n].used = 1; q->s[n].how = swizzles[k].swizzle; q->s[n].a = (uint8_t) from;
			continue;
		}
		if (strncmp(line, "gl_FragData[0] = ", 17) || line[len - 1] != ';') return refuse(o, "fragment", line);
		snprintf(expr, sizeof(expr), "%.*s", (int) (len - 18), line + 17);
		for (k = 0; k < (int) (sizeof(expressions) / sizeof(expressions[0])); k++) if (!strcmp(expr, expressions[k].text)) {
			program = expressions[k].program;
			q->function = (uint8_t) program;
			need = 8 | ((1 << units[program]) - 1);
		}
		for (k = 0; k < (int) (sizeof(more) / sizeof(more[0])); k++) if (!strcmp(expr, more[k].text)) { q->function = more[k].function; need = 8 | more[k].needs; }
		if (!need) return refuse(o, "colour", line);
		for (n = 0; n < (int) HD2GL_UNITS; n++) if (need >> n & 1 && !q->s[n].used) return refuse(o, "a texture is missing", line);
	}
	if (!need) return refuse(o, "fragment", "no colour");
	if (q->function == 27) {
		if (!(p = strstr(text, "lowp vec4 blendLight(lowp vec4 D, lowp vec4 S) {\n"))) return refuse(o, "blendLight", "no function");
		p = strchr(p, '\n') + 1;
		if ((k = read_blend(&p, line, sizeof(line), &q->light_least)) < 0 || (k >= 0x10 && k <= 0x12) || strcmp(line, "R = min(R, D.a);") || !NEXT("return R;")) return refuse(o, "blendLight", line);
		q->light = (uint8_t) k;
	}
#undef NEXT
	/* Can the list say it? One texture per s#, read at its own place, and nothing of what is underneath */
	q->on = program < 0 || blend || q->over;
	for (n = 0; n < (int) HD2GL_UNITS; n++) if (need >> n & 1) {
		int how = q->s[n].how, a = q->s[n].a;
		if (how == HGL_ONE_COLOR || how == HGL_YCBCR) q->on = 1;
		/* vec4(0.) reads nothing, but the list wants the texture all the same */
		else if (how == HD2GL_ZERO4) q->on |= !q->t[n].used || q->t[n].unit != n;
		else if (a % HGL_STRAIGHT != n || q->t[a].unit != n || q->t[a].image != n || q->t[a].sub || q->coord[n]) q->on = 1;
		o->swizzle[n] = q->s[n].how;
	}
	if (q->on) snprintf(o->why, sizeof(o->why), "function %#x, blend function %#x: by the CPU", q->function, q->blend);
	else { memset(q, 0, sizeof(*q)); o->program = program; }
	return 1;
}

/* Fixed texts for the CPU only: gradients (with the usual vertex shader: 0), the search for edges, making larger */
static const struct { uint64_t vertex, fragment; uint8_t function; } alone[] = {
	{ 0, 0x56d9135d6796c7b1ull, HGL_F_GRADIENT }, { 0, 0x8489801f568fb65aull, HGL_F_RADIAL_GRADIENT },
	{ 0xb622d9646bf74959ull, 0xd618472ae82736f3ull, HGL_F_THRESHOLD }, { 0x42da5b3afe541b4bull, 0x845c44f7932f59d5ull, HGL_F_LANCZOS },
};

void hgl_recognise(const char *vertex, const char *fragment, struct hgl_shader_info *o)
{
	memset(o, 0, sizeof(*o));
	o->program = -1;
	if (!vertex || !fragment) { refuse(o, "program", "a shader is missing"); return; }
	{
		uint64_t v = sum_of(vertex), f = sum_of(fragment);
		unsigned i;
		for (i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++) if (fixed[i].vertex == v && fixed[i].fragment == f) {
			o->program = fixed[i].program;
			memcpy(o->tap, fixed[i].tap, sizeof(o->tap));
			return;
		}
		for (i = 0; i < sizeof(alone) / sizeof(alone[0]); i++) if (alone[i].fragment == f && (!alone[i].vertex || alone[i].vertex == v)) {
			if (!alone[i].vertex && !read_vertex(vertex, o)) return;
			o->special.on = o->special.t[0].used = 1;
			o->special.function = alone[i].function;
			o->special.blend = HGL_NO_BLEND;
			snprintf(o->why, sizeof(o->why), "function %#x: by the CPU", alone[i].function);
			return;
		}
	}
	if (!read_vertex(vertex, o) || !read_fragment(fragment, o)) o->special.on = 0;
}
