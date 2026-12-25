// Emacs style mode select   -*- C++ -*- 
// DOOM source code, Copyright (C) 1993-1996 by id Software, Inc.
// Modified for high resolution, true color rendering on macOS.
//
// Column and span drawing. The renderer queues every column and span in the
// strip of the screen it belongs to. Strips never overlap, so they are drawn
// in parallel and still give exactly the same picture.
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "doomdef.h"
#include "i_system.h"
#include "z_zone.h"
#include "w_wad.h"
#include "r_local.h"
#include "v_video.h"
#include "doomstat.h"
#include "mac_host.h"
#include "hd.h"

int		viewwidth;
int		scaledviewwidth;
int		viewheight;
int		viewwindowx;
int		viewwindowy;
static pixel_t*	viewdest;

lighttable_t*	dc_colormap;
int		dc_x;
int		dc_yl;
int		dc_yh;
double		dc_iscale;
double		dc_texturemid;
int		dc_height;
byte*		dc_source;
byte*		dc_translation;
byte*		translationtables;

int		ds_y;
int		ds_x1;
int		ds_x2;
lighttable_t*	ds_colormap;
byte*		ds_source;

enum { D_MASK, D_MODULO, D_TRANS, D_FUZZ, D_SPAN };

typedef struct
{
    byte*		source;
    lighttable_t*	colormap;
    byte*		translation;
    unsigned		u, ustep, v, vstep;
    short		x, a, b;	// column: x, rows a-b; span: row x, columns a-b
    short		height;
    int			kind;
} drawcmd_t;

#define STRIPSHIFT	7
#define STRIPW		(1<<STRIPSHIFT)
#define MAXSTRIPS	(MAXSCRW/STRIPW+1)

static struct { drawcmd_t* cmds; int num, max; } strips[MAXSTRIPS];
static int	pending;
static int	fuzzframe;

static drawcmd_t* R_NewCmd (int s)
{
    if (strips[s].num == strips[s].max)
    {
	strips[s].max = strips[s].max ? strips[s].max*2 : 4096;
	strips[s].cmds = realloc (strips[s].cmds, strips[s].max*sizeof(drawcmd_t));
	if (!strips[s].cmds)
	    I_Error ("R_NewCmd: out of memory");
    }
    pending++;
    return &strips[s].cmds[strips[s].num++];
}

void R_DrawColumn (int kind)
{
    drawcmd_t*	c;
    double	frac;

    if (dc_yh < dc_yl || hd_on)
	return;
#ifdef RANGECHECK
    if ((unsigned)dc_x >= viewwidth || dc_yl < 0 || dc_yh >= viewheight)
	I_Error ("R_DrawColumn: %i to %i at %i", dc_yl, dc_yh, dc_x);
#endif
    frac = dc_texturemid + (dc_yl+0.5-viewheight*0.5)*dc_iscale;

    c = R_NewCmd (dc_x>>STRIPSHIFT);
    c->source = dc_source;
    c->colormap = dc_colormap;
    c->translation = dc_translation;
    c->x = dc_x;
    c->a = dc_yl;
    c->b = dc_yh;
    c->height = 0x7fff;
    c->kind = kind == COL_FUZZ ? D_FUZZ : kind == COL_TRANSLATED ? D_TRANS : D_MASK;
    c->ustep = (unsigned)(dc_iscale*65536);
    if (kind == COL_TEXTURE)
    {
	c->height = dc_height-1;
	if (dc_height & (dc_height-1))
	{
	    c->kind = D_MODULO;
	    c->ustep %= (unsigned)dc_height<<16;
	}
	frac -= floor (frac/dc_height)*dc_height;
    }
    else if (frac < 0)
	frac = 0;
    c->u = (unsigned)(frac*65536);
}

