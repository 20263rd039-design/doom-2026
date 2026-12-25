// Loads and draws the skinned creatures.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#include <mach-o/dyld.h>
#include <math.h>
#include "mac_hd.h"
#include "hd.h"

typedef struct { char name[32]; int first, count, lodfirst, lodcount; } group_t;
typedef struct { char name[24]; int first, count; float fps, pad; } anim_t;
#define VSIZE 56

typedef struct
{
    char		name[24];
    int			flash;
    float		flashpos[3];
    unsigned		orm;		// parts with occlusion, roughness and metal
    int			nv, ni, nj, ng, na;
    group_t		g[32];
    anim_t		a[32];
    float*		frames;		// 12 per joint
    CFTypeRef		vb, ib, tex[32][4];
} model_t;
static model_t	models[128];
static int	nmodels;
static CFTypeRef white, black;
static id<MTLDevice>	dev;
static id<MTLCommandQueue> que;
static NSString*	folder;

static id<MTLTexture> plain (unsigned c)
{
    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1 height:1 mipmapped:NO];
    id<MTLTexture> t = [dev newTextureWithDescriptor:d];
    [t replaceRegion:MTLRegionMake2D (0,0,1,1) mipmapLevel:0 withBytes:&c bytesPerRow:4];
    return t;
}

void HD_ModelSetup (id<MTLDevice> d, id<MTLCommandQueue> q)
{
    char	path[4096];
    uint32_t	n = sizeof(path);

    dev = d; que = q;
    _NSGetExecutablePath (path, &n);
    folder = [[[@(path) stringByResolvingSymlinksInPath] stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"modelos"];
    // Inside DOOM.app the folder is beside the app.
    if (![NSFileManager.defaultManager fileExistsAtPath:folder])
	folder = [[folder stringByAppendingPathComponent:@"../../../../modelos"] stringByStandardizingPath];
    white = CFBridgingRetain (plain (0xffff8080));	// flat normal
    black = CFBridgingRetain (plain (0xff000000));
}

NSString* HD_Folder (void) { return folder; }

static CFTypeRef loadpicture (NSString* name, BOOL color, id<MTLBlitCommandEncoder> b);
static CFTypeRef picture (NSString* name, BOOL color, id<MTLBlitCommandEncoder> b)
{
    // Many models share their pictures.
    static NSMutableDictionary* seen;
    if (!seen) seen = [NSMutableDictionary new];
    id t = seen[name];
    if (!t)
	seen[name] = t = CFBridgingRelease (loadpicture (name, color, b)) ?: [NSNull null];
    return t == [NSNull null] ? NULL : CFBridgingRetain (t);
}

// Pictures made ready beforehand by herramientas/comprimir: a quarter of the memory.
int HD_ReadyPicture (NSString* name, BOOL color, id<MTLTexture>* t, int slice)
{
    NSData* d = [NSData dataWithContentsOfFile:[folder stringByAppendingPathComponent:[name stringByAppendingString:@".tex"]] options:NSDataReadingMappedIfSafe error:nil];
    const int* h = d.bytes;
    if (d.length < 32 || h[0] != 0x31584554 || !dev.supportsBCTextureCompression || h[2] < 4 || h[3] < 4 || h[2] > 8192 || h[3] > 8192 || h[4] < 1 || h[4] > 14)
	return 0;
    size_t need = 32;
    for (int k=0 ; k<h[4] ; k++) need += (size_t)((MAX (h[2]>>k, 1)+3)/4)*((MAX (h[3]>>k, 1)+3)/4)*16;
    if (need != d.length) return 0;
    if (!*t)
    {
	MTLTextureDescriptor* e = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:h[1] == 5 ? MTLPixelFormatBC5_RGUnorm : color ? MTLPixelFormatBC7_RGBAUnorm_sRGB : MTLPixelFormatBC7_RGBAUnorm
	    width:h[2] height:h[3] mipmapped:YES];
	e.mipmapLevelCount = h[4];
	*t = [dev newTextureWithDescriptor:e];
    }
    if ((*t).width != h[2] || (*t).height != h[3] || (*t).mipmapLevelCount != h[4]) return 0;
    const char* p = (const char *)(h+8);
    for (int k=0 ; k<h[4] ; k++)
    {
	int w = MAX (h[2]>>k, 1), g = MAX (h[3]>>k, 1), row = (w+3)/4*16;
	[*t replaceRegion:MTLRegionMake2D (0,0,w,g) mipmapLevel:k slice:slice withBytes:p bytesPerRow:row bytesPerImage:0];
	p += row*((g+3)/4);
    }
    return 1;
}

