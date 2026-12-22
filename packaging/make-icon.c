/* make-icon.c - draws the Lite Music app icon as a 1024 px PNG.
 *
 * The mark is a glass play button on a deep indigo tile. Pink, electric blue
 * and cyan light wash the tile, and two bright orbit arcs wrap the button.
 * Built with CoreGraphics so the icon ships without extra tooling.
 *
 * Build and run:
 *   clang -framework CoreGraphics -framework ImageIO \
 *         -framework CoreFoundation packaging/make-icon.c -o /tmp/make-icon
 *   /tmp/make-icon packaging/icon-c.png
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

static void linear(CGContextRef ctx, CGPoint from, CGPoint to,
                   const CGFloat comps[8])
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGFloat locs[] = {0.0, 1.0};
    CGGradientRef g = CGGradientCreateWithColorComponents(rgb, comps, locs, 2);
    CGContextDrawLinearGradient(ctx, g, from, to,
                                kCGGradientDrawsBeforeStartLocation |
                                    kCGGradientDrawsAfterEndLocation);
    CGGradientRelease(g);
    CGColorSpaceRelease(rgb);
}

static void radial(CGContextRef ctx, CGPoint center, CGFloat radius,
                   const CGFloat comps[8])
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGFloat locs[] = {0.0, 0.55, 1.0};
    CGGradientRef g = CGGradientCreateWithColorComponents(rgb, comps, locs, 3);
    CGContextDrawRadialGradient(ctx, g, center, 0.0, center, radius,
                                kCGGradientDrawsAfterEndLocation);
    CGGradientRelease(g);
    CGColorSpaceRelease(rgb);
}

static void orbit_arc(CGContextRef ctx, CGFloat cx, CGFloat cy, CGFloat radius,
                      CGFloat start_deg, CGFloat end_deg, const CGFloat rgba[4],
                      CGFloat width)
{
    CGMutablePathRef arc = CGPathCreateMutable();
    CGPathAddArc(arc, NULL, cx, cy, radius, start_deg * (CGFloat)M_PI / 180.0,
                 end_deg * (CGFloat)M_PI / 180.0, false);
    CGContextAddPath(ctx, arc);
    CGContextSetRGBStrokeColor(ctx, rgba[0], rgba[1], rgba[2], rgba[3]);
    CGContextSetLineWidth(ctx, width);
    CGContextSetLineCap(ctx, kCGLineCapRound);
    CGContextStrokePath(ctx);
    CGPathRelease(arc);
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "packaging/icon-c.png";
    const int S = 1024;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        CGBitmapContextCreate(NULL, S, S, 8, S * 4, space,
                              kCGImageAlphaPremultipliedLast |
                                  kCGBitmapByteOrder32Big);
    CGImageRef image;
    CGImageDestinationRef dest;
    CFURLRef url;
    CGMutablePathRef path;

    if (ctx == NULL) {
        (void)fprintf(stderr, "icon: no bitmap context\n");
        return 1;
    }
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextClearRect(ctx, CGRectMake(0, 0, S, S));

    /* Tile: 100 px margin on Apple's 1024 grid, 185 px corner radius. */
    CGContextSaveGState(ctx);
    path = CGPathCreateMutable();
    CGPathAddRoundedRect(path, NULL, CGRectMake(100, 100, 824, 824), 185, 185);
    CGContextAddPath(ctx, path);
    CGContextClip(ctx);

    {
        const CGFloat comps[] = {
            0.090, 0.098, 0.290, 1.0, /* #17194A */
            0.035, 0.035, 0.105, 1.0  /* #09091B */
        };
        linear(ctx, CGPointMake(250, 900), CGPointMake(790, 120), comps);
    }

    /* Aurora wash: pink and amber on the left, blue and cyan on the right. */
    CGContextSetBlendMode(ctx, kCGBlendModeScreen);
    {
        const CGFloat warm[] = {
            1.000, 0.180, 0.380, 0.96, 1.000, 0.480, 0.220, 0.58,
            1.000, 0.480, 0.220, 0.0
        };
        const CGFloat blue[] = {
            0.120, 0.320, 1.000, 0.96, 0.050, 0.620, 1.000, 0.54,
            0.050, 0.620, 1.000, 0.0
        };
        const CGFloat cyan[] = {
            0.080, 0.900, 1.000, 0.86, 0.080, 0.760, 1.000, 0.40,
            0.080, 0.760, 1.000, 0.0
        };
        radial(ctx, CGPointMake(270, 800), 530, warm);
        radial(ctx, CGPointMake(805, 610), 490, blue);
        radial(ctx, CGPointMake(720, 190), 400, cyan);
    }
    CGContextSetBlendMode(ctx, kCGBlendModeNormal);

    /* A light top-left veil gives the tile a glassy depth. */
    {
        const CGFloat veil[] = {
            1.000, 1.000, 1.000, 0.17, 1.000, 1.000, 1.000, 0.0
        };
        linear(ctx, CGPointMake(240, 900), CGPointMake(650, 420), veil);
    }

    /* Quiet outer rings and two bright orbit arcs around the play button. */
    CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, 0.11);
    CGContextSetLineWidth(ctx, 5.0);
    CGContextStrokeEllipseInRect(ctx, CGRectMake(512 - 320, 512 - 320, 640, 640));
    CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, 0.07);
    CGContextSetLineWidth(ctx, 3.0);
    CGContextStrokeEllipseInRect(ctx, CGRectMake(512 - 286, 512 - 286, 572, 572));
    {
        const CGFloat hot[4] = {1.000, 0.430, 0.520, 0.96};
        const CGFloat cool[4] = {0.330, 0.850, 1.000, 0.96};
        const CGFloat amber[4] = {1.000, 0.700, 0.360, 0.96};
        orbit_arc(ctx, 512, 512, 250, 118, 224, hot, 16);
        orbit_arc(ctx, 512, 512, 250, 138, 198, amber, 7);
        orbit_arc(ctx, 512, 512, 250, -62, 44, cool, 16);
        orbit_arc(ctx, 512, 512, 250, -42, 18, cool, 7);
    }

    /* Glass disc under the play mark. */
    CGContextSaveGState(ctx);
    {
        const CGFloat glow[] = {
            0.000, 0.000, 0.000, 0.24, 0.000, 0.000, 0.000, 0.09,
            0.000, 0.000, 0.000, 0.0
        };
        radial(ctx, CGPointMake(512, 478), 258, glow);
    }
    {
        CGMutablePathRef disc = CGPathCreateMutable();
        CGPathAddEllipseInRect(disc, NULL, CGRectMake(512 - 184, 512 - 184, 368, 368));
        CGContextAddPath(ctx, disc);
        CGContextClip(ctx);
        {
            const CGFloat face[] = {
                1.000, 1.000, 1.000, 1.0, /* #FFFFFF */
                0.835, 0.905, 1.000, 1.0  /* #D5E7FF */
            };
            linear(ctx, CGPointMake(410, 690), CGPointMake(620, 330), face);
        }
        /* Top gloss. */
        {
            const CGFloat gloss[] = {
                1.000, 1.000, 1.000, 0.72, 1.000, 1.000, 1.000, 0.0
            };
            linear(ctx, CGPointMake(512, 696), CGPointMake(512, 510), gloss);
        }
        CGContextRestoreGState(ctx);
        CGPathRelease(disc);
    }
    CGContextSaveGState(ctx);
    CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, 0.72);
    CGContextSetLineWidth(ctx, 4.0);
    CGContextStrokeEllipseInRect(ctx, CGRectMake(512 - 184, 512 - 184, 368, 368));
    CGContextRestoreGState(ctx);

    /* Bold rounded play triangle. */
    {
        CGMutablePathRef tri = CGPathCreateMutable();
        CGPathMoveToPoint(tri, NULL, 456, 604);
        CGPathAddLineToPoint(tri, NULL, 456, 420);
        CGPathAddLineToPoint(tri, NULL, 628, 512);
        CGPathCloseSubpath(tri);
        CGContextAddPath(ctx, tri);
        CGContextSetRGBFillColor(ctx, 0.075, 0.065, 0.220, 1.0);
        CGContextFillPath(ctx);
        CGContextAddPath(ctx, tri);
        CGContextSetRGBStrokeColor(ctx, 0.075, 0.065, 0.220, 1.0);
        CGContextSetLineWidth(ctx, 38.0);
        CGContextSetLineJoin(ctx, kCGLineJoinRound);
        CGContextSetLineCap(ctx, kCGLineCapRound);
        CGContextStrokePath(ctx);
        CGPathRelease(tri);
    }

    /* A small hot coral spark gives the mark one sharp, warm accent. */
    {
        const CGFloat coral[] = {1.0, 0.44, 0.36, 1.0};
        radial(ctx, CGPointMake(704, 704), 46, (const CGFloat[]){
            1.0, 0.50, 0.40, 0.55, 1.0, 0.50, 0.40, 0.24,
            1.0, 0.50, 0.40, 0.0
        });
        CGContextSetRGBFillColor(ctx, coral[0], coral[1], coral[2], 1.0);
        CGContextFillEllipseInRect(ctx, CGRectMake(704 - 15, 704 - 15, 30, 30));
    }

    CGContextRestoreGState(ctx);

    /* Hairline along the tile edge catches the light. */
    CGContextSaveGState(ctx);
    path = CGPathCreateMutable();
    CGPathAddRoundedRect(path, NULL, CGRectMake(101.5, 101.5, 821, 821), 184,
                         184);
    CGContextAddPath(ctx, path);
    CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, 0.16);
    CGContextSetLineWidth(ctx, 1.5);
    CGContextStrokePath(ctx);
    CGContextRestoreGState(ctx);

    image = CGBitmapContextCreateImage(ctx);
    url = CFURLCreateFromFileSystemRepresentation(
        NULL, (const UInt8 *)out, (CFIndex)strlen(out), false);
    dest = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL);
    if (image == NULL || dest == NULL) {
        (void)fprintf(stderr, "icon: cannot write %s\n", out);
        return 1;
    }
    CGImageDestinationAddImage(dest, image, NULL);
    if (!CGImageDestinationFinalize(dest)) {
        (void)fprintf(stderr, "icon: finalize failed\n");
        return 1;
    }
    CFRelease(dest);
    CFRelease(url);
    CGImageRelease(image);
    CGContextRelease(ctx);
    CGColorSpaceRelease(space);
    return 0;
}
