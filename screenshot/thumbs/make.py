"""make.py src | test | build     the graphics library with 16-bit pictures (thumbnails of Photos), from gpu-speed\\gl, which is only read.
src    engine, include, kernel, tools copied here and the edits put in
test   src, then test_thumbs.c and the library's own host tests on the PC (HOST_CC = gcc)
build  the unchanged source must first come out as the library in use (bb7dd817), then the new one -> out\\leo-gl. Idle; ends if out\\BUILD.lock is there."""
import ctypes
import hashlib
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
C = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(C))
G = W + r'\gpu-speed\gl'
KNOWN = 'bb7dd81770c163fa8fe943d59dfc13d507e4a3d3c4d7caec69c854e6c295f7aa'
CORE, IOS, H = r'\engine\hgl_core.c', r'\engine\gli_ios.c', r'\engine\hgl.h'
EDITS = [
    (CORE, 'uint32_t hgl_format(GLenum format, GLenum type)\n{\n\tint bytes = type == 0x1401 || type == 0x8367;\n',
     '''/* Thumbnails of Photos: 16 bit in a word, x 1, red 5, green 5, blue 5 (CGImage with kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder16Little).
 * QuartzCore hands exactly these over as GL_BGRA with GL_UNSIGNED_SHORT_5_5_5_1. They are kept as BGRA8, which everything here draws already.
 * Only with leo_thumbs=1 in the boot arguments (gli_ios.c); without it such a picture is refused as before and nothing is drawn. */
int hgl_thumbs;
static int short_pixels(GLenum format, GLenum type) { return hgl_thumbs && format == 0x80E1 && type == 0x8034; }

uint32_t hgl_format(GLenum format, GLenum type)
{
	int bytes = type == 0x1401 || type == 0x8367;
	if (short_pixels(format, type)) return HD2GL_BGRA8;
'''),
    (CORE, 'static void upload(hgl_context *c, struct hgl_image *i, GLint x, GLint y, GLsizei w, GLsizei h, const uint8_t *data)\n{\n'
           '\tunsigned pixel = hd2gl_pixel_bytes(i->format), line = (unsigned) w * pixel;\n',
     'static void upload(hgl_context *c, struct hgl_image *i, GLint x, GLint y, GLsizei w, GLsizei h, const uint8_t *data, int narrow)\n{\n'
     '\tunsigned pixel = hd2gl_pixel_bytes(i->format), line = (unsigned) w * (narrow ? 2 : pixel);\n'),
    (CORE, '\tfor (k = 0; k < h; k++) memcpy(i->base + i->offset + (size_t) (y + k) * i->stride + (unsigned) x * pixel, data + (size_t) k * row, line);\n',
     '''	for (k = 0; k < h; k++) {
		uint8_t *to = i->base + i->offset + (size_t) (y + k) * i->stride + (unsigned) x * pixel;
		const uint8_t *from = data + (size_t) k * row;
		GLsizei n;
		if (!narrow) { memcpy(to, from, line); continue; }
		for (n = 0; n < w; n++) {
			uint32_t v = from[2 * n] | (uint32_t) from[2 * n + 1] << 8, r = v >> 10 & 31, g = v >> 5 & 31, b = v & 31;
			((uint32_t *) (void *) to)[n] = 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
		}
	}
'''),
    (CORE, '\t\t\tif (data) upload(C, i, 0, 0, w, h, (const uint8_t *) data);\n\t\t\thgl_image_release',
     '\t\t\tif (data) upload(C, i, 0, 0, w, h, (const uint8_t *) data, short_pixels(format, type));\n\t\t\thgl_image_release'),
    (CORE, '\t\tif (data) upload(C, i, 0, 0, w, h, (const uint8_t *) data);\n\t\tset_image', '\t\tif (data) upload(C, i, 0, 0, w, h, (const uint8_t *) data, short_pixels(format, type));\n\t\tset_image'),
    (CORE, 'upload(C, t->image, x, y, w, h, (const uint8_t *) data);', 'upload(C, t->image, x, y, w, h, (const uint8_t *) data, short_pixels(format, type));'),
    (IOS, '\tif (!getenv("HD2_GL") || strcmp(getprogname(), "backboardd")) return;\n',
     '\tif (!getenv("HD2_GL") || strcmp(getprogname(), "backboardd")) return;\n\tthumbs_wanted();\n'),
]
WANTED = r'''
/* the whole word leo_thumbs=1 in the first 255 characters of the boot arguments */
extern int hgl_thumbs;
extern int sysctlbyname(const char *, void *, size_t *, void *, size_t);
static void thumbs_wanted(void)
{
	static const char word[] = "leo_thumbs=1";
	char line[257];
	size_t n = 256, i, k;
	if (sysctlbyname("kern.bootargs", line, &n, 0, 0) || !n || n > 256) return;
	line[n] = 0;
	for (i = 0; line[i]; i++) {
		if (i && line[i - 1] != ' ') continue;
		for (k = 0; word[k] && line[i + k] == word[k]; k++) ;
		if (!word[k] && (line[i + k] == ' ' || (!line[i + k] && i + k < 255))) hgl_thumbs = 1;
	}
	hgl_log("16-bit pictures (thumbnails): %s", hgl_thumbs ? "drawn" : "not drawn, leo_thumbs is not set");
}
'''