// Texture coordinates have 6 integer bits and wrap by themselves.
void R_DrawSpan (double x, double y, double xstep, double ystep)
{
    const double	one = 67108864.0;
    unsigned		u, v, us, vs;
    int			x1, x2;
    drawcmd_t*		c;

#ifdef RANGECHECK
    if (ds_x2 < ds_x1 || ds_x1 < 0 || ds_x2 >= viewwidth || (unsigned)ds_y >= viewheight)
	I_Error ("R_DrawSpan: %i to %i at %i", ds_x1, ds_x2, ds_y);
#endif
    u = (unsigned)(long long)(x*one);
    v = (unsigned)(long long)(y*one);
    us = (unsigned)(long long)(xstep*one);
    vs = (unsigned)(long long)(ystep*one);

    for (x1=ds_x1 ; x1<=ds_x2 ; x1=x2+1)
    {
	x2 = x1 | (STRIPW-1);
	if (x2 > ds_x2)
	    x2 = ds_x2;
	c = R_NewCmd (x1>>STRIPSHIFT);
	c->source = ds_source;
	c->colormap = ds_colormap;
	c->x = ds_y;
	c->a = x1;
	c->b = x2;
	c->u = u;
	c->v = v;
	c->ustep = us;
	c->vstep = vs;
	c->kind = D_SPAN;
	u += us*(x2+1-x1);
	v += vs*(x2+1-x1);
    }
}

#define FUZZTABLE	50
static const signed char fuzzdir[FUZZTABLE] =
{
    1,-1,1,-1,1,1,-1,1,1,-1,1,1,1,-1,1,1,1,-1,-1,-1,-1,1,-1,-1,1,1,1,1,-1,
    1,-1,1,1,-1,-1,1,1,-1,-1,-1,-1,1,1,1,1,-1,1,1,-1,1
};

// Spectres and invisibility: darkened, displaced pixels, in cells the size
// of the original ones.
static void R_FuzzColumn (drawcmd_t* c)
{
    int		cell = scrh/200 > 0 ? scrh/200 : 1;
    int		seed = c->x/cell*7 + fuzzframe*13;
    int		y, from;
    pixel_t	p;

    for (y=c->a ; y<=c->b ; y++)
    {
	from = y + fuzzdir[(unsigned)(seed+y/cell)%FUZZTABLE]*cell;
	if (from < 0)
	    from = 0;
	else if (from >= viewheight)
	    from = viewheight-1;
	p = viewdest[from*scrw+c->x];
	viewdest[y*scrw+c->x] = 0xff000000u
	    | ((((p&0xff00ff)*26)>>5)&0xff00ff) | ((((p&0x00ff00)*26)>>5)&0x00ff00);
    }
}

static void R_DrawStrip (int s)
{
    drawcmd_t*	c = strips[s].cmds;
    drawcmd_t*	end = c + strips[s].num;
    const int	pitch = scrw;

    for ( ; c<end ; c++)
    {
	const byte*		src = c->source;
	const lighttable_t*	map = c->colormap;
	const byte*		trans = c->translation;
	unsigned		u = c->u, v = c->v;
	const unsigned		us = c->ustep, vs = c->vstep;
	int			n = c->b - c->a + 1;
	pixel_t*		dest;

	switch (c->kind)
	{
	  case D_SPAN:
	    dest = viewdest + c->x*pitch + c->a;
	    do
	    {
		*dest++ = map[src[((v>>20)&(63*64)) + (u>>26)]];
		u += us;
		v += vs;
	    } while (--n);
	    break;

	  case D_MASK:
	  {
	    const unsigned mask = c->height;
	    dest = viewdest + c->a*pitch + c->x;
	    do
	    {
		*dest = map[src[(u>>16)&mask]];
		dest += pitch;
		u += us;
	    } while (--n);
	    break;
	  }

	  case D_MODULO:
	  {
	    const unsigned wrap = (c->height+1u)<<16;
	    dest = viewdest + c->a*pitch + c->x;
	    do
	    {
		*dest = map[src[u>>16]];
		dest += pitch;
		u += us;
		if (u >= wrap)
		    u -= wrap;
	    } while (--n);
	    break;
	  }

	  case D_TRANS:
	    dest = viewdest + c->a*pitch + c->x;
	    do
	    {
		*dest = map[trans[src[u>>16]]];
		dest += pitch;
		u += us;
	    } while (--n);
	    break;

	  case D_FUZZ:
	    R_FuzzColumn (c);
	    break;
	}
    }
    strips[s].num = 0;
}

