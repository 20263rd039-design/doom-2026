#include <malloc/malloc.h>
#include <sys/mman.h>
// Metal side of the modern renderer: materials, passes and status display.
#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#import <QuartzCore/QuartzCore.h>
#include "mac_hd.h"
#include "hd.h"

__asm__(".const_data\n.globl _hd_source\n_hd_source:\n.incbin \"build/hd_source.metal\"\n.byte 0\n.text\n");
extern const char hd_source[];

#define NF 3
static id<MTLDevice>		device;
static id<MTLCommandQueue>	queue;
static id<MTLRenderPipelineState> pg, pholes, pglow, pmodel, pghost, pmshadow, pblob, pshadow, plight, pvol, pcomp, ppart, ptaa, pbright, pfinal;
static id<MTLDepthStencilState>	dgreater, dtest, dless;
static void makedetail (void);
static int loadphotos (void);
static int photos;
static id<MTLTexture>		ga, gn, gm, gd, lit, comp, vol, hist[2], bloom, glowtex, sunmap, rowtex[NF], overtex[NF], hudtex;
static id<MTLBuffer>		vb[NF], ib[NF], pb[NF], tilebuf[NF], bonebuf[NF];
static __strong id<MTLTexture>*	alb;
static __strong id<MTLTexture>*	nrm;
static hdmaterial_t*		mats;
static int			nmats, rw, rh, slot, histn, histok, overw, overh;
static hdscene_t		scene;
static int			hasscene;
static float4x4			prevvp;
static double			start;
static unsigned			frame;
static dispatch_semaphore_t	sem;
float				hd_scale = 0.6f;
double				hd_gpums;

static id<MTLRenderPipelineState>
makepipe (id<MTLLibrary> lib, NSString* v, NSString* f, NSArray* formats, BOOL depth, int blend)
{
    MTLRenderPipelineDescriptor* d = [MTLRenderPipelineDescriptor new];
    NSError* err = nil;

    d.vertexFunction = [lib newFunctionWithName:v];
    if (f) d.fragmentFunction = [lib newFunctionWithName:f];
    for (NSUInteger i=0 ; i<formats.count ; i++)
    {
	d.colorAttachments[i].pixelFormat = [formats[i] unsignedIntegerValue];
	if (blend == 1)		// darken the first target only
	{
	    if (i) d.colorAttachments[i].writeMask = MTLColorWriteMaskNone;
	    else d.colorAttachments[i].writeMask = MTLColorWriteMaskRed|MTLColorWriteMaskGreen|MTLColorWriteMaskBlue;
	    d.colorAttachments[i].blendingEnabled = i == 0;
	    d.colorAttachments[i].sourceRGBBlendFactor = MTLBlendFactorZero;
	    d.colorAttachments[i].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
	}
	if (blend == 2)
	{
	    d.colorAttachments[i].blendingEnabled = YES;
	    d.colorAttachments[i].sourceRGBBlendFactor = MTLBlendFactorOne;
	    d.colorAttachments[i].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
	}
    }
    if (depth)
	d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
    id<MTLRenderPipelineState> p = [device newRenderPipelineStateWithDescriptor:d error:&err];
    if (!p)
    {
	fprintf (stderr, "\nMetal %s: %s\n", f.UTF8String, err.localizedDescription.UTF8String);
	exit (1);
    }
    return p;
}

static id<MTLDepthStencilState> depthstate (MTLCompareFunction c, BOOL w)
{
    MTLDepthStencilDescriptor* d = [MTLDepthStencilDescriptor new];
    d.depthCompareFunction = c;
    d.depthWriteEnabled = w;
    return [device newDepthStencilStateWithDescriptor:d];
}

static id<MTLTexture> target (MTLPixelFormat f, int w, int h, int mips)
{
    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f
	width:w height:h mipmapped:mips > 1];
    if (mips > 1) d.mipmapLevelCount = mips;
    d.usage = MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModePrivate;
    return [device newTextureWithDescriptor:d];
}

static id<MTLTexture> shared (MTLPixelFormat f, int w, int h)
{
    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f
	width:w height:h mipmapped:NO];
    d.usage = MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModeShared;
    return [device newTextureWithDescriptor:d];
}

#define RGBA8 MTLPixelFormatRGBA8Unorm
#define HDR MTLPixelFormatRGBA16Float

void HD_Setup (id<MTLDevice> dev, id<MTLCommandQueue> q)
{
    NSError* err = nil;
    NSArray* g;
    MTLCompileOptions* o = [MTLCompileOptions new];

    device = dev;
    queue = q;
    id<MTLLibrary> lib = [device newLibraryWithSource:@(hd_source) options:o error:&err];
    if (!lib)
    {
	fprintf (stderr, "\nMetal: %s\n", err.localizedDescription.UTF8String);
	exit (1);
    }
    g = @[@(MTLPixelFormatRGBA8Unorm_sRGB), @(HDR), @(RGBA8)];
    pg = makepipe (lib, @"gvert", @"gsolid", g, YES, 0);
    pholes = makepipe (lib, @"gvert", @"gholes", g, YES, 0);
    pglow = makepipe (lib, @"fsvert", @"glowfrag", @[@(HDR)], NO, 0);
    pmodel = makepipe (lib, @"mvert", @"mfrag", g, YES, 0);
    pghost = makepipe (lib, @"mvert", @"mghost", g, YES, 0);
    pmshadow = makepipe (lib, @"msvert", nil, @[], YES, 0);
    pblob = makepipe (lib, @"gvert", @"blobfrag", g, YES, 1);
    pshadow = makepipe (lib, @"svert", @"sfrag", @[], YES, 0);
    plight = makepipe (lib, @"fsvert", @"lightfrag", @[@(HDR)], NO, 0);
    pvol = makepipe (lib, @"fsvert", @"volfrag", @[@(HDR)], NO, 0);
    pcomp = makepipe (lib, @"fsvert", @"compfrag", @[@(HDR)], NO, 0);
    ppart = makepipe (lib, @"pvert", @"pfrag", @[@(HDR)], NO, 2);
    ptaa = makepipe (lib, @"fsvert", @"taafrag", @[@(HDR)], NO, 0);
    pbright = makepipe (lib, @"fsvert", @"brightfrag", @[@(HDR)], NO, 0);
    pfinal = makepipe (lib, @"fsvert", @"finalfrag", @[@(MTLPixelFormatBGRA8Unorm)], NO, 0);
    dgreater = depthstate (MTLCompareFunctionGreater, YES);
    dtest = depthstate (MTLCompareFunctionGreaterEqual, NO);
    dless = depthstate (MTLCompareFunctionLess, YES);
    sunmap = target (MTLPixelFormatDepth32Float, 2048, 2048, 1);
    for (int i=0 ; i<NF ; i++)
	rowtex[i] = shared (MTLPixelFormatR32Float, HD_SHADOWBINS, HD_MAXLIGHTS);
    HD_ModelSetup (dev, q);
    makedetail ();
    photos = loadphotos ();
    sem = dispatch_semaphore_create (NF);
    start = CACurrentMediaTime ();
    lit = comp = bloom = target (HDR, 4, 4, 1);
    hudtex = shared (MTLPixelFormatBGRA8Unorm, 4, 4);
}

