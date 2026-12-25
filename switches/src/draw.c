#include "draw.h"

#define PI 3.14159265f

/* the plate as high as the rotation button on the next page, the name as high as those under the icons */
void leo_place_button(float width, float height, int i, struct leo_rect *plate, struct leo_rect *text)
{
    float column = width / BUTTONS, left = 0;

    (void)height;
    if (column > 84) {          /* landscape: not torn apart */
        column = 84;
        left = (float)(int)((width - column * BUTTONS) / 2);
    }
    left += column * i;
    plate->w = PLATE_W;
    plate->h = PLATE_H;
    plate->x = (float)(int)(left + (column - PLATE_W + 1) / 2);
    plate->y = 16;
    text->x = left;
    text->y = 73;
    text->w = column;
    text->h = LABEL_H;
}

/* the sums of -[SBAirPlayBarView layoutSubviews], Apple's volume page */
void leo_place_slider(float width, float height, float slider_height, float sign_w, float sign_h, struct leo_rect *slider, struct leo_rect *sign)
{
    slider->x = 25;
    slider->w = width - 50;
    slider->h = slider_height;
    slider->y = (float)(int)((height - slider_height) * .5f);
    sign->w = sign_w;
    sign->h = sign_h;
    sign->x = (float)(int)(width / 2 - sign_w / 2);
    sign->y = (float)(int)(height * .75f - sign_h / 2);
}

/* The dots stand 4 apart, every second row moved by 2, a dark one and its light edge below. Column 8 is free of dots and of the arrow and has
 * the shade of its row. */
void leo_empty_plate(unsigned char *pixels, unsigned long row)
{
    int x, y, k;

    for (y = 9; y < 51; y++)
        for (x = 9; x < 52; x++) {
            unsigned char *p = pixels + (unsigned long)y * row + 4 * x, *plain = pixels + (unsigned long)y * row + 4 * 8;
            int dot = (x & 3) == ((y & 2) ? 1 : 3), part = !dot ? 256 : y & 1 ? 284 : 76;

            for (k = 0; k < 3; k++)
                p[k] = (unsigned char)(plain[k] * part >> 8);
            p[3] = 255;
        }
}

static void round_rect(CGContextRef c, float x, float y, float w, float h, float r)
{
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, x + r, y);
    CGContextAddArc(c, x + w - r, y + r, r, -PI / 2, 0, 0);
    CGContextAddArc(c, x + w - r, y + h - r, r, 0, PI / 2, 0);
    CGContextAddArc(c, x + r, y + h - r, r, PI / 2, PI, 0);
    CGContextAddArc(c, x + r, y + r, r, PI, PI * 1.5f, 0);
    CGContextClosePath(c);
}

/* from top to bottom over everything, as far as the clip goes; each colour is red, green, blue, alpha */
static void shade(CGContextRef c, float y0, float y1, const CGFloat *colors, int n)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGGradientRef g = rgb ? CGGradientCreateWithColorComponents(rgb, colors, 0, (size_t)n) : 0;
    CGPoint a, b;

    a.x = b.x = 0;
    a.y = y0;
    b.y = y1;
    if (g) {
        CGContextDrawLinearGradient(c, g, a, b, 3);
        CGGradientRelease(g);
    }
    if (rgb)
        CGColorSpaceRelease(rgb);
}

void leo_draw_plate(CGContextRef c)
{
    static const CGFloat edge[] = { .95f, .95f, .96f, 1, .62f, .62f, .64f, 1, .88f, .88f, .90f, 1 };
    static const CGFloat dark[] = { .53f, .53f, .54f, 1, .18f, .18f, .19f, 1 };
    int i;

    for (i = 0; i < 2; i++) {
        CGContextSaveGState(c);
        round_rect(c, i ? 4 : 1, i ? 3 : 0, i ? 51 : 57, i ? 51 : 57, i ? 6 : 9);
        CGContextClip(c);
        shade(c, 1, 57, i ? dark : edge, i ? 2 : 3);
        CGContextRestoreGState(c);
    }
}

/* ---- the signs */
static void arc(CGContextRef c, float x, float y, float r, float from, float to)
{
    CGContextBeginPath(c);
    CGContextAddArc(c, x, y, r, from, to, 0);
    CGContextStrokePath(c);
}

static void sign_wifi(CGContextRef c, float x, float y, float s)
{
    float foot = y + s * .37f;
    int i;

    CGContextSetLineCap(c, kCGLineCapButt);
    CGContextSetLineWidth(c, s * .125f);
    for (i = 1; i < 4; i++)
        arc(c, x, foot, s * .25f * i, -PI * .75f, -PI * .25f);
    CGContextBeginPath(c);
    CGContextAddArc(c, x, foot - s * .015f, s * .095f, 0, 2 * PI, 0);
    CGContextFillPath(c);
}