static CFTypeRef loadpicture (NSString* name, BOOL color, id<MTLBlitCommandEncoder> b)
{
    id<MTLTexture> ready = nil;
    if (HD_ReadyPicture (name, color, &ready, 0)) return CFBridgingRetain (ready);
    for (NSString* e in @[@"jpg", @"png"])
    {
	NSURL* u = [NSURL fileURLWithPath:[folder stringByAppendingPathComponent:[name stringByAppendingPathExtension:e]]];
	CGImageSourceRef s = CGImageSourceCreateWithURL ((__bridge CFURLRef)u, NULL);
	if (!s) continue;
	CGImageRef im = CGImageSourceCreateImageAtIndex (s, 0, NULL);
	CFRelease (s);
	if (!im) continue;
	size_t w = CGImageGetWidth (im), h = CGImageGetHeight (im);
	// Drawn in its own color space, so the numbers stay as they are.
	CGColorSpaceRef sp = CGColorSpaceCreateDeviceRGB ();
	CGColorSpaceRef own = CGImageGetColorSpace (im);
	BOOL rgb = own && CGColorSpaceGetModel (own) == kCGColorSpaceModelRGB;
	unsigned char* p = calloc (w*h, 4);
	CGContextRef c = CGBitmapContextCreate (p, w, h, 8, w*4, rgb ? own : sp, (CGBitmapInfo)kCGImageAlphaNoneSkipLast);
	CGContextDrawImage (c, CGRectMake (0, 0, w, h), im);
	CGContextRelease (c); CGColorSpaceRelease (sp); CGImageRelease (im);
	MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:color ? MTLPixelFormatRGBA8Unorm_sRGB : MTLPixelFormatRGBA8Unorm
	    width:w height:h mipmapped:YES];
	id<MTLTexture> t = [dev newTextureWithDescriptor:d];
	[t replaceRegion:MTLRegionMake2D (0,0,w,h) mipmapLevel:0 withBytes:p bytesPerRow:w*4];
	[b generateMipmapsForTexture:t];
	free (p);
	return CFBridgingRetain (t);
    }
    return NULL;
}