// Tiling fine structure for each kind of material: normal and height.
static id<MTLTexture>	detail;
static float cell (int x, int y, int px, int py, int s)
{
    unsigned h = (unsigned)(x%px)*374761393u+(unsigned)(y%py)*668265263u+s*2246822519u;
    h = (h^(h>>13))*1274126177u;
    return ((h^(h>>16))&65535)/65535.0f;
}
static float tnoise (float x, float y, int px, int py, int s)
{
    int ix = (int)x, iy = (int)y;
    float fx = x-ix, fy = y-iy;
    fx = fx*fx*(3-2*fx); fy = fy*fy*(3-2*fy);
    float a = cell (ix,iy,px,py,s), b = cell (ix+1,iy,px,py,s), c = cell (ix,iy+1,px,py,s), d = cell (ix+1,iy+1,px,py,s);
    return a+(b-a)*fx+(c-a)*fy+(a-b-c+d)*fx*fy;
}
static float tfbm (float u, float v, int px, int py, int oct, int s)
{
    float r = 0, a = 0.5f, n = 0;
    for (int i=0 ; i<oct ; i++) { r += a*tnoise (u*px, v*py, px, py, s+i); n += a; a *= 0.5f; px *= 2; py *= 2; }
    return r/n;
}
static void makedetail (void)
{
    enum { D = 512 };
    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:RGBA8 width:D height:D mipmapped:YES];
    d.textureType = MTLTextureType2DArray;
    d.arrayLength = 4;
    d.usage = MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModeShared;
    detail = [device newTextureWithDescriptor:d];
    dispatch_apply (4, DISPATCH_APPLY_AUTO, ^(size_t k)
    {
	float* h = malloc (D*D*4);
	unsigned char* o = malloc (D*D*4);
	for (int y=0 ; y<D ; y++)
	    for (int x=0 ; x<D ; x++)
	    {
		float u = x/(float)D, v = y/(float)D, r;
		if (k == K_METAL)
		{
		    float sc = tnoise (u*7, v*190, 7, 190, 50);
		    r = 0.45f*tfbm (u, v, 14, 200, 2, 1)+0.55f*tfbm (u, v, 24, 24, 4, 9);
		    if (sc > 0.95f) r -= (sc-0.95f)*6;
		}
		else if (k == K_WOOD) r = tfbm (u, v, 170, 14, 3, 20);
		else if (k == K_FLESH) r = tfbm (u, v, 14, 14, 3, 30);
		else r = tfbm (u, v, 24, 24, 5, 40);
		h[y*D+x] = r;
	    }
	for (int y=0 ; y<D ; y++)
	    for (int x=0 ; x<D ; x++)
	    {
		float g = k == K_FLESH ? 14 : 5;
		float nx = (h[y*D+((x-1)&(D-1))]-h[y*D+((x+1)&(D-1))])*g;
		float ny = (h[((y-1)&(D-1))*D+x]-h[((y+1)&(D-1))*D+x])*g;
		float m = 0.5f/sqrtf (1+nx*nx+ny*ny), z = (h[y*D+x]-0.5f)*1.6f+0.5f;
		unsigned char* q = o+(y*D+x)*4;
		q[0] = (nx*m+0.5f)*255; q[1] = (ny*m+0.5f)*255;
		q[2] = (z < 0 ? 0 : z > 1 ? 1 : z)*255; q[3] = 255;
	    }
	[detail replaceRegion:MTLRegionMake2D (0,0,D,D) mipmapLevel:0 slice:k withBytes:o bytesPerRow:D*4 bytesPerImage:0];
	free (h); free (o);
    });
    id<MTLCommandBuffer> cb = [queue commandBuffer];
    id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
    [b generateMipmapsForTexture:detail];
    [b endEncoding];
    [cb commit];
}

// Photographed materials: color; and normal, roughness and height.
static id<MTLTexture>	photo, relief;
enum { PHOTOS = 12 };
extern NSString* HD_Folder (void);
static unsigned char* decode (NSString* name, int n)
{
    NSURL* u = [NSURL fileURLWithPath:[HD_Folder () stringByAppendingPathComponent:name]];
    CGImageSourceRef s = CGImageSourceCreateWithURL ((__bridge CFURLRef)u, NULL);
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex (s, 0, NULL) : NULL;
    if (s) CFRelease (s);
    if (!im) return NULL;
    unsigned char* p = calloc (n*n, 4);
    CGColorSpaceRef own = CGImageGetColorSpace (im), dev = CGColorSpaceCreateDeviceRGB ();
    CGContextRef c = CGBitmapContextCreate (p, n, n, 8, n*4, own && CGColorSpaceGetModel (own) == kCGColorSpaceModelRGB ? own : dev, (CGBitmapInfo)kCGImageAlphaNoneSkipLast);
    CGContextDrawImage (c, CGRectMake (0, 0, n, n), im);
    CGContextRelease (c); CGColorSpaceRelease (dev); CGImageRelease (im);
    return p;
}
extern int HD_ReadyPicture (NSString* name, BOOL color, id<MTLTexture>* t, int slice);

// Half the memory where the chip can do it, with no difference to be seen.
static id<MTLTexture> tight (MTLTextureDescriptor* d)
{
    d.usage = MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModePrivate;
    if ([device supportsFamily:MTLGPUFamilyApple8]) d.compressionType = MTLTextureCompressionTypeLossy;
    return [device newTextureWithDescriptor:d];
}
static void pour (id<MTLBlitCommandEncoder> b, id<MTLTexture> t, int slice, const void* p, int w, int h)
{
    id<MTLBuffer> s = [device newBufferWithBytes:p length:(size_t)w*h*4 options:MTLResourceStorageModeShared];
    [b copyFromBuffer:s sourceOffset:0 sourceBytesPerRow:w*4 sourceBytesPerImage:0 sourceSize:MTLSizeMake (w,h,1) toTexture:t destinationSlice:slice destinationLevel:0 destinationOrigin:MTLOriginMake (0,0,0)];
}

