// Turns the pictures of a folder into files the graphics chip reads as they
// are, a quarter of the size: color as BC7 (mode 6), normals as BC5.
//   comprimir <folder>      writes <name>.tex beside each picture
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#include <math.h>
typedef unsigned char u8;
static const int W4[16] = {0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64};

static void bits (u8* o, int* at, unsigned v, int n) { for (int i=0 ; i<n ; i++, (*at)++) if (v>>i&1) o[*at>>3] |= 1<<(*at&7); }

static float pick (const float px[16][3], const int e[2][3], int* ix)
{
    float pal[16][3], sum = 0;
    for (int i=0 ; i<16 ; i++) for (int c=0 ; c<3 ; c++) pal[i][c] = ((64-W4[i])*e[0][c]+W4[i]*e[1][c]+32)>>6;
    for (int p=0 ; p<16 ; p++)
    {
	float best = 1e9f;
	for (int i=0 ; i<16 ; i++)
	{
	    float a = px[p][0]-pal[i][0], b = px[p][1]-pal[i][1], c = px[p][2]-pal[i][2], d = a*a+b*b+c*c;
	    if (d < best) { best = d; ix[p] = i; }
	}
	sum += best;
    }
    return sum;
}
static int q8 (float v) { int k = (int)lrintf ((v-1)/2); return (k < 0 ? 0 : k > 127 ? 127 : k)*2+1; }	// seven bits and a one