int Mac_Model (const char* name)
{
    for (int i=0 ; i<nmodels ; i++)
	if (!strcmp (models[i].name, name))
	    return i;
    if (!dev || nmodels == 128)
	return -1;
    @autoreleasepool
    {
	NSData* d = [NSData dataWithContentsOfFile:[folder stringByAppendingPathComponent:[@(name) stringByAppendingString:@".mdl"]]];
	const int* h = d.bytes;
	model_t* m = &models[nmodels];
	if (d.length < 32 || h[0] != 0x324c444d)
	    return -1;
	memset (m, 0, sizeof(*m));
	m->nv = h[1]; m->ni = h[2]; m->nj = h[3]; m->ng = h[4]; m->na = h[5];
	size_t nf = h[6];
	if (m->nv <= 0 || m->ni <= 0 || m->nj <= 0 || m->nj > 128 || m->ng <= 0 || m->ng > 32 || m->na <= 0 || m->na > 32
	    || d.length != 32+m->ng*sizeof(group_t)+m->na*sizeof(anim_t)+(size_t)m->nv*VSIZE+(size_t)m->ni*4+nf*m->nj*48+12)
	{
	    fprintf (stderr, "Modelo dañado: %s\n", name);
	    return -1;
	}
	const char* p = (const char *)(h+8);
	strncpy (m->name, name, 23);
	memcpy (m->g, p, m->ng*sizeof(group_t)); p += m->ng*sizeof(group_t);
	memcpy (m->a, p, m->na*sizeof(anim_t)); p += m->na*sizeof(anim_t);
	m->vb = CFBridgingRetain ([dev newBufferWithBytes:p length:m->nv*VSIZE options:0]); p += m->nv*VSIZE;
	m->ib = CFBridgingRetain ([dev newBufferWithBytes:p length:m->ni*4 options:0]); p += m->ni*4;
	m->frames = malloc (nf*m->nj*48);
	memcpy (m->frames, p, nf*m->nj*48); p += nf*m->nj*48;
	m->flash = h[7] < m->nj ? h[7] : -1;
	memcpy (m->flashpos, p, 12);
	id<MTLCommandBuffer> cb = [que commandBuffer];
	id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
	for (int i=0 ; i<m->ng ; i++)
	{
	    NSString* t = @(m->g[i].name);
	    t = [t componentsSeparatedByString:@"+"][0];
	    for (int j=0 ; j<i ; j++)	// two parts, one picture
		if (!strcmp (m->g[j].name, t.UTF8String))
		    for (int k=0 ; k<4 ; k++) if ((m->tex[i][k] = m->tex[j][k])) CFRetain (m->tex[i][k]);
	    if (m->tex[i][0]) continue;
	    m->tex[i][0] = picture (t, YES, b);
	    m->tex[i][1] = picture ([t stringByAppendingString:@"_n"], NO, b);
	    m->tex[i][2] = picture ([t stringByAppendingString:@"_s"], NO, b);
	    if (!m->tex[i][2] && (m->tex[i][2] = picture ([t stringByAppendingString:@"_orm"], NO, b)))
		m->orm |= 1u<<i;
	    m->tex[i][3] = picture ([t stringByAppendingString:@"_a"], YES, b);
	}
	[b endEncoding];
	[cb commit];
    }
    return nmodels++;
}

int Mac_ModelAnim (int i, const char* name, int* frames, float* fps)
{
    model_t*	m = &models[i];

    for (int k=0 ; k<m->na ; k++)
	if (!strcmp (m->a[k].name, name) && m->a[k].count > 0)
	{
	    *frames = m->a[k].count;
	    *fps = m->a[k].fps;
	    return k;
	}
    return -1;
}

int Mac_ModelPart (int i, const char* name)
{
    for (int k=0 ; k<models[i].ng ; k++)
	if (!strcmp (models[i].g[k].name, name))
	    return k;
    return -1;
}

static const float* key (model_t* m, int a, float f, float* k);
int Mac_ModelFlash (int i, int anim, float frame, float* pos)
{
    model_t*	m = &models[i];
    float	k, b[12];
    const float* p;

    if (m->flash < 0)
	return 0;
    p = key (m, anim, frame, &k)+m->flash*12;
    for (int e=0 ; e<12 ; e++) b[e] = k > 0 ? p[e]+(p[e+m->nj*12]-p[e])*k : p[e];
    for (int e=0 ; e<3 ; e++)
	pos[e] = b[e*4]*m->flashpos[0]+b[e*4+1]*m->flashpos[1]+b[e*4+2]*m->flashpos[2]+b[e*4+3];
    return 1;
}

static const float* key (model_t* m, int a, float f, float* k)
{
    int		n = m->a[a].count, i;

    if (f < 0) f = 0;
    if (f > n-1) f = n-1;
    i = (int)f;
    if (i > n-2) i = n > 1 ? n-2 : 0;
    *k = n > 1 ? f-i : 0;
    return m->frames+(size_t)(m->a[a].first+i)*m->nj*12;
}