static int loadphotos (void)
{
    enum { D = 1024 };
    __block _Atomic int good = 0;
    id<MTLTexture> t[2];
    id<MTLCommandBuffer> cb = [queue commandBuffer];
    id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
    BOOL bc = device.supportsBCTextureCompression;
    for (int i=0 ; i<2 ; i++)
    {
	MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:i ? RGBA8 : bc ? MTLPixelFormatBC7_RGBAUnorm_sRGB : MTLPixelFormatRGBA8Unorm_sRGB width:D height:D mipmapped:YES];
	d.textureType = MTLTextureType2DArray;
	d.arrayLength = PHOTOS;
	if (!i && bc) t[i] = [device newTextureWithDescriptor:d];
	else t[i] = tight (d);
    }
    id<MTLTexture> first = t[0];
    if (bc)
	for (int k=0 ; k<PHOTOS ; k++)
	    if (!HD_ReadyPicture ([NSString stringWithFormat:@"mat_%02d_c", k], YES, &first, k))
	    {
		// Not made ready: use them as they come.
		MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm_sRGB width:D height:D mipmapped:YES];
		d.textureType = MTLTextureType2DArray;
		d.arrayLength = PHOTOS;
		t[0] = tight (d);
		bc = NO;
		break;
	    }
    photo = t[0]; relief = t[1];
    NSLock* one = [NSLock new];
    dispatch_apply (PHOTOS, DISPATCH_APPLY_AUTO, ^(size_t k)
    {
	@autoreleasepool {
	NSString* f = [NSString stringWithFormat:@"mat_%02d_", (int)k];
	unsigned char *c = bc ? NULL : decode ([f stringByAppendingString:@"c.jpg"], D), *n = decode ([f stringByAppendingString:@"n.jpg"], D), *h = decode ([f stringByAppendingString:@"h.jpg"], D);
	if ((c || bc) && n && h)
	{
	    for (int i=0 ; i<D*D ; i++) n[i*4+3] = h[i*4];
	    [one lock];
	    if (c) pour (b, photo, (int)k, c, D, D);
	    pour (b, relief, (int)k, n, D, D);
	    [one unlock];
	    good++;
	}
	free (c); free (n); free (h);
	}
    });
    if (!bc) [b generateMipmapsForTexture:photo];
    [b generateMipmapsForTexture:relief];
    [b endEncoding];
    [cb commit];
    return good == PHOTOS;
}
static int photos;

// Which lights reach each part of the screen.
static unsigned	tilemask[HD_TILESX*HD_TILESY*3];
static void tilelights (hdframe_t* f)
{
    memset (tilemask, 0, sizeof(tilemask));
    for (int i=0 ; i<scene.nlights ; i++)
    {
	float4 p = scene.lights[i].pos, d;
	float R = p.w, z, q[2], lo[2], hi[2];
	d.x = p.x-f->cam.x; d.y = p.y-f->cam.y; d.z = p.z-f->cam.z;
	z = d.x*f->fwd.x+d.y*f->fwd.y+d.z*f->fwd.z;
	if (z+R < 0)
	    continue;
	q[0] = d.x*f->right.x+d.y*f->right.y+d.z*f->right.z;
	q[1] = -(d.x*f->up.x+d.y*f->up.y+d.z*f->up.z);
	for (int k=0 ; k<2 ; k++)
	{
	    float t = k ? f->up.w : f->right.w;
	    int n = k ? HD_TILESY : HD_TILESX;
	    lo[k] = 0; hi[k] = n-1;
	    if (z-R > 1)
	    {
		float a = q[k]-R, b = q[k]+R;
		a /= (a < 0 ? z-R : z+R)*t; b /= (b > 0 ? z-R : z+R)*t;
		a = floorf ((a*0.5f+0.49f)*n); b = floorf ((b*0.5f+0.51f)*n);
		if (a > lo[k]) lo[k] = a;
		if (b < hi[k]) hi[k] = b;
	    }
	}
	for (int y=lo[1] ; y<=hi[1] ; y++)
	    for (int x=lo[0] ; x<=hi[0] ; x++)
		tilemask[(y*HD_TILESX+x)*3+i/32] |= 1u<<(i&31);
    }
}

static void sizetargets (int w, int h)
{
    if (w == rw && h == rh)
	return;
    rw = w; rh = h;
    ga = target (MTLPixelFormatRGBA8Unorm_sRGB, w, h, 1);
    gn = target (HDR, w, h, 1);
    gm = target (RGBA8, w, h, 1);
    gd = target (MTLPixelFormatDepth32Float, w, h, 1);
    lit = target (HDR, w, h, 1);
    comp = target (HDR, w, h, 1);
    vol = target (HDR, w/3, h/3, 1);
    hist[0] = target (HDR, w, h, 1);
    hist[1] = target (HDR, w, h, 1);
    bloom = target (HDR, w/2, h/2, 7);
    glowtex = target (HDR, w/4, h/4, 1);
    histok = 0;
}

// ------------------------------------------------------------------ materials

typedef struct { int id, w, h, W, H; unsigned* src; hdmaterial_t m; unsigned char *a, *n; } job_t;

// Workspace straight from the system, and straight back to it: the ordinary
// allocator keeps hundreds of megabytes for later, and Vega needs them.
static void* roomy (size_t n)
{
    size_t* p = mmap (NULL, n+64, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANON, -1, 0);
    if (p == MAP_FAILED) abort ();
    p[0] = n+64;
    return (char *)p+64;
}
static void unroomy (void* v)
{
    if (v) munmap ((char *)v-64, *(size_t *)((char *)v-64));
}

static inline float cub (float p0, float p1, float p2, float p3, float t)
{
    return p1+0.5f*t*(p2-p0+t*(2*p0-5*p1+4*p2-p3+t*(3*(p1-p2)+p3-p0)));
}
static inline int at (int i, int n, int wrap)
{
    if ((unsigned)i < (unsigned)n) return i;
    if (wrap) { i %= n; return i < 0 ? i+n : i; }
    return i < 0 ? 0 : i >= n ? n-1 : i;
}

static void boxblur (float* p, float* tmp, int W, int H, int r, int wrap)
{
    for (int pass=0 ; pass<2 ; pass++)
    {
	for (int y=0 ; y<H ; y++)
	{
	    float s = 0;
	    for (int k=-r ; k<=r ; k++) s += p[y*W+at (k,W,wrap)];
	    for (int x=0 ; x<W ; x++)
	    {
		tmp[y*W+x] = s/(2*r+1);
		s += p[y*W+at (x+r+1,W,wrap)]-p[y*W+at (x-r,W,wrap)];
	    }
	}
	float* s = roomy (W*sizeof(float));
	for (int k=-r ; k<=r ; k++)
	{
	    float* q = tmp+at (k,H,wrap)*W;
	    for (int x=0 ; x<W ; x++) s[x] += q[x];
	}
	for (int y=0 ; y<H ; y++)
	{
	    float *a = tmp+at (y+r+1,H,wrap)*W, *b = tmp+at (y-r,H,wrap)*W, *o = p+y*W;
	    for (int x=0 ; x<W ; x++)
	    {
		o[x] = s[x]/(2*r+1);
		s[x] += a[x]-b[x];
	    }
	}
	unroomy (s);
    }
}