static void sign_bluetooth(CGContextRef c, float x, float y, float s)
{
    float w = s * .24f, h = s * .47f;

    CGContextSetLineWidth(c, s * .105f);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinMiter);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, x - w, y - h / 2);
    CGContextAddLineToPoint(c, x + w, y + h / 2);
    CGContextAddLineToPoint(c, x, y + h);
    CGContextAddLineToPoint(c, x, y - h);
    CGContextAddLineToPoint(c, x + w, y - h / 2);
    CGContextAddLineToPoint(c, x - w, y + h / 2);
    CGContextStrokePath(c);
}

static void sign_gps(CGContextRef c, float x, float y, float s)
{
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, x + s * .44f, y - s * .44f);
    CGContextAddLineToPoint(c, x + s * .04f, y + s * .46f);
    CGContextAddLineToPoint(c, x - s * .03f, y + s * .03f);
    CGContextAddLineToPoint(c, x - s * .46f, y - s * .04f);
    CGContextClosePath(c);
    CGContextFillPath(c);
}

/* these two only if Apple's pictures are not there */
static void sign_sun(CGContextRef c, float x, float y, float s)
{
    /* 0, 45, ... 315 degrees */
    static const float ray[8][2] = { { 1, 0 }, { .7071f, .7071f }, { 0, 1 }, { -.7071f, .7071f }, { -1, 0 }, { -.7071f, -.7071f }, { 0, -1 }, { .7071f, -.7071f } };
    int i;

    CGContextSetLineWidth(c, s * .085f);
    CGContextSetLineCap(c, kCGLineCapRound);
    arc(c, x, y, s * .18f, 0, 2 * PI);
    for (i = 0; i < 8; i++) {
        CGContextBeginPath(c);
        CGContextMoveToPoint(c, x + ray[i][0] * s * .34f, y + ray[i][1] * s * .34f);
        CGContextAddLineToPoint(c, x + ray[i][0] * s * .46f, y + ray[i][1] * s * .46f);
        CGContextStrokePath(c);
    }
}

static void sign_speaker(CGContextRef c, float x, float y, float s)
{
    int i;

    x -= s * .18f;
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, x - s * .30f, y - s * .13f);
    CGContextAddLineToPoint(c, x - s * .12f, y - s * .13f);
    CGContextAddLineToPoint(c, x + s * .10f, y - s * .35f);
    CGContextAddLineToPoint(c, x + s * .10f, y + s * .35f);
    CGContextAddLineToPoint(c, x - s * .12f, y + s * .13f);
    CGContextAddLineToPoint(c, x - s * .30f, y + s * .13f);
    CGContextClosePath(c);
    CGContextFillPath(c);
    CGContextSetLineWidth(c, s * .075f);
    CGContextSetLineCap(c, kCGLineCapRound);
    for (i = 0; i < 3; i++)
        arc(c, x + s * .10f, y, s * (.16f + .15f * i), -PI * .27f, PI * .27f);
}

void leo_draw_sign(CGContextRef c, int which, float x, float y, float s)
{
    CGContextSetRGBFillColor(c, 1, 1, 1, 1);
    CGContextSetRGBStrokeColor(c, 1, 1, 1, 1);
    switch (which) {
    case WIFI: sign_wifi(c, x, y, s); break;
    case BLUETOOTH: sign_bluetooth(c, x, y, s); break;
    case GPS: sign_gps(c, x, y, s); break;
    case BRIGHTNESS: sign_sun(c, x, y, s); break;
    default: sign_speaker(c, x, y, s); break;
    }
}

/* the light on the arrow of the rotation button: from above, dark around it */
void leo_metal_begin(CGContextRef c)
{
    static const CGFloat black[] = { 0, 0, 0, .85f };
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGColorRef k = rgb ? CGColorCreate(rgb, black) : 0;
    CGSize off;

    off.width = 0;
    off.height = 1;
    CGContextSaveGState(c);
    if (k) {
        CGContextSetShadowWithColor(c, off, 2, k);
        CGColorRelease(k);
    }
    if (rgb)
        CGColorSpaceRelease(rgb);
    CGContextBeginTransparencyLayer(c, 0);
}

void leo_metal_end(CGContextRef c, int blue)
{
    static const CGFloat silver[] = { .96f, .96f, .96f, 1, .73f, .73f, .74f, 1, .54f, .54f, .55f, 1 };
    static const CGFloat light[] = { .55f, .86f, 1, 1, .10f, .64f, 1, 1, .02f, .40f, .93f, 1 };

    CGContextSetBlendMode(c, kCGBlendModeSourceIn);
    shade(c, MIDDLE_Y - SIGN / 2, MIDDLE_Y + SIGN / 2, blue ? light : silver, 3);
    CGContextEndTransparencyLayer(c);
    CGContextRestoreGState(c);
}