// All the bones of this frame, already in world space.
size_t HD_ModelBones (const hdactor_t* a, int n, float* out, int* offset)
{
    size_t	at = 0;

    for (int i=0 ; i<n ; i++)
    {
	model_t*	m = &models[a[i].model];
	float		k0, k1, w = a[i].blend, s = a[i].scale;
	const float	*p = key (m, a[i].anim[0], a[i].frame[0], &k0), *q = key (m, a[i].anim[1], a[i].frame[1], &k1);
	int		stride = m->nj*12, pn = k0 > 0 ? stride : 0, qn = k1 > 0 ? stride : 0;
	float		c = cosf (a[i].yaw)*s, d = sinf (a[i].yaw)*s;

	offset[i] = (int)at;
	if (out)
	    for (int j=0 ; j<m->nj ; j++)
	    {
		float b[12], *o = out+at/4+j*12;
		const float *p0 = p+j*12, *q0 = q+j*12;
		for (int e=0 ; e<12 ; e++)
		{
		    float y = q0[e]+(q0[e+qn]-q0[e])*k1;
		    b[e] = w >= 1 ? y : (p0[e]+(p0[e+pn]-p0[e])*k0)*(1-w)+y*w;
		}
		if (a[i].view)
		{
		    const float* v = a[i].m;
		    for (int r=0 ; r<3 ; r++)
			for (int e=0 ; e<4 ; e++)
			    o[r*4+e] = v[r*4]*b[e]+v[r*4+1]*b[4+e]+v[r*4+2]*b[8+e]+(e == 3 ? v[r*4+3] : 0);
		    continue;
		}
		for (int e=0 ; e<4 ; e++)
		{
		    o[e] = c*b[e]-d*b[4+e];
		    o[4+e] = d*b[e]+c*b[4+e];
		    o[8+e] = s*b[8+e];
		}
		o[3] += a[i].pos[0]; o[7] += a[i].pos[1]; o[11] += a[i].pos[2];
	    }
	at += ((size_t)m->nj*48+255)&~(size_t)255;
    }
    return at;
}

void
HD_ModelDraw
( id<MTLRenderCommandEncoder> e, const hdactor_t* a, int n, id<MTLBuffer> bones, const int* offset, int shadow, int ghosts )
{
    int		last = -1;

    for (int i=0 ; i<n ; i++)
    {
	model_t* m = &models[a[i].model];
	if (shadow ? a[i].skin.alpha < 1 || a[i].view == 1 : a[i].offscreen || (a[i].skin.alpha < 1) != ghosts)
	    continue;
	if (last != a[i].model)
	    [e setVertexBuffer:(__bridge id<MTLBuffer>)m->vb offset:0 atIndex:0];
	last = a[i].model;
	[e setVertexBuffer:bones offset:offset[i] atIndex:2];
	for (int g=0 ; g<m->ng ; g++)
	{
	    int far = a[i].far || shadow;
	    int first = far ? m->g[g].lodfirst : m->g[g].first, count = far ? m->g[g].lodcount : m->g[g].count;
	    if (a[i].hide>>g&1 || !count)
		continue;
	    if (!shadow)
	    {
		hdskin_t s = a[i].skin;
		s.gun = m->orm>>g&1 ? 2 : 0;
		[e setFragmentBytes:&s length:sizeof(s) atIndex:2];
		for (int k=0 ; k<4 ; k++)
		    [e setFragmentTexture:(__bridge id<MTLTexture>)(m->tex[g][k] ? m->tex[g][k] : k == 1 ? white : black) atIndex:k];
	    }
	    [e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:count indexType:MTLIndexTypeUInt32
		indexBuffer:(__bridge id<MTLBuffer>)m->ib indexBufferOffset:first*4];
	}
    }
}
