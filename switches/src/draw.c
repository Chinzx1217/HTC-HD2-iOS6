#include "draw.h"

#define PI 3.14159265f

void leo_place_button(float width, float height, int i, struct leo_rect *plate, struct leo_rect *text)
{
    float column = width / BUTTONS, left = 0, top = (float)(int)((height - PLATE - 20) / 2) + 2;

    if (column > 84) {          /* landscape: not torn apart */
        column = 84;
        left = (width - column * BUTTONS) / 2;
    }
    left += column * i;
    plate->w = plate->h = PLATE;
    plate->x = (float)(int)(left + (column - PLATE) / 2);
    plate->y = top;
    text->x = left + 1;
    text->y = top + PLATE + 3;
    text->w = column - 2;
    text->h = 15;
}

void leo_place_slider(float width, float height, struct leo_slider_places *p)
{
    float w = width > 420 ? 420 : width, left = (width - w) / 2, mid = (float)(int)((height - 20) / 2) + 2;

    p->low.x = left + 12;
    p->high.x = left + w - 12 - SMALL;
    p->low.y = p->high.y = mid - SMALL / 2;
    p->low.w = p->low.h = p->high.w = p->high.h = SMALL;
    p->track.x = p->low.x + SMALL + 14;
    p->track.w = p->high.x - 14 - p->track.x;
    p->track.y = mid - TRACK / 2;
    p->track.h = TRACK;
    p->text.x = left;
    p->text.w = w;
    p->text.y = mid + PLATE / 2 + 3;
    p->text.h = 15;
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

static void gray(CGContextRef c, float g, float a) { CGContextSetRGBFillColor(c, g, g, g, a); }

/* fills the current path from top to bottom; each colour is red, green, blue, alpha */
static void shade(CGContextRef c, float y0, float y1, const CGFloat *colors, int n)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGGradientRef g = rgb ? CGGradientCreateWithColorComponents(rgb, colors, 0, (size_t)n) : 0;
    CGPoint a, b;

    a.x = b.x = 0;
    a.y = y0;
    b.y = y1;
    CGContextSaveGState(c);
    CGContextClip(c);
    if (g) {
        CGContextDrawLinearGradient(c, g, a, b, 3);
        CGGradientRelease(g);
    }
    CGContextRestoreGState(c);
    if (rgb)
        CGColorSpaceRelease(rgb);
}

/* ---- the signs, in a square of 1 around x, y (its middle) with side s */
static void arc(CGContextRef c, float x, float y, float r, float from, float to)
{
    CGContextBeginPath(c);
    CGContextAddArc(c, x, y, r, from, to, 0);
    CGContextStrokePath(c);
}

static void sign_wifi(CGContextRef c, float x, float y, float s)
{
    float foot = y + s * .34f;
    int i;

    CGContextSetLineCap(c, kCGLineCapButt);
    CGContextSetLineWidth(c, s * .105f);
    for (i = 1; i < 4; i++)
        arc(c, x, foot, s * .235f * i, -PI * .75f, -PI * .25f);
    CGContextBeginPath(c);
    CGContextAddArc(c, x, foot - s * .015f, s * .085f, 0, 2 * PI, 0);
    CGContextFillPath(c);
}

static void sign_bluetooth(CGContextRef c, float x, float y, float s)
{
    float w = s * .22f, h = s * .44f;

    CGContextSetLineWidth(c, s * .085f);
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
    CGContextMoveToPoint(c, x + s * .40f, y - s * .40f);
    CGContextAddLineToPoint(c, x + s * .04f, y + s * .42f);
    CGContextAddLineToPoint(c, x - s * .03f, y + s * .03f);
    CGContextAddLineToPoint(c, x - s * .42f, y - s * .04f);
    CGContextClosePath(c);
    CGContextFillPath(c);
}

static void sign_sun(CGContextRef c, float x, float y, float s, int high)
{
    /* 0, 45, ... 315 degrees */
    static const float ray[8][2] = { { 1, 0 }, { .7071f, .7071f }, { 0, 1 }, { -.7071f, .7071f }, { -1, 0 }, { -.7071f, -.7071f }, { 0, -1 }, { .7071f, -.7071f } };
    float r = high ? s * .19f : s * .15f, from = high ? s * .29f : s * .25f, to = high ? s * .44f : s * .31f;
    int i;

    CGContextBeginPath(c);
    CGContextAddArc(c, x, y, r, 0, 2 * PI, 0);
    CGContextFillPath(c);
    CGContextSetLineWidth(c, s * .085f);
    CGContextSetLineCap(c, kCGLineCapRound);
    for (i = 0; i < 8; i++) {
        CGContextBeginPath(c);
        CGContextMoveToPoint(c, x + ray[i][0] * from, y + ray[i][1] * from);
        CGContextAddLineToPoint(c, x + ray[i][0] * to, y + ray[i][1] * to);
        CGContextStrokePath(c);
    }
}

