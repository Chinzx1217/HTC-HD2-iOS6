/* the few CoreGraphics calls of src/draw.c for the PC: each one prints a line, test/pages.py paints them */
#include <stdio.h>
#include <stdlib.h>
typedef float CGFloat;
typedef struct { CGFloat x, y; } CGPoint;
typedef void *CGContextRef, *CGColorSpaceRef;
typedef struct leo_gradient { int n; CGFloat c[32]; } *CGGradientRef;
enum { kCGLineCapButt, kCGLineCapRound, kCGLineJoinMiter = 0 };
#define P(...) ((void)c, (void)printf(__VA_ARGS__))
static inline void CGContextBeginPath(CGContextRef c) { P("begin\n"); }
static inline void CGContextMoveToPoint(CGContextRef c, float x, float y) { P("move %f %f\n", x, y); }
static inline void CGContextAddLineToPoint(CGContextRef c, float x, float y) { P("line %f %f\n", x, y); }
static inline void CGContextAddArc(CGContextRef c, float x, float y, float r, float a, float b, int cw) { P("arc %f %f %f %f %f %d\n", x, y, r, a, b, cw); }
static inline void CGContextClosePath(CGContextRef c) { P("close\n"); }
static inline void CGContextFillPath(CGContextRef c) { P("fill\n"); }
static inline void CGContextStrokePath(CGContextRef c) { P("stroke\n"); }
static inline void CGContextClip(CGContextRef c) { P("clip\n"); }
static inline void CGContextSaveGState(CGContextRef c) { P("save\n"); }
static inline void CGContextRestoreGState(CGContextRef c) { P("restore\n"); }
static inline void CGContextSetRGBFillColor(CGContextRef c, float r, float g, float b, float a) { P("fillcolor %f %f %f %f\n", r, g, b, a); }
static inline void CGContextSetRGBStrokeColor(CGContextRef c, float r, float g, float b, float a) { P("strokecolor %f %f %f %f\n", r, g, b, a); }
static inline void CGContextSetLineWidth(CGContextRef c, float w) { P("width %f\n", w); }
static inline void CGContextSetLineCap(CGContextRef c, int k) { P("cap %d\n", k); }
static inline void CGContextSetLineJoin(CGContextRef c, int k) { P("join %d\n", k); }
static inline CGColorSpaceRef CGColorSpaceCreateDeviceRGB(void) { return (void *)1; }
static inline void CGColorSpaceRelease(CGColorSpaceRef s) { (void)s; }
static inline CGGradientRef CGGradientCreateWithColorComponents(CGColorSpaceRef s, const CGFloat *v, const CGFloat *at, size_t n)
{
    CGGradientRef g = calloc(1, sizeof *g);
    (void)s, (void)at;
    g->n = (int)n;
    for (size_t i = 0; i < 4 * n; i++) g->c[i] = v[i];
    return g;
}
typedef struct { CGFloat width, height; } CGSize;
typedef const CGFloat *CGColorRef;
enum { kCGBlendModeSourceIn };
static inline CGColorRef CGColorCreate(CGColorSpaceRef s, const CGFloat *v) { (void)s; return v; }
static inline void CGColorRelease(CGColorRef k) { (void)k; }
static inline void CGContextSetShadowWithColor(CGContextRef c, CGSize o, float blur, CGColorRef k) { P("shadow %f %f %f %f\n", o.width, o.height, blur, k[3]); }
static inline void CGContextBeginTransparencyLayer(CGContextRef c, void *none) { (void)none; P("layer\n"); }
static inline void CGContextEndTransparencyLayer(CGContextRef c) { P("endlayer\n"); }
static inline void CGContextSetBlendMode(CGContextRef c, int m) { (void)m; P("sourcein\n"); }
static inline void CGGradientRelease(CGGradientRef g) { free(g); }
static inline void CGContextDrawLinearGradient(CGContextRef c, CGGradientRef g, CGPoint a, CGPoint b, int o)
{
    (void)a.x, (void)o;
    P("shade %f %f", a.y, b.y);
    for (int i = 0; i < 4 * g->n; i++) printf(" %f", g->c[i]);
    printf("\n");
}