static void bc7 (const float px[16][3], u8* out)
{
    float m[3] = {0}, C[6] = {0}, v[3] = {1,1,1}, lo = 1e9f, hi = -1e9f;
    for (int p=0 ; p<16 ; p++) for (int c=0 ; c<3 ; c++) m[c] += px[p][c]/16;
    for (int p=0 ; p<16 ; p++)
    {
	float a = px[p][0]-m[0], b = px[p][1]-m[1], c = px[p][2]-m[2];
	C[0] += a*a; C[1] += a*b; C[2] += a*c; C[3] += b*b; C[4] += b*c; C[5] += c*c;
    }
    for (int k=0 ; k<8 ; k++)
    {
	float a = C[0]*v[0]+C[1]*v[1]+C[2]*v[2], b = C[1]*v[0]+C[3]*v[1]+C[4]*v[2], c = C[2]*v[0]+C[4]*v[1]+C[5]*v[2], l = sqrtf (a*a+b*b+c*c);
	if (l < 1e-6f) break;
	v[0] = a/l; v[1] = b/l; v[2] = c/l;
    }
    float l = sqrtf (v[0]*v[0]+v[1]*v[1]+v[2]*v[2]); for (int c=0 ; c<3 ; c++) v[c] /= l;
    for (int p=0 ; p<16 ; p++) { float t = 0; for (int c=0 ; c<3 ; c++) t += (px[p][c]-m[c])*v[c]; if (t < lo) lo = t; if (t > hi) hi = t; }
    int e[2][3], ix[16], be[2][3], bx[16]; float err = 1e12f;
    for (int c=0 ; c<3 ; c++) { e[0][c] = q8 (m[c]+v[c]*lo); e[1][c] = q8 (m[c]+v[c]*hi); }
    for (int k=0 ; k<3 ; k++)
    {
	float d = pick (px, e, ix);
	if (d >= err) break;
	err = d; memcpy (be, e, sizeof(e)); memcpy (bx, ix, sizeof(ix));
	float aa = 0, ab = 0, bb = 0, x[3] = {0}, y[3] = {0};		// best ends for these steps
	for (int p=0 ; p<16 ; p++)
	{
	    float t = W4[ix[p]]/64.f, s = 1-t;
	    aa += s*s; ab += s*t; bb += t*t;
	    for (int c=0 ; c<3 ; c++) { x[c] += s*px[p][c]; y[c] += t*px[p][c]; }
	}
	float det = aa*bb-ab*ab;
	if (fabsf (det) < 1e-4f) break;
	for (int c=0 ; c<3 ; c++) { e[0][c] = q8 ((x[c]*bb-y[c]*ab)/det); e[1][c] = q8 ((y[c]*aa-x[c]*ab)/det); }
    }
    if (bx[0] > 7) { for (int c=0 ; c<3 ; c++) { int t = be[0][c]; be[0][c] = be[1][c]; be[1][c] = t; } for (int p=0 ; p<16 ; p++) bx[p] = 15-bx[p]; }
    int at = 0;
    memset (out, 0, 16);
    bits (out, &at, 64, 7);
    for (int c=0 ; c<3 ; c++) { bits (out, &at, be[0][c]>>1, 7); bits (out, &at, be[1][c]>>1, 7); }
    bits (out, &at, 127, 7); bits (out, &at, 127, 7); bits (out, &at, 3, 2);
    for (int p=0 ; p<16 ; p++) bits (out, &at, bx[p], p ? 4 : 3);
}
static void bc4 (const float px[16][3], int c, u8* out)
{
    float lo = 255, hi = 0; int at = 16;
    for (int p=0 ; p<16 ; p++) { lo = fminf (lo, px[p][c]); hi = fmaxf (hi, px[p][c]); }
    int a = lrintf (hi), b = lrintf (lo);
    if (a == b) { if (a < 255) a++; else b--; }
    memset (out, 0, 8); out[0] = a; out[1] = b;
    for (int p=0 ; p<16 ; p++)
    {
	int k = lrintf ((a-px[p][c])*7/(a-b)); k = k < 0 ? 0 : k > 7 ? 7 : k;	// 0 is a, 7 is b
	bits (out, &at, k == 0 ? 0 : k == 7 ? 1 : k+1, 3);
    }
}
static u8* decode (NSString* f, int* W, int* H)
{
    CGImageSourceRef s = CGImageSourceCreateWithURL ((__bridge CFURLRef)[NSURL fileURLWithPath:f], NULL);
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex (s, 0, NULL) : NULL;
    if (s) CFRelease (s);
    if (!im) return NULL;
    int w = *W = (int)CGImageGetWidth (im), h = *H = (int)CGImageGetHeight (im);
    CGColorSpaceRef sp = CGColorSpaceCreateDeviceRGB (), own = CGImageGetColorSpace (im);
    u8* p = calloc (w*h, 4);
    CGContextRef c = CGBitmapContextCreate (p, w, h, 8, w*4, own && CGColorSpaceGetModel (own) == kCGColorSpaceModelRGB ? own : sp, (CGBitmapInfo)kCGImageAlphaNoneSkipLast);
    CGContextDrawImage (c, CGRectMake (0,0,w,h), im);
    CGContextRelease (c); CGColorSpaceRelease (sp); CGImageRelease (im);
    return p;
}
int main (int n, char** v) { @autoreleasepool {
    NSString* dir = @(v[1]);
    NSArray* all = [[NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil] sortedArrayUsingSelector:@selector(compare:)];
    long total = 0; int count = 0;
    for (NSString* f in all) @autoreleasepool {
	if (![@[@"jpg", @"png"] containsObject:f.pathExtension]) continue;
	NSString* name = f.stringByDeletingPathExtension;
	BOOL mat = [name hasPrefix:@"mat_"];
	if (mat && ![name hasSuffix:@"_c"]) continue;		// their relief keeps four separate values
	int w, h; u8* p = decode ([dir stringByAppendingPathComponent:f], &w, &h);
	if (!p) { printf ("no puedo leer %s\n", f.UTF8String); return 1; }
	BOOL normal = [name hasSuffix:@"_n"], color = !normal && ![name hasSuffix:@"_s"] && ![name hasSuffix:@"_orm"];
	float* q = malloc (w*h*12);
	for (int i=0 ; i<w*h ; i++) for (int c=0 ; c<3 ; c++) q[i*3+c] = p[i*4+c];
	free (p);
	int mips = 1; while ((w>w>>mips) && ((w>>mips) || (h>>mips))) mips++;
	int head[8] = { 0x31584554, normal ? 5 : 7, w, h, mips };
	NSMutableData* out = [NSMutableData dataWithBytes:head length:32];
	for (int k=0 ; k<mips ; k++)
	{
	    int bw = (w+3)/4, bh = (h+3)/4;
	    NSMutableData* lev = [NSMutableData dataWithLength:bw*bh*16];
	    u8* o = lev.mutableBytes; const float* Q = q; int cw = w, ch = h;
	    dispatch_apply (bh, DISPATCH_APPLY_AUTO, ^(size_t y) {
		for (int x=0 ; x<bw ; x++)
		{
		    float px[16][3];
		    for (int i=0 ; i<16 ; i++) memcpy (px[i], Q+(MIN ((int)y*4+i/4, ch-1)*cw+MIN (x*4+i%4, cw-1))*3, 12);
		    u8* b = o+(y*bw+x)*16;
		    if (normal) { bc4 (px, 0, b); bc4 (px, 1, b+8); } else bc7 (px, b);
		}
	    });
	    [out appendData:lev];
	    int nw = MAX (w/2, 1), nh = MAX (h/2, 1);
	    float* r = malloc (nw*nh*12);
	    for (int y=0 ; y<nh ; y++) for (int x=0 ; x<nw ; x++) for (int c=0 ; c<3 ; c++)
	    {
		float s = 0;
		for (int i=0 ; i<4 ; i++) { float t = q[(MIN (y*2+i/2, h-1)*w+MIN (x*2+i%2, w-1))*3+c]; s += color ? powf (t/255, 2.2f) : t; }
		r[(y*nw+x)*3+c] = color ? 255*powf (s/4, 1/2.2f) : s/4;
	    }
	    free (q); q = r; w = nw; h = nh;
	}
	free (q);
	[out writeToFile:[dir stringByAppendingPathComponent:[name stringByAppendingString:@".tex"]] atomically:YES];
	total += out.length; count++;
    }
    printf ("%d imagenes, %ld MB\n", count, total>>20);
} return 0; }
