// Shared by the scene builder, the Metal renderer and the shaders.
#ifndef __HD_TYPES__
#define __HD_TYPES__
#ifndef __METAL_VERSION__
typedef struct { float x, y, z, w; } float4;
typedef struct { float4 c[4]; } float4x4;
#else
#include <metal_stdlib>
using namespace metal;
#endif

#define HD_MAXLIGHTS	96
#define HD_SHADOWBINS	512
#define HD_TILESX	32
#define HD_TILESY	20

// Kinds of surface
#define K_STONE		0
#define K_METAL		1
#define K_WOOD		2
#define K_FLESH		3
#define K_LIQUID	4
#define K_SKY		5
#define K_SPRITE	6
#define K_BLOB		7
#define K_MODEL		8

typedef struct
{
    float	rough, metal, emissive, bump;
    float	kind, w, h, solid;
    float	photo, blend, span, shine;	// photographed material: which + 1, how much of it, units it covers, metal
} hdmaterial_t;

typedef struct
{
    float4	tint;		// rgb, brightness of the glowing parts
    float	light, alpha, rough, gun;
} hdskin_t;

typedef struct
{
    float4	pos;		// xyz, radius
    float4	color;		// rgb, 1 = has walls shadow row
} hdlight_t;

typedef struct
{
    float4x4	viewproj, prevviewproj, sunmat;
    float4	cam, right, up, fwd;	// w of right and up: half view tangents
    float4	sundir, suncolor, skycolor, fogcolor;
    float4	size;		// render w, h, 1/w, 1/h
    float4	jitter;		// xy, time, frame
    float4	flags;		// lights, invulnerable, light amp, history valid
    float4	tintmul, tintadd;
    float4	out;		// target w, h, scene on, menu blur
} hdframe_t;
#endif