static void sign_speaker(CGContextRef c, float x, float y, float s, int waves)
{
    int i;

    x -= waves ? s * .16f : 0;
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, x - s * .28f, y - s * .13f);
    CGContextAddLineToPoint(c, x - s * .12f, y - s * .13f);
    CGContextAddLineToPoint(c, x + s * .10f, y - s * .33f);
    CGContextAddLineToPoint(c, x + s * .10f, y + s * .33f);
    CGContextAddLineToPoint(c, x - s * .12f, y + s * .13f);
    CGContextAddLineToPoint(c, x - s * .28f, y + s * .13f);
    CGContextClosePath(c);
    CGContextFillPath(c);
    CGContextSetLineWidth(c, s * .075f);
    CGContextSetLineCap(c, kCGLineCapRound);
    for (i = 0; i < waves; i++)
        arc(c, x + s * .10f, y, s * (.14f + .135f * i), -PI * .27f, PI * .27f);
}

static void sign(CGContextRef c, int which, float x, float y, float s, int high)
{
    switch (which) {
    case WIFI: sign_wifi(c, x, y, s); break;
    case BLUETOOTH: sign_bluetooth(c, x, y, s); break;
    case GPS: sign_gps(c, x, y, s); break;
    case BRIGHTNESS: sign_sun(c, x, y, s, high); break;
    default: sign_speaker(c, x, y, s, high ? 3 : 0); break;
    }
}

static void color(CGContextRef c, float g, float a)
{
    CGContextSetRGBFillColor(c, g, g, g, a);
    CGContextSetRGBStrokeColor(c, g, g, g, a);
}

void leo_draw_button(CGContextRef c, int which, int plate)
{
    static const CGFloat blue[] = { .36f, .66f, .97f, 1, .10f, .44f, .90f, 1, .03f, .30f, .76f, 1, .13f, .50f, .95f, 1 };
    static const CGFloat dark[] = { .40f, .41f, .43f, 1, .25f, .26f, .28f, 1, .17f, .18f, .19f, 1, .24f, .25f, .27f, 1 };
    static const CGFloat gloss[] = { 1, 1, 1, .30f, 1, 1, 1, .07f };
    float s = PLATE, m = s / 2;

    /* shadow, edge, plate, the light from above */
    gray(c, 0, .45f);
    round_rect(c, 1, 2, s - 2, s - 2, 10);
    CGContextFillPath(c);
    gray(c, .04f, 1);
    round_rect(c, 1, 1, s - 2, s - 3, 10);
    CGContextFillPath(c);
    round_rect(c, 2, 2, s - 4, s - 5, 9);
    shade(c, 2, s - 3, plate == PLATE_ON ? blue : dark, 4);
    CGContextSaveGState(c);
    round_rect(c, 2, 2, s - 4, s - 5, 9);
    CGContextClip(c);
    CGContextBeginPath(c);
    CGContextAddArc(c, m, -s * 1.02f, s * 1.5f, 0, 2 * PI, 0);
    shade(c, 2, s * .48f, gloss, 2);
    CGContextRestoreGState(c);

    if (plate == PLATE_WAIT)
        return;
    color(c, 0, .55f);
    sign(c, which, m, m - 1.5f, s * .62f, 1);
    color(c, 1, plate == PLATE_OFF ? .42f : 1);
    sign(c, which, m, m - .5f, s * .62f, 1);
}

void leo_draw_sign(CGContextRef c, int which, int high)
{
    color(c, 0, .6f);
    sign(c, which, SMALL / 2, SMALL / 2 - 1, SMALL * .95f, high);
    color(c, .80f, 1);
    sign(c, which, SMALL / 2, SMALL / 2, SMALL * .95f, high);
}

void leo_draw_track(CGContextRef c, int filled)
{
    static const CGFloat blue[] = { .09f, .32f, .70f, 1, .16f, .48f, .90f, 1, .45f, .72f, .98f, 1 };
    static const CGFloat dark[] = { .03f, .03f, .035f, 1, .13f, .13f, .14f, 1, .25f, .26f, .27f, 1 };
    float r = TRACK / 2;

    gray(c, 1, .16f);           /* the light on the lower edge */
    round_rect(c, 0, 1, TRACK_W, TRACK - 1, r - .5f);
    CGContextFillPath(c);
    gray(c, 0, .9f);
    round_rect(c, 0, 0, TRACK_W, TRACK - 1, r - .5f);
    CGContextFillPath(c);
    round_rect(c, 1, 1, TRACK_W - 2, TRACK - 3, r - 1.5f);
    shade(c, 1, TRACK - 2, filled ? blue : dark, 3);
}

void leo_draw_knob(CGContextRef c)
{
    static const CGFloat edge[] = { .52f, .53f, .55f, 1, .30f, .31f, .33f, 1 };
    static const CGFloat face[] = { 1, 1, 1, 1, .88f, .89f, .90f, 1, .70f, .71f, .73f, 1 };
    float m = KNOB / 2, r = m - 3;
    int i;

    for (i = 3; i > 0; i--) {
        gray(c, 0, .16f);
        CGContextBeginPath(c);
        CGContextAddArc(c, m, m + 1, r - 1 + i, 0, 2 * PI, 0);
        CGContextFillPath(c);
    }
    CGContextBeginPath(c);
    CGContextAddArc(c, m, m, r, 0, 2 * PI, 0);
    shade(c, m - r, m + r, edge, 2);
    CGContextBeginPath(c);
    CGContextAddArc(c, m, m, r - 1, 0, 2 * PI, 0);
    shade(c, m - r, m + r, face, 3);
}