// Enlarges the pixel art, turns blocks into clean curved edges and derives
// relief, normals and glowing parts from it.
static void makematerial (job_t* j)
{
    int w = j->w, h = j->h, sprite = j->m.kind == K_SPRITE, wrap = !sprite;
    int S = w*h > 256*140 ? 2 : 4, W = w*S, H = h*S, N = W*H;
    float *c[4], *t = roomy (N*4), *lum = roomy (N*4), *o = roomy (N*4);
    float* s = roomy (w*h*16);

    j->W = W; j->H = H;
    for (int i=0 ; i<4 ; i++) c[i] = roomy (N*4);
    for (int i=0 ; i<w*h ; i++)
    {
	unsigned p = j->src[i];
	s[i*4] = (p>>16&255)/255.0f; s[i*4+1] = (p>>8&255)/255.0f; s[i*4+2] = (p&255)/255.0f;
	s[i*4+3] = p>>24 ? 1 : 0;
    }
    j->m.solid = !sprite;
    for (int i=0 ; i<w*h ; i++) if (s[i*4+3] == 0) j->m.solid = 0;
    // Spread colors into the transparent part, so edges stay clean.
    for (int pass=0 ; pass<4 ; pass++)
	for (int y=0 ; y<h ; y++)
	    for (int x=0 ; x<w ; x++)
	    {
		float* q = s+(y*w+x)*4;
		if (q[3] > 0) continue;
		float r[3] = {0,0,0}, n = 0;
		for (int dy=-1 ; dy<=1 ; dy++)
		    for (int dx=-1 ; dx<=1 ; dx++)
		    {
			float* z = s+(at (y+dy,h,0)*w+at (x+dx,w,0))*4;
			if (z[3] != 0 && z[3] > -pass-0.5f)
			    { r[0] += z[0]; r[1] += z[1]; r[2] += z[2]; n++; }
		    }
		if (n) { q[0] = r[0]/n; q[1] = r[1]/n; q[2] = r[2]/n; q[3] = -pass-1; }
	    }
    for (int i=0 ; i<w*h ; i++) if (s[i*4+3] < 0) s[i*4+3] = 0;

    for (int y=0 ; y<H ; y++)
	for (int x=0 ; x<W ; x++)
	{
	    float fx = (x+0.5f)/S-0.5f, fy = (y+0.5f)/S-0.5f;
	    int ix = (int)floorf (fx), iy = (int)floorf (fy);
	    fx -= ix; fy -= iy;
	    for (int k=0 ; k<4 ; k++)
	    {
		float r[4];
		for (int a=0 ; a<4 ; a++)
		{
		    float* row = s+at (iy-1+a,h,wrap)*w*4+k;
		    r[a] = cub (row[at (ix-1,w,wrap)*4], row[at (ix,w,wrap)*4],
				row[at (ix+1,w,wrap)*4], row[at (ix+2,w,wrap)*4], fx);
		}
		float v = cub (r[0], r[1], r[2], r[3], fy);
		c[k][y*W+x] = v < 0 ? 0 : v > 1 ? 1 : v;
	    }
	}
    // Smooth the leftover pixel steps, then a shock filter pulls the edges
    // tight again along their real direction.
    for (int k=0 ; k<4 ; k++) boxblur (c[k], t, W, H, S/2, wrap);
    boxblur (c[3], t, W, H, S/2, wrap);
    for (int i=0 ; i<N ; i++)
    {
	float v = (c[3][i]-0.44f)*2.5f+0.5f;
	c[3][i] = v < 0 ? 0 : v > 1 ? 1 : v;
    }
    for (int it=0 ; it<7 ; it++)
    {
	for (int i=0 ; i<N ; i++) lum[i] = 0.3f*c[0][i]+0.59f*c[1][i]+0.11f*c[2][i];
	memcpy (o, lum, N*4);
	boxblur (o, t, W, H, 1, wrap);
	for (int k=0 ; k<3 ; k++)
	{
	    memcpy (t, c[k], N*4);
	    float* ref = o;
	    for (int y=0 ; y<H ; y++)
	    {
		int yu = at (y-1,H,wrap)*W, yd = at (y+1,H,wrap)*W, y0 = y*W;
		for (int x=0 ; x<W ; x++)
		{
		    int l = at (x-1,W,wrap), r = at (x+1,W,wrap);
		    float lap = ref[y0+l]+ref[y0+r]+ref[yu+x]+ref[yd+x]-4*ref[y0+x];
		    float gx = t[y0+r]-t[y0+l], gy = t[yd+x]-t[yu+x];
		    float g = sqrtf (gx*gx+gy*gy)*0.22f;
		    float cen = t[y0+x], sg = lap*60;
		    sg = sg > 1 ? 1 : sg < -1 ? -1 : sg;
		    // towards the darker or brighter neighbour
		    float mn = fminf (fminf (t[y0+l],t[y0+r]), fminf (t[yu+x],t[yd+x]));
		    float mx = fmaxf (fmaxf (t[y0+l],t[y0+r]), fmaxf (t[yu+x],t[yd+x]));
		    float v = cen-sg*g;
		    c[k][y0+x] = v < fminf (mn,cen) ? fminf (mn,cen) : v > fmaxf (mx,cen) ? fmaxf (mx,cen) : v;
		}
	    }
	}
    }

    // Height: brightness without its large scale part.
    for (int i=0 ; i<N ; i++) lum[i] = 0.3f*c[0][i]+0.59f*c[1][i]+0.11f*c[2][i];
    memcpy (o, lum, N*4);
    boxblur (o, t, W, H, 5*S, wrap);
    float* ht = roomy (N*4);
    for (int i=0 ; i<N ; i++)
    {
	float v = 0.62f+(lum[i]-o[i])*2.0f;
	ht[i] = v < 0 ? 0 : v > 1 ? 1 : v;
    }
    boxblur (ht, t, W, H, 1, wrap);
    float* round = NULL;
    if (sprite)
    {
	// Give the flat figure a body: thicker away from its outline.
	round = roomy (N*4);
	int r = (w < h ? w : h)*S/9;
	memcpy (round, c[3], N*4);
	boxblur (round, t, W, H, r < 2 ? 2 : r, 0);
	for (int i=0 ; i<N ; i++) round[i] = sqrtf (round[i])*r*1.3f;
    }
    j->a = roomy (N*4);
    j->n = roomy (N*4);
    for (int y=0 ; y<H ; y++)
	for (int x=0 ; x<W ; x++)
	{
	    int i = y*W+x, l = y*W+at (x-1,W,wrap), r = y*W+at (x+1,W,wrap);
	    int u = at (y-1,H,wrap)*W+x, d = at (y+1,H,wrap)*W+x;
	    float k = sprite ? 2.0f : 3.4f, nx = (ht[l]-ht[r])*k, ny = (ht[u]-ht[d])*k;
	    if (sprite) { nx += (round[l]-round[r])*0.5f; ny += (round[u]-round[d])*0.5f; }
	    float m = 1/sqrtf (1+nx*nx+ny*ny);
	    float mx = fmaxf (c[0][i], fmaxf (c[1][i], c[2][i])), e = (mx-0.5f)/0.3f;
	    e = e < 0 ? 0 : e > 1 ? 1 : e*e*(3-2*e);
	    for (int q=0 ; q<3 ; q++) j->a[i*4+q] = (unsigned char)(c[q][i]*255+0.5f);
	    j->a[i*4+3] = (unsigned char)(c[3][i]*255+0.5f);
	    j->n[i*4] = (unsigned char)((nx*m*0.5f+0.5f)*255+0.5f);
	    j->n[i*4+1] = (unsigned char)((ny*m*0.5f+0.5f)*255+0.5f);
	    j->n[i*4+2] = (unsigned char)(ht[i]*255+0.5f);
	    j->n[i*4+3] = (unsigned char)(e*255+0.5f);
	}
    unroomy (round); unroomy (ht); unroomy (t); unroomy (lum); unroomy (o); unroomy (s);
    for (int i=0 ; i<4 ; i++) unroomy (c[i]);
}