// Also called by the zone allocator before it frees cached graphics.
void R_FlushDraw (void)
{
    if (!pending)
	return;
    pending = 0;
    Mac_Parallel ((viewwidth+STRIPW-1)>>STRIPSHIFT, R_DrawStrip);
}

void R_InitTranslationTables (void)
{
    int		i;
	
    translationtables = Z_Malloc (256*3+255, PU_STATIC, 0);
    translationtables = (byte *)(( (unsigned long)translationtables + 255 )& ~255UL);
    
    // translate just the 16 green colors
    for (i=0 ; i<256 ; i++)
    {
	if (i >= 0x70 && i<= 0x7f)
	{
	    // map green ramp to gray, brown, red
	    translationtables[i] = 0x60 + (i&0xf);
	    translationtables [i+256] = 0x40 + (i&0xf);
	    translationtables [i+512] = 0x20 + (i&0xf);
	}
	else
	{
	    // Keep all other colors as is.
	    translationtables[i] = translationtables[i+256] 
		= translationtables[i+512] = i;
	}
    }
}

void R_InitBuffer (int width, int height)
{
    viewwindowx = (scrw-width)/2;
    viewwindowy = width == scrw ? 0 : (V_Y (SCREENHEIGHT-32)-height)/2;
    viewdest = screens[0] + viewwindowy*scrw + viewwindowx;
}

// Fills the back screen with a pattern and a beveled edge for reduced views.
void R_FillBackScreen (void)
{
    byte*	src;
    int		i;
    int		x1 = viewwindowx, x2 = viewwindowx+scaledviewwidth;
    int		y1 = viewwindowy, y2 = viewwindowy+viewheight;
    int		bx = V_X (8)-V_X (0), by = V_Y (8);

    if (scaledviewwidth == scrw)
	return;

    src = W_CacheLumpName (gamemode == commercial ? "GRNROCK" : "FLOOR7_2", PU_CACHE);
    V_FillFlat (1, src, 0, 0, scrw, V_Y (SCREENHEIGHT-32));

    for (i=x1 ; i<x2 ; i+=bx)
    {
	V_DrawPatchPixel (i, y1-by, 1, W_CacheLumpName ("brdr_t",PU_CACHE));
	V_DrawPatchPixel (i, y2, 1, W_CacheLumpName ("brdr_b",PU_CACHE));
    }
    for (i=y1 ; i<y2 ; i+=by)
    {
	V_DrawPatchPixel (x1-bx, i, 1, W_CacheLumpName ("brdr_l",PU_CACHE));
	V_DrawPatchPixel (x2, i, 1, W_CacheLumpName ("brdr_r",PU_CACHE));
    }
    V_DrawPatchPixel (x1-bx, y1-by, 1, W_CacheLumpName ("brdr_tl",PU_CACHE));
    V_DrawPatchPixel (x2, y1-by, 1, W_CacheLumpName ("brdr_tr",PU_CACHE));
    V_DrawPatchPixel (x1-bx, y2, 1, W_CacheLumpName ("brdr_bl",PU_CACHE));
    V_DrawPatchPixel (x2, y2, 1, W_CacheLumpName ("brdr_br",PU_CACHE));
}

// Restore a rectangle of real pixels from the back screen.
void R_VideoErase (int x1, int y1, int x2, int y2)
{
    for ( ; y1<y2 ; y1++)
	memcpy (screens[0]+y1*scrw+x1, screens[1]+y1*scrw+x1,
		(x2-x1)*sizeof(pixel_t));
}

void R_DrawViewBorder (void)
{
    int		bottom = V_Y (SCREENHEIGHT-32);

    if (scaledviewwidth == scrw)
	return;
    R_VideoErase (0, 0, scrw, viewwindowy);
    R_VideoErase (0, viewwindowy+viewheight, scrw, bottom);
    R_VideoErase (0, viewwindowy, viewwindowx, viewwindowy+viewheight);
    R_VideoErase (viewwindowx+scaledviewwidth, viewwindowy, scrw, viewwindowy+viewheight);
}

void R_NextFuzz (void) { fuzzframe++; }

void R_DropDraw (void) { pending = 0; }