def copy():
    for d in ('engine', 'include', 'kernel', 'test', 'tools'):
        os.makedirs(C + '\\' + d, exist_ok=True)
        for n in os.listdir(G + '\\' + d):
            if os.path.isfile(G + '\\' + d + '\\' + n) and not (d == 'tools' and n != 'build_ios.py'):
                shutil.copyfile(G + '\\' + d + '\\' + n, C + '\\' + d + '\\' + n)


def edit():
    for name, a, b in EDITS:
        with open(C + name, 'rb') as f:
            t = f.read()
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = a.encode().replace(b'\n', eol), b.encode().replace(b'\n', eol)
        assert t.count(a) == 1, (name, t.count(a), a[:90])
        t = t.replace(a, b)
        if name == IOS:                     # the function goes in front of the one that calls it
            at = t.rindex(eol + b'{' + eol, 0, t.index(b'thumbs_wanted();'))
            at = t.rindex(eol, 0, at) + len(eol)
            while t[at:at + 2] == b'  ' or t[at:at + 1] == b'\t':
                at = t.rindex(eol, 0, at - len(eol)) + len(eol)
            before = t.rindex(eol, 0, at - len(eol)) + len(eol)
            if t[before:before + 13] == b'__attribute__':
                at = before
            t = t[:at] + WANTED.encode().replace(b'\n', eol) + eol + t[at:]
        with open(C + name, 'wb') as f:
            f.write(t)


def ios():
    r = subprocess.run([sys.executable, '-B', C + r'\tools\build_ios.py', '--test'], capture_output=True, text=True, errors='replace')
    if r.returncode:
        sys.exit(r.stdout[-1500:] + r.stderr[-2500:])
    with open(C + r'\out\ios\GLEngine-test', 'rb') as f:
        return f.read(), r.stdout


what = sys.argv[1] if len(sys.argv) == 2 else ''
if what not in ('src', 'test', 'build'):
    sys.exit(__doc__)
if what == 'build':
    if os.path.exists(W + r'\out\BUILD.lock'):
        sys.exit('out\\BUILD.lock is there')
    copy()
    b, _ = ios()
    if hashlib.sha256(b).hexdigest() != KNOWN:
        sys.exit('the unchanged source does not come out as bb7dd817 but ' + hashlib.sha256(b).hexdigest())
    print('unchanged source: bb7dd817, as known')
copy()
edit()
print('edits are in')
if what == 'build':
    b, text = ios()
    with open(C + r'\out\leo-gl', 'wb') as f:
        f.write(b)
    print(text[-900:])
    print(len(b), 'bytes', hashlib.sha256(b).hexdigest())
if what == 'test':
    cc = os.environ['HOST_CC']
    os.environ['PATH'] = os.path.dirname(cc) + ';' + os.environ['PATH']
    core = [C + '\\engine\\' + n for n in ('hgl_core.c', 'hgl_shader.c', 'hgl_soft.c', 'hgl_fast.c', 'hgl_align.c', 'hgl_guard.c', 'hgl_watch.c', 'hgl_cost.c')] + [C + r'\kernel\hd2gl_check.c']
    bad = 0
    for t in ('test_thumbs.c', r'test\host_test.c'):
        exe = C + r'\t.exe'
        r = subprocess.run([cc, '-std=gnu11', '-O1', '-w', '-static', '-I', C, C + '\\' + t, *core, '-o', exe, '-lm', '-lpthread'], capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr[:3000])
        r = subprocess.run([exe], capture_output=True, text=True, errors='replace')
        print('==', t, 'exit', r.returncode)
        print(r.stdout[-1500:])
        bad |= r.returncode
        os.remove(exe)
    sys.exit(bad)
