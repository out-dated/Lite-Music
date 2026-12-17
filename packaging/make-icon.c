/* make-icon.c - draws the Lite Music app icon as a 1024 px PNG.
 *
 * The mark is deliberately quiet: one warm off-white note on a deep,
 * slightly warm graphite tile, with a restrained amber bloom behind it.
 * Built with CoreGraphics so the icon ships without any extra tooling.
 *
 * Build and run:
 *   clang -framework CoreGraphics -framework ImageIO \
 *         -framework CoreFoundation packaging/make-icon.c -o /tmp/make-icon
 *   /tmp/make-icon packaging/icon-c.png
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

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
            0.153, 0.129, 0.110, 1.0, /* #27211C */
            0.043, 0.039, 0.035, 1.0  /* #0B0A09 */
        };
        linear(ctx, CGPointMake(160, 900), CGPointMake(900, 120), comps);
    }

    /* A low amber bloom, low enough to read as warmth, not glow. */
    {
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        CGFloat comps[] = {
            0.910, 0.698, 0.416, 0.26, /* #E8B26A */
            0.910, 0.698, 0.416, 0.0
        };
        CGFloat locs[] = {0.0, 1.0};
        CGGradientRef g =
            CGGradientCreateWithColorComponents(rgb, comps, locs, 2);
        CGContextDrawRadialGradient(ctx, g, CGPointMake(512, 470), 20,
                                    CGPointMake(512, 470), 520,
                                    kCGGradientDrawsAfterEndLocation);
        CGGradientRelease(g);
        CGColorSpaceRelease(rgb);
    }
    CGContextRestoreGState(ctx);

    /* A 1 px inner hairline catches the light along the top edge. */
    CGContextSaveGState(ctx);
    path = CGPathCreateMutable();
    CGPathAddRoundedRect(path, NULL, CGRectMake(101.5, 101.5, 821, 821), 184,
                         184);
    CGContextAddPath(ctx, path);
    CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, 0.10);
    CGContextSetLineWidth(ctx, 1.5);
    CGContextStrokePath(ctx);
    CGContextRestoreGState(ctx);

    /* Note head: a tilted ellipse, solid cream. */
    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, 420, 600);
    CGContextRotateCTM(ctx, -0.28);
    CGContextSetRGBFillColor(ctx, 0.945, 0.918, 0.878, 1.0); /* #F1EAE0 */
    CGContextFillEllipseInRect(ctx, CGRectMake(-122, -92, 244, 184));
    CGContextRestoreGState(ctx);

    /* Stem. */
    {
        CGMutablePathRef stem = CGPathCreateMutable();
        CGPathMoveToPoint(stem, NULL, 526, 600);
        CGPathAddLineToPoint(stem, NULL, 526, 850);
        CGPathAddLineToPoint(stem, NULL, 566, 850);
        CGPathAddLineToPoint(stem, NULL, 566, 600);
        CGPathCloseSubpath(stem);
        CGContextAddPath(ctx, stem);
        CGContextSetRGBFillColor(ctx, 0.945, 0.918, 0.878, 1.0);
        CGContextFillPath(ctx);
        CGPathRelease(stem);
    }

    /* Flag: one confident curve, stroked with a round cap. */
    {
        CGMutablePathRef flag = CGPathCreateMutable();
        CGPathMoveToPoint(flag, NULL, 548, 850);
        CGPathAddCurveToPoint(flag, NULL, 700, 858, 756, 800, 740, 728);
        CGPathAddCurveToPoint(flag, NULL, 732, 694, 700, 672, 672, 670);
        CGContextAddPath(ctx, flag);
        CGContextSetRGBStrokeColor(ctx, 0.945, 0.918, 0.878, 1.0);
        CGContextSetLineWidth(ctx, 44);
        CGContextSetLineCap(ctx, kCGLineCapRound);
        CGContextStrokePath(ctx);
        CGPathRelease(flag);
    }

    /* A small amber counterpoint at the head, like a play button at rest. */
    CGContextSetRGBFillColor(ctx, 0.910, 0.698, 0.416, 1.0);
    CGContextFillEllipseInRect(ctx, CGRectMake(494, 674, 44, 44));

    /* The tile's own bottom-edge shade adds weight without a drop shadow. */
    CGContextSaveGState(ctx);
    path = CGPathCreateMutable();
    CGPathAddRoundedRect(path, NULL, CGRectMake(100, 100, 824, 824), 185, 185);
    CGContextAddPath(ctx, path);
    CGContextClip(ctx);
    {
        const CGFloat comps[] = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.22};
        linear(ctx, CGPointMake(512, 420), CGPointMake(512, 100), comps);
    }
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