static id<MTLTexture> upload (MTLPixelFormat f, job_t* j, unsigned char* p, id<MTLBlitCommandEncoder> b)
{
    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f
	width:j->W height:j->H mipmapped:YES];
    id<MTLTexture> t = tight (d);
    pour (b, t, 0, p, j->W, j->H);
    [b generateMipmapsForTexture:t];
    return t;
}

void Mac_HDReset (const int* keep, int n)
{
    if (!mats)
	return;
    char* k = calloc (nmats, 1);
    for (int i=0 ; i<n ; i++) k[keep[i]] = 1;
    for (int i=0 ; i<nmats ; i++)
	if (!k[i]) alb[i] = nrm[i] = nil;
    free (k);
}

void Mac_HDPrecache (const int* ids, int n)
{
    if (!mats)
    {
	nmats = HD_NumTextures ();
	mats = calloc (nmats, sizeof(*mats));
	alb = (__strong id<MTLTexture>*)calloc (nmats, sizeof(id));
	nrm = (__strong id<MTLTexture>*)calloc (nmats, sizeof(id));
    }
    @autoreleasepool
    {
	job_t* jobs = calloc (n+1, sizeof(job_t));
	int m = 0;
	for (int i=0 ; i<n ; i++)
	    if (!alb[ids[i]])
	    {
		jobs[m].id = ids[i];
		HD_TexturePixels (ids[i], &jobs[m].src, &jobs[m].w, &jobs[m].h, &jobs[m].m);
		m++;
	    }
	if (m)
	{
	    dispatch_apply (m, DISPATCH_APPLY_AUTO, ^(size_t i) { makematerial (&jobs[i]); });
	    id<MTLCommandBuffer> cb = [queue commandBuffer];
	    id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
	    for (int i=0 ; i<m ; i++)
	    {
		job_t* j = &jobs[i];
		mats[j->id] = j->m;
		if (!photos) mats[j->id].photo = 0;
		alb[j->id] = upload (MTLPixelFormatRGBA8Unorm_sRGB, j, j->a, b);
		nrm[j->id] = upload (RGBA8, j, j->n, b);
		unroomy (j->a); unroomy (j->n); free (j->src);
	    }
	    [b endEncoding];
	    [cb commit];
	    // Hand the workspace back to the system: Vega needs the room.
	    malloc_zone_pressure_relief (NULL, 0);
	}
	free (jobs);
    }
}

// -------------------------------------------------------------- status display

static void text (CGContextRef c, NSString* s, double x, double y, double size, double weight, NSColor* col, int align)
{
    NSFont* f = [NSFont monospacedDigitSystemFontOfSize:size weight:weight];
    NSAttributedString* a = [[NSAttributedString alloc] initWithString:s attributes:
	@{ NSFontAttributeName:f, NSForegroundColorAttributeName:col, NSKernAttributeName:@(size < 24 ? 1.6 : 0) }];
    CTLineRef l = CTLineCreateWithAttributedString ((__bridge CFAttributedStringRef)a);
    double w = CTLineGetTypographicBounds (l, NULL, NULL, NULL);
    CGContextSetTextPosition (c, align == 2 ? x-w : align == 1 ? x-w/2 : x, y);
    CTLineDraw (l, c);
    CFRelease (l);
}

static void bar (CGContextRef c, double x, double y, double w, double k, NSColor* col)
{
    CGContextSetRGBFillColor (c, 1, 1, 1, 0.16);
    CGContextFillRect (c, CGRectMake (x, y, w, 5));
    CGContextSetFillColorWithColor (c, col.CGColor);
    CGContextFillRect (c, CGRectMake (x, y, w*(k > 1 ? 1 : k < 0 ? 0 : k), 5));
}

static void drawhud (const hdhud_t* h, double aspect)
{
    static hdhud_t last;
    static double lasta;
    static NSString* const names[] = { @"PUÑOS", @"PISTOLA", @"ESCOPETA", @"AMETRALLADORA",
	@"LANZACOHETES", @"RIFLE DE PLASMA", @"BFG 9000", @"MOTOSIERRA", @"SÚPER ESCOPETA" };
    int W = 1920, H = (int)(1920/aspect);

    if (lasta == aspect && !memcmp (&last, h, sizeof(last)))
	return;
    last = *h;
    lasta = aspect;
    CGColorSpaceRef sp = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate (NULL, W, H, 8, W*4, sp,
	kCGBitmapByteOrder32Little|(CGBitmapInfo)kCGImageAlphaPremultipliedFirst);
    CGColorSpaceRelease (sp);
    if (h->visible)
    {
	NSColor* white = [NSColor colorWithSRGBRed:0.96 green:0.98 blue:1 alpha:0.95];
	NSColor* dim = [NSColor colorWithSRGBRed:0.8 green:0.86 blue:0.92 alpha:0.7];
	NSColor* red = [NSColor colorWithSRGBRed:1 green:0.27 blue:0.22 alpha:1];
	NSColor* blue = [NSColor colorWithSRGBRed:0.35 green:0.72 blue:1 alpha:1];
	NSColor* amber = [NSColor colorWithSRGBRed:1 green:0.72 blue:0.3 alpha:1];
	NSColor* hc = h->health <= 25 ? red : white;

	CGContextSetShadowWithColor (c, CGSizeMake (0,-1), 7, [NSColor colorWithWhite:0 alpha:0.9].CGColor);
	text (c, @"SALUD", 70, 128, 17, NSFontWeightSemibold, dim, 0);
	text (c, [NSString stringWithFormat:@"%d", h->health], 68, 66, 68, NSFontWeightLight, hc, 0);
	bar (c, 70, 48, 190, h->health/100.0, h->health <= 25 ? red : [NSColor colorWithSRGBRed:0.45 green:0.95 blue:0.6 alpha:1]);
	text (c, @"BLINDAJE", 300, 128, 17, NSFontWeightSemibold, dim, 0);
	text (c, [NSString stringWithFormat:@"%d", h->armor], 298, 66, 68, NSFontWeightLight, white, 0);
	bar (c, 300, 48, 190, h->armor/100.0, blue);

	int w = h->weapon >= 0 && h->weapon < 9 ? h->weapon : 0;
	text (c, names[w], W-70, 128, 17, NSFontWeightSemibold, dim, 2);
	if (h->ammo >= 0)
	{
	    text (c, [NSString stringWithFormat:@"/ %d", h->ammomax], W-70, 68, 26, NSFontWeightRegular, dim, 2);
	    text (c, [NSString stringWithFormat:@"%d", h->ammo], W-160, 66, 68, NSFontWeightLight,
		  h->ammo <= h->ammomax/10 ? amber : white, 2);
	    bar (c, W-260, 48, 190, h->ammomax ? h->ammo/(double)h->ammomax : 0, amber);
	}
	for (int i=0 ; i<7 ; i++)
	{
	    int have = i == 0 ? 1 : i == 2 ? (h->owned>>2|h->owned>>8)&1 : h->owned>>i&1;
	    int cur = w == i || (i == 0 && w == 7) || (i == 2 && w == 8);
	    if (have)
		text (c, [NSString stringWithFormat:@"%d", i+1], W-70-(6-i)*28, 160, 18,
		      cur ? NSFontWeightBold : NSFontWeightRegular, cur ? white : dim, 1);
	}
	static const double kc[3][3] = { {0.25,0.5,1}, {1,0.85,0.2}, {1,0.25,0.2} };
	int n = 0;
	for (int i=0 ; i<3 ; i++)
	    if (h->keys>>i&1)
	    {
		CGContextSetRGBFillColor (c, kc[i][0], kc[i][1], kc[i][2], 1);
		CGPathRef p = CGPathCreateWithRoundedRect (CGRectMake (70+n++*34, 162, 24, 16), 4, 4, NULL);
		CGContextAddPath (c, p);
		CGContextFillPath (c);
		CGPathRelease (p);
	    }
	CGContextSetRGBStrokeColor (c, 1, 1, 1, 0.75);
	CGContextSetLineWidth (c, 2);
	double x = W/2, y = H/2;
	CGContextMoveToPoint (c, x-13, y); CGContextAddLineToPoint (c, x-5, y);
	CGContextMoveToPoint (c, x+5, y); CGContextAddLineToPoint (c, x+13, y);
	CGContextMoveToPoint (c, x, y-13); CGContextAddLineToPoint (c, x, y-5);
	CGContextMoveToPoint (c, x, y+5); CGContextAddLineToPoint (c, x, y+13);
	CGContextStrokePath (c);
	if (h->mate)
	{
	    static NSString* const ears[] = { @"SIN MICRÓFONO", @"TE ESCUCHO", @"MICRÓFONO APAGADO  [V]", @"PENSANDO…" };
	    int m = h->mic >= 0 && h->mic < 4 ? h->mic : 0;
	    text (c, @"VEGA", 70, H-74, 17, NSFontWeightSemibold, dim, 0);
	    text (c, h->matehealth ? [NSString stringWithFormat:@"%d", h->matehealth] : @"CAÍDA", 128, H-74, 17, NSFontWeightBold, h->matehealth > 30 ? white : red, 0);
	    bar (c, 70, H-90, 150, h->matehealth/100.0, blue);
	    text (c, ears[m], 70, H-116, 13, NSFontWeightMedium, m == 1 ? [NSColor colorWithSRGBRed:0.45 green:0.95 blue:0.6 alpha:0.95] : m == 3 ? amber : dim, 0);
	    // The bars move with his voice, so he can see that he is heard.
	    if (m == 1 || m == 3)
		for (int i=0 ; i<5 ; i++)
		{
		    CGContextSetRGBFillColor (c, i < h->level ? 0.45 : 1, i < h->level ? 0.95 : 1, i < h->level ? 0.6 : 1, i < h->level ? 1 : 0.2);
		    CGContextFillRect (c, CGRectMake (172+i*9, H-116, 6, 5+i*3));
		}
	    if (h->subtitle[0])
	    {
		// Broken into lines at spaces.
		NSMutableArray* rows = [NSMutableArray new]; NSString* row = @"";
		for (NSString* w in [(@(h->subtitle) ?: @"") componentsSeparatedByString:@" "])
		{
		    if (row.length+w.length > 62 && row.length) { [rows addObject:row]; row = @""; }
		    row = row.length ? [NSString stringWithFormat:@"%@ %@", row, w] : w;
		}
		[rows addObject:row];
		for (NSUInteger i=0 ; i<rows.count && i<5 ; i++)
		    text (c, rows[i], x, 232+(rows.count-1-i)*36.0, 26, NSFontWeightMedium, white, 1);
	    }
	}
	if (h->message[0])
	    text (c, @(h->message), x, H-110, 25, NSFontWeightMedium, white, 1);
    }
    id<MTLTexture> t = shared (MTLPixelFormatBGRA8Unorm, W, H);
    [t replaceRegion:MTLRegionMake2D (0,0,W,H) mipmapLevel:0 withBytes:CGBitmapContextGetData (c) bytesPerRow:W*4];
    hudtex = t;
    CGContextRelease (c);
}

// ---------------------------------------------------------------------- frame

void Mac_HDScene (const hdscene_t* s)
{
    // Everything pointed to stays valid until the next frame is built.
    scene = *s;
    hasscene = 1;
}

int HD_HasScene (void) { return hasscene; }

static id<MTLBuffer> fill (__strong id<MTLBuffer>* b, const void* p, size_t n)
{
    if (!*b || (*b).length < n)
	*b = [device newBufferWithLength:n*3/2+4096 options:MTLResourceStorageModeShared];
    memcpy ((*b).contents, p, n);
    return *b;
}

static float halton (int i, int b)
{
    float f = 1, r = 0;
    while (i > 0) { f /= b; r += f*(i%b); i /= b; }
    return r;
}

static float4 f4 (float x, float y, float z, float w) { float4 v = { x, y, z, w }; return v; }

// rows a,b,c,d of a matrix, stored by columns
static float4x4 rows (float4 a, float4 b, float4 c, float4 d)
{
    float4x4 m;
    m.c[0] = f4 (a.x,b.x,c.x,d.x); m.c[1] = f4 (a.y,b.y,c.y,d.y);
    m.c[2] = f4 (a.z,b.z,c.z,d.z); m.c[3] = f4 (a.w,b.w,c.w,d.w);
    return m;
}
static float dot3 (float4 a, float4 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
static float4 plane (float4 d, float s, float4 c, float add)
{
    return f4 (d.x*s, d.y*s, d.z*s, -dot3 (d,c)*s+add);
}

static id<MTLRenderCommandEncoder>
pass (id<MTLCommandBuffer> cb, id<MTLTexture> t, id<MTLRenderPipelineState> p, hdframe_t* f, BOOL load)
{
    MTLRenderPassDescriptor* d = [MTLRenderPassDescriptor renderPassDescriptor];
    d.colorAttachments[0].texture = t;
    d.colorAttachments[0].loadAction = load ? MTLLoadActionLoad : MTLLoadActionDontCare;
    d.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> e = [cb renderCommandEncoderWithDescriptor:d];
    [e setRenderPipelineState:p];
    [e setVertexBytes:f length:sizeof(*f) atIndex:1];
    [e setFragmentBytes:f length:sizeof(*f) atIndex:1];
    return e;
}
static void full (id<MTLRenderCommandEncoder> e)
{
    [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [e endEncoding];
}

static void encodescene (id<MTLCommandBuffer> cb, hdframe_t* f)
{
    float cy = cosf (scene.yaw), sy = sinf (scene.yaw), cp = cosf (scene.pitch), sp = sinf (scene.pitch);
    float tany = 0.75f, tanx = tany*rw/rh;
    float jx = (halton (frame%16+1, 2)-0.5f)*2/rw, jy = (halton (frame%16+1, 3)-0.5f)*2/rh;
    float4 cam = f4 (scene.x, scene.y, scene.z, 1);

    f->cam = cam;
    f->fwd = f4 (cy*cp, sy*cp, sp, 0);
    f->right = f4 (sy, -cy, 0, tanx);
    f->up = f4 (-cy*sp, -sy*sp, cp, tany);
    float4 r = plane (f->right, 1/tanx, cam, 0), u = plane (f->up, 1/tany, cam, 0), w = plane (f->fwd, 1, cam, 0);
    float4x4 clean = rows (r, u, f4 (0,0,0,1), w);
    float4 rj = f4 (r.x+w.x*jx, r.y+w.y*jx, r.z+w.z*jx, r.w+w.w*jx);
    float4 uj = f4 (u.x+w.x*jy, u.y+w.y*jy, u.z+w.z*jy, u.w+w.w*jy);
    f->viewproj = rows (rj, uj, f4 (0,0,0,1), w);
    f->prevviewproj = prevvp;
    prevvp = clean;
    f->jitter = f4 (jx, jy, (float)fmod (CACurrentMediaTime ()-start, 3600), frame);
    if (scene.cut)
	histok = 0;
    f->flags = f4 (scene.nlights, scene.invul, scene.amp, histok);

    // A low sun or moon, colored after the original sky.
    float4 sd = f4 (0.52f, 0.36f, 0.77f, 0), sr = f4 (0.569f, -0.822f, 0, 0), su;
    float* k = scene.skycolor;
    su = f4 (-sr.y*-sd.z*-1, 0, 0, 0);
    su = f4 (sr.y*sd.z-sr.z*sd.y, sr.z*sd.x-sr.x*sd.z, sr.x*sd.y-sr.y*sd.x, 0);
    if (su.z < 0) su = f4 (-su.x, -su.y, -su.z, 0);
    f->sundir = sd;
    f->suncolor = f4 (0.55f+k[0]*0.75f, 0.52f+k[1]*0.62f, 0.55f+k[2]*0.55f, scene.outdoors);
    f->skycolor = f4 (k[0], k[1], k[2], 0);
    f->fogcolor = f4 (0.05f+k[0]*0.05f, 0.055f+k[1]*0.05f, 0.07f+k[2]*0.05f, 0);
    const float R = 1500, D = 4000, texel = 2*R/2048;
    float a = floorf (dot3 (sr,cam)/texel)*texel, b = floorf (dot3 (su,cam)/texel)*texel;
    f->sunmat = rows (f4 (sr.x/R, sr.y/R, sr.z/R, -a/R), f4 (su.x/R, su.y/R, su.z/R, -b/R),
		      f4 (-sd.x/(2*D), -sd.y/(2*D), -sd.z/(2*D), 0.5f+dot3 (sd,cam)/(2*D)), f4 (0,0,0,1));

    id<MTLBuffer> v = fill (&vb[slot], scene.verts, scene.nverts*sizeof(hdvert_t));
    id<MTLBuffer> x = fill (&ib[slot], scene.index, scene.nindex*4);
    [rowtex[slot] replaceRegion:MTLRegionMake2D (0,0,HD_SHADOWBINS,HD_MAXLIGHTS) mipmapLevel:0
	withBytes:scene.shadows bytesPerRow:HD_SHADOWBINS*4];

    // Materials seen for the first time.
    static int need[512];
    int nneed = 0;
    for (int i=0 ; i<scene.nbatches && nneed<512 ; i++)
	if (!alb || !alb[scene.batches[i].tex])
	    need[nneed++] = scene.batches[i].tex;
    if (nneed)
	Mac_HDPrecache (need, nneed);

    static int boneat[1024];
    int na = scene.nactors;
    size_t need2 = na ? HD_ModelBones (scene.actors, na, NULL, boneat) : 0;
    if (na)
    {
	if (!bonebuf[slot] || bonebuf[slot].length < need2)
	    bonebuf[slot] = [device newBufferWithLength:need2*3/2+4096 options:MTLResourceStorageModeShared];
	HD_ModelBones (scene.actors, na, bonebuf[slot].contents, boneat);
    }

    id<MTLRenderCommandEncoder> e;
    MTLRenderPassDescriptor* d;
    if (scene.outdoors)
    {
	d = [MTLRenderPassDescriptor renderPassDescriptor];
	d.depthAttachment.texture = sunmap;
	d.depthAttachment.loadAction = MTLLoadActionClear;
	d.depthAttachment.storeAction = MTLStoreActionStore;
	d.depthAttachment.clearDepth = 1;
	e = [cb renderCommandEncoderWithDescriptor:d];
	[e setRenderPipelineState:pshadow];
	[e setDepthStencilState:dless];
	[e setDepthClipMode:MTLDepthClipModeClamp];
	[e setVertexBuffer:v offset:0 atIndex:0];
	[e setVertexBytes:f length:sizeof(*f) atIndex:1];
	for (int i=0 ; i<scene.nbatches ; i++)
	{
	    hdbatch_t bt = scene.batches[i];
	    int kind = mats[bt.tex].kind;
	    if (kind == K_SKY || kind == K_BLOB) continue;
	    [e setFragmentTexture:alb[bt.tex] atIndex:0];
	    [e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:bt.count
		indexType:MTLIndexTypeUInt32 indexBuffer:x indexBufferOffset:bt.first*4];
	}
	if (na)
	{
	    [e setRenderPipelineState:pmshadow];
	    HD_ModelDraw (e, scene.actors, na, bonebuf[slot], boneat, 1, 0);
	}
	[e endEncoding];
    }

    d = [MTLRenderPassDescriptor renderPassDescriptor];
    id<MTLTexture> gt[3] = { ga, gn, gm };
    for (int i=0 ; i<3 ; i++)
    {
	d.colorAttachments[i].texture = gt[i];
	d.colorAttachments[i].loadAction = MTLLoadActionClear;
	d.colorAttachments[i].storeAction = MTLStoreActionStore;
    }
    d.depthAttachment.texture = gd;
    d.depthAttachment.loadAction = MTLLoadActionClear;
    d.depthAttachment.storeAction = MTLStoreActionStore;
    d.depthAttachment.clearDepth = 0;
    e = [cb renderCommandEncoderWithDescriptor:d];
    [e setVertexBuffer:v offset:0 atIndex:0];
    [e setVertexBytes:f length:sizeof(*f) atIndex:1];
    [e setFragmentBytes:f length:sizeof(*f) atIndex:1];
    [e setFragmentTexture:detail atIndex:2];
    [e setFragmentTexture:photo atIndex:3];
    [e setFragmentTexture:relief atIndex:4];
    [e setCullMode:MTLCullModeBack];
    if (na)
    {
	[e setDepthStencilState:dgreater];
	[e setFrontFacingWinding:MTLWindingClockwise];
	[e setRenderPipelineState:pmodel];
	HD_ModelDraw (e, scene.actors, na, bonebuf[slot], boneat, 0, 0);
	[e setRenderPipelineState:pghost];
	HD_ModelDraw (e, scene.actors, na, bonebuf[slot], boneat, 0, 1);
	[e setVertexBuffer:v offset:0 atIndex:0];
	[e setFragmentTexture:detail atIndex:2];
    }
    for (int order=0 ; order<3 ; order++)	// solid, with holes, contact shadows
    for (int i=0 ; i<scene.nbatches ; i++)
    {
	hdbatch_t bt = scene.batches[i];
	int blob = mats[bt.tex].kind == K_BLOB;
	if (order != (blob ? 2 : mats[bt.tex].solid == 0))
	    continue;
	[e setRenderPipelineState:blob ? pblob : order ? pholes : pg];
	[e setDepthStencilState:blob ? dtest : dgreater];
	[e setFragmentBytes:&mats[bt.tex] length:sizeof(hdmaterial_t) atIndex:2];
	[e setFragmentTexture:alb[bt.tex] atIndex:0];
	[e setFragmentTexture:nrm[bt.tex] atIndex:1];
	[e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:bt.count
	    indexType:MTLIndexTypeUInt32 indexBuffer:x indexBufferOffset:bt.first*4];
    }
    [e endEncoding];

    hdlight_t none = {0};
    const hdlight_t* L = scene.nlights ? scene.lights : &none;
    int nl = scene.nlights ? scene.nlights : 1;
    tilelights (f);
    e = pass (cb, lit, plight, f, NO);
    [e setFragmentBuffer:fill (&tilebuf[slot], tilemask, sizeof(tilemask)) offset:0 atIndex:3];
    [e setFragmentBytes:L length:nl*sizeof(hdlight_t) atIndex:2];
    for (int i=0 ; i<3 ; i++) [e setFragmentTexture:gt[i] atIndex:i];
    [e setFragmentTexture:gd atIndex:3];
    [e setFragmentTexture:rowtex[slot] atIndex:4];
    [e setFragmentTexture:sunmap atIndex:5];
    full (e);

    e = pass (cb, vol, pvol, f, NO);
    [e setFragmentBytes:L length:nl*sizeof(hdlight_t) atIndex:2];
    [e setFragmentTexture:gd atIndex:3];
    [e setFragmentTexture:rowtex[slot] atIndex:4];
    [e setFragmentTexture:sunmap atIndex:5];
    full (e);

    e = pass (cb, comp, pcomp, f, NO);
    for (int i=0 ; i<3 ; i++) [e setFragmentTexture:gt[i] atIndex:i];
    [e setFragmentTexture:gd atIndex:3];
    [e setFragmentTexture:lit atIndex:4];
    [e setFragmentTexture:vol atIndex:5];
    full (e);

    if (scene.nparts)
    {
	e = pass (cb, comp, ppart, f, YES);
	[e setVertexBuffer:fill (&pb[slot], scene.parts, scene.nparts*sizeof(hdpvert_t)) offset:0 atIndex:0];
	[e setFragmentTexture:gd atIndex:3];
	[e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:scene.nparts];
	[e endEncoding];
    }

    e = pass (cb, hist[!histn], ptaa, f, NO);
    [e setFragmentTexture:comp atIndex:0];
    [e setFragmentTexture:hist[histn] atIndex:1];
    [e setFragmentTexture:gd atIndex:3];
    full (e);
    histn = !histn;
    histok = 1;

    e = pass (cb, bloom, pbright, f, NO);
    [e setFragmentTexture:hist[histn] atIndex:0];
    full (e);
    id<MTLBlitCommandEncoder> bl = [cb blitCommandEncoder];
    [bl generateMipmapsForTexture:bloom];
    [bl endEncoding];
    e = pass (cb, glowtex, pglow, f, NO);
    [e setFragmentTexture:bloom atIndex:0];
    full (e);
    frame++;
}

void
HD_Encode
( id<MTLCommandBuffer> cb, id<MTLTexture> out, const unsigned* over, int w, int h,
  const float* mul, const float* add, const unsigned char* gamma )
{
    hdframe_t f;
    float g[256];
    int W = (int)out.width, H = (int)out.height;
    int on = hasscene;

    dispatch_semaphore_wait (sem, DISPATCH_TIME_FOREVER);
    slot = (slot+1)%NF;
    memset (&f, 0, sizeof(f));
    if (on)
	sizetargets ((int)(W*hd_scale)&~1, (int)(H*hd_scale)&~1);
    if (!rw) sizetargets (512, 512);
    f.size = f4 (rw, rh, 1.0f/rw, 1.0f/rh);
    f.tintmul = f4 (mul[0], mul[1], mul[2], 1);
    f.tintadd = f4 (add[0], add[1], add[2], 0);
    // In a menu the corner of the software picture is dimmed or drawn over.
    extern int hd_menu;
    f.out = f4 (W, H, on, hd_menu);
    if (on)
    {
	encodescene (cb, &f);
	drawhud (&scene.hud, (double)W/H);
    }
    else
	histok = 0;
    hasscene = 0;

    if (w != overw || h != overh)
    {
	for (int i=0 ; i<NF ; i++) overtex[i] = shared (MTLPixelFormatBGRA8Unorm, w, h);
	overw = w; overh = h;
    }
    [overtex[slot] replaceRegion:MTLRegionMake2D (0,0,w,h) mipmapLevel:0 withBytes:over bytesPerRow:w*4];
    for (int i=0 ; i<256 ; i++) g[i] = gamma[i]/255.0f;

    id<MTLRenderCommandEncoder> e = pass (cb, out, pfinal, &f, NO);
    [e setFragmentBytes:g length:sizeof(g) atIndex:2];
    [e setFragmentTexture:hist[histn] atIndex:0];
    [e setFragmentTexture:bloom atIndex:1];
    [e setFragmentTexture:overtex[slot] atIndex:2];
    [e setFragmentTexture:hudtex atIndex:3];
    [e setFragmentTexture:glowtex atIndex:4];
    full (e);
    dispatch_semaphore_t s = sem;
    [cb addCompletedHandler:^(id<MTLCommandBuffer> b)
    {
	hd_gpums = (b.GPUEndTime-b.GPUStartTime)*1000;
	dispatch_semaphore_signal (s);
    }];
}
