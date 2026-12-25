// Emacs style mode select   -*- C++ -*- 
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 1993-1996 by id Software, Inc.
//
// This source is available for distribution and/or modification
// only under the terms of the DOOM Source Code License as
// published by id Software. All rights reserved.
//
// The source is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// FITNESS FOR A PARTICULAR PURPOSE. See the DOOM Source Code License
// for more details.
//
// $Log:$
//
// DESCRIPTION:
//	All the clipping: columns, horizontal spans, sky columns.
//
//-----------------------------------------------------------------------------


static const char
rcsid[] = "$Id: r_segs.c,v 1.3 1997/01/29 20:10:19 b1 Exp $";





#include <stdlib.h>

#include <math.h>
#include <string.h>
#include "i_system.h"

#include "doomdef.h"
#include "doomstat.h"

#include "r_local.h"
#include "r_sky.h"


// OPTIMIZE: closed two sided lines as single sided

// True if any of the segs textures might be visible.
boolean		segtextured;	

// False if the back side is the same plane.
boolean		markfloor;	
boolean		markceiling;

boolean		maskedtexture;
int		toptexture;
int		bottomtexture;
int		midtexture;


int		rw_x;
int		rw_stopx;

// Heights relative to the viewer.
int		worldtop;
int		worldbottom;
int		worldhigh;
int		worldlow;

static int	rw_lightnum;
static double	rw_offset;
static double	rw_seglen;
static fixed_t	rw_midtexturemid;
static fixed_t	rw_toptexturemid;
static fixed_t	rw_bottomtexturemid;

extern double	seg_x1, seg_z1, seg_dx, seg_dz, seg_inv0, seg_invstep;

static short*	maskedtexturecol;

// 1/distance, kept in a sane range very close to a wall.
static double R_ClampInv (double inv)
{
    return inv < 1e-6 ? 1e-6 : inv > 4 ? 4 : inv;
}

static int R_WallLight (seg_t* seg, sector_t* sec)
{
    int		lightnum = (sec->lightlevel >> LIGHTSEGSHIFT)+extralight;

    if (seg->v1->y == seg->v2->y)
	lightnum--;
    else if (seg->v1->x == seg->v2->x)
	lightnum++;
    return lightnum;
}

// First row whose center is not above a height; may be off the screen.
static int R_Row (fixed_t height, double yscale)
{
    double	y = ceil (centery - height/65536.0*yscale - 0.5);

    return y < -1 ? -1 : y > viewheight+1 ? viewheight+1 : (int)y;
}

//
// R_RenderMaskedSegRange
//
void
R_RenderMaskedSegRange
( drawseg_t*	ds,
  int		x1,
  int		x2 )
{
    column_t*	col;
    int		lightnum;
    int		texnum;
    double	inv;
    fixed_t	mid;
    
    curline = ds->curline;
    frontsector = curline->frontsector;
    backsector = curline->backsector;
    texnum = texturetranslation[curline->sidedef->midtexture];
    lightnum = R_WallLight (curline, frontsector);

    maskedtexturecol = ds->maskedtexturecol;
    mfloorclip = ds->sprbottomclip;
    mceilingclip = ds->sprtopclip;
    
    // find positioning
    if (curline->linedef->flags & ML_DONTPEGBOTTOM)
    {
	mid = frontsector->floorheight > backsector->floorheight
	    ? frontsector->floorheight : backsector->floorheight;
	mid = mid + textureheight[texnum] - viewz;
    }
    else
    {
	mid = frontsector->ceilingheight<backsector->ceilingheight
	    ? frontsector->ceilingheight : backsector->ceilingheight;
	mid = mid - viewz;
    }
    mid += curline->sidedef->rowoffset;
    dc_texturemid = mid/65536.0;
    
    // draw the columns
    for (dc_x = x1 ; dc_x <= x2 ; dc_x++)
    {
	if (maskedtexturecol[dc_x] != MAXSHORT)
	{
	    inv = R_ClampInv (ds->inv0 + dc_x*ds->invstep);
	    dc_colormap = R_LightMap (lightnum, inv, false);
	    spryscale = inv*focaly;
	    sprtopscreen = centery - dc_texturemid*spryscale;
	    dc_iscale = 1/spryscale;
	    
	    col = (column_t *)( 
		(byte *)R_GetColumn(texnum,maskedtexturecol[dc_x]) -3);
	    R_DrawMaskedColumn (col, COL_POST);
	    maskedtexturecol[dc_x] = MAXSHORT;
	}
    }
}

static void
R_WallTier
( int		texture,
  int		column,
  fixed_t	mid,
  int		yl,
  int		yh )
{
    dc_yl = yl;
    dc_yh = yh;
    dc_texturemid = mid/65536.0;
    dc_height = textureheight[texture]>>FRACBITS;
    dc_source = R_GetColumn (texture, column);
    R_DrawColumn (COL_TEXTURE);
}

//
// R_RenderSegLoop
// Draws zero, one, or two textures (and possibly a masked
//  texture) for walls.
// Can draw or mark the starting pixel of floor and ceiling
//  textures.
//
void R_RenderSegLoop (void)
{
    int			yl;
    int			yh;
    int			mid;
    int			texturecolumn = 0;
    int			top;
    int			bottom;
    double		inv, z, s, yscale;

    for ( ; rw_x < rw_stopx ; rw_x++)
    {
	inv = R_ClampInv (seg_inv0 + rw_x*seg_invstep);
	yscale = inv*focaly;

	// mark floor / ceiling areas
	yl = R_Row (worldtop, yscale);

	// no space above wall?
	if (yl < ceilingclip[rw_x]+1)
	    yl = ceilingclip[rw_x]+1;
	
	if (markceiling)
	{
	    top = ceilingclip[rw_x]+1;
	    bottom = yl-1;

	    if (bottom >= floorclip[rw_x])
		bottom = floorclip[rw_x]-1;

	    if (top <= bottom)
	    {
		ceilingplane->top[rw_x] = top;
		ceilingplane->bottom[rw_x] = bottom;
	    }
	}
		
	yh = R_Row (worldbottom, yscale)-1;

	if (yh >= floorclip[rw_x])
	    yh = floorclip[rw_x]-1;

	if (markfloor)
	{
	    top = yh+1;
	    bottom = floorclip[rw_x]-1;
	    if (top <= ceilingclip[rw_x])
		top = ceilingclip[rw_x]+1;
	    if (top <= bottom)
	    {
		floorplane->top[rw_x] = top;
		floorplane->bottom[rw_x] = bottom;
	    }
	}
	
	// texturecolumn and lighting are independent of wall tiers
	if (segtextured)
	{
	    z = 1/inv;
	    s = ((z*(rw_x+0.5-centerx)/focalx - seg_x1)*seg_dx
		 + (z-seg_z1)*seg_dz)/rw_seglen;
	    if (s < 0)
		s = 0;
	    else if (s > rw_seglen)
		s = rw_seglen;
	    texturecolumn = (int)floor (rw_offset+s);

	    dc_colormap = R_LightMap (rw_lightnum, inv, false);
	    dc_x = rw_x;
	    dc_iscale = 1/yscale;
	}
	
	// draw the wall tiers
	if (midtexture)
	{
	    // single sided line
	    R_WallTier (midtexture, texturecolumn, rw_midtexturemid, yl, yh);
	    ceilingclip[rw_x] = viewheight;
	    floorclip[rw_x] = -1;
	    continue;
	}

	// two sided line
	if (toptexture)
	{
	    // top wall
	    mid = R_Row (worldhigh, yscale)-1;

	    if (mid >= floorclip[rw_x])
		mid = floorclip[rw_x]-1;

	    if (mid >= yl)
	    {
		R_WallTier (toptexture, texturecolumn, rw_toptexturemid, yl, mid);
		ceilingclip[rw_x] = mid;
	    }
	    else
		ceilingclip[rw_x] = yl-1;
	}
	else if (markceiling)
	    ceilingclip[rw_x] = yl-1;
			
	if (bottomtexture)
	{
	    // bottom wall
	    mid = R_Row (worldlow, yscale);

	    // no space above wall?
	    if (mid <= ceilingclip[rw_x])
		mid = ceilingclip[rw_x]+1;
		
	    if (mid <= yh)
	    {
		R_WallTier (bottomtexture, texturecolumn, rw_bottomtexturemid, mid, yh);
		floorclip[rw_x] = mid;
	    }
	    else
		floorclip[rw_x] = yh+1;
	}
	else if (markfloor)
	    floorclip[rw_x] = yh+1;
			
	// save texturecol for backdrawing of masked mid texture
	if (maskedtexture)
	    maskedtexturecol[rw_x] = texturecolumn & 0x3fff;
    }
}

//
// R_StoreWallRange
// A wall segment will be drawn
//  between start and stop pixels (inclusive).
//
void
R_StoreWallRange
( int	start,
  int	stop )
{
    fixed_t		vtop;

    // don't overflow and crash
    if (ds_p == &drawsegs[MAXDRAWSEGS])
	return;		
		
#ifdef RANGECHECK
    if (start >=viewwidth || start > stop)
	I_Error ("Bad R_RenderWallRange: %i to %i", start , stop);
#endif
    
    sidedef = curline->sidedef;
    linedef = curline->linedef;

    // mark the segment as visible for auto map
    linedef->flags |= ML_MAPPED;
    
    ds_p->x1 = rw_x = start;
    ds_p->x2 = stop;
    ds_p->curline = curline;
    rw_stopx = stop+1;
    
    // distance as a function of the column
    ds_p->inv0 = seg_inv0;
    ds_p->invstep = seg_invstep;
    ds_p->scale1 = R_ClampInv (seg_inv0 + start*seg_invstep);
    ds_p->scale2 = R_ClampInv (seg_inv0 + stop*seg_invstep);
    
    // calculate texture boundaries
    //  and decide if floor / ceiling marks are needed
    worldtop = frontsector->ceilingheight - viewz;
    worldbottom = frontsector->floorheight - viewz;
	
    midtexture = toptexture = bottomtexture = maskedtexture = 0;
    ds_p->maskedtexturecol = NULL;
	
    if (!backsector)
    {
	// single sided line
	midtexture = texturetranslation[sidedef->midtexture];
	// a single sided line is terminal, so it must mark ends
	markfloor = markceiling = true;
	if (linedef->flags & ML_DONTPEGBOTTOM)
	{
	    vtop = frontsector->floorheight +
		textureheight[sidedef->midtexture];
	    // bottom of texture at bottom
	    rw_midtexturemid = vtop - viewz;	
	}
	else
	{
	    // top of texture at top
	    rw_midtexturemid = worldtop;
	}
	rw_midtexturemid += sidedef->rowoffset;

	ds_p->silhouette = SIL_BOTH;
	ds_p->sprtopclip = screenheightarray;
	ds_p->sprbottomclip = negonearray;
	ds_p->bsilheight = MAXINT;
	ds_p->tsilheight = MININT;
    }
    else
    {
	// two sided line
	ds_p->sprtopclip = ds_p->sprbottomclip = NULL;
	ds_p->silhouette = 0;
	
	if (frontsector->floorheight > backsector->floorheight)
	{
	    ds_p->silhouette = SIL_BOTTOM;
	    ds_p->bsilheight = frontsector->floorheight;
	}
	else if (backsector->floorheight > viewz)
	{
	    ds_p->silhouette = SIL_BOTTOM;
	    ds_p->bsilheight = MAXINT;
	    // ds_p->sprbottomclip = negonearray;
	}
	
	if (frontsector->ceilingheight < backsector->ceilingheight)
	{
	    ds_p->silhouette |= SIL_TOP;
	    ds_p->tsilheight = frontsector->ceilingheight;
	}
	else if (backsector->ceilingheight < viewz)
	{
	    ds_p->silhouette |= SIL_TOP;
	    ds_p->tsilheight = MININT;
	    // ds_p->sprtopclip = screenheightarray;
	}
		
	if (backsector->ceilingheight <= frontsector->floorheight)
	{
	    ds_p->sprbottomclip = negonearray;
	    ds_p->bsilheight = MAXINT;
	    ds_p->silhouette |= SIL_BOTTOM;
	}
	
	if (backsector->floorheight >= frontsector->ceilingheight)
	{
	    ds_p->sprtopclip = screenheightarray;
	    ds_p->tsilheight = MININT;
	    ds_p->silhouette |= SIL_TOP;
	}
	
	worldhigh = backsector->ceilingheight - viewz;
	worldlow = backsector->floorheight - viewz;
		
	// hack to allow height changes in outdoor areas
	if (frontsector->ceilingpic == skyflatnum 
	    && backsector->ceilingpic == skyflatnum)
	{
	    worldtop = worldhigh;
	}
	
			
	if (worldlow != worldbottom 
	    || backsector->floorpic != frontsector->floorpic
	    || backsector->lightlevel != frontsector->lightlevel)
	{
	    markfloor = true;
	}
	else
	{
	    // same plane on both sides
	    markfloor = false;
	}
	
			
	if (worldhigh != worldtop 
	    || backsector->ceilingpic != frontsector->ceilingpic
	    || backsector->lightlevel != frontsector->lightlevel)
	{
	    markceiling = true;
	}
	else
	{
	    // same plane on both sides
	    markceiling = false;
	}
	
	if (backsector->ceilingheight <= frontsector->floorheight
	    || backsector->floorheight >= frontsector->ceilingheight)
	{
	    // closed door
	    markceiling = markfloor = true;
	}
	

	if (worldhigh < worldtop)
	{
	    // top texture
	    toptexture = texturetranslation[sidedef->toptexture];
	    if (linedef->flags & ML_DONTPEGTOP)
	    {
		// top of texture at top
		rw_toptexturemid = worldtop;
	    }
	    else
	    {
		vtop =
		    backsector->ceilingheight
		    + textureheight[sidedef->toptexture];
		
		// bottom of texture
		rw_toptexturemid = vtop - viewz;	
	    }
	}
	if (worldlow > worldbottom)
	{
	    // bottom texture
	    bottomtexture = texturetranslation[sidedef->bottomtexture];

	    if (linedef->flags & ML_DONTPEGBOTTOM )
	    {
		// bottom of texture at bottom
		// top of texture at top
		rw_bottomtexturemid = worldtop;
	    }
	    else	// top of texture at top
		rw_bottomtexturemid = worldlow;
	}
	rw_toptexturemid += sidedef->rowoffset;
	rw_bottomtexturemid += sidedef->rowoffset;
	
	// allocate space for masked texture tables
	if (sidedef->midtexture)
	{
	    // masked midtexture
	    maskedtexture = true;
	    ds_p->maskedtexturecol = maskedtexturecol = lastopening - rw_x;
	    lastopening += rw_stopx - rw_x;
	}
    }
    
    // calculate rw_offset (only needed for textured lines)
    segtextured = midtexture | toptexture | bottomtexture | maskedtexture;

    if (segtextured)
    {
	rw_offset = (sidedef->textureoffset + curline->offset)/65536.0;
	rw_seglen = sqrt (seg_dx*seg_dx + seg_dz*seg_dz);
	rw_lightnum = R_WallLight (curline, frontsector);
    }
    
    // if a floor / ceiling plane is on the wrong side
    //  of the view plane, it is definitely invisible
    //  and doesn't need to be marked.
    
  
    if (frontsector->floorheight >= viewz)
    {
	// above view plane
	markfloor = false;
    }
    
    if (frontsector->ceilingheight <= viewz 
	&& frontsector->ceilingpic != skyflatnum)
    {
	// below view plane
	markceiling = false;
    }

    
    // render it
    if (markceiling)
	ceilingplane = R_CheckPlane (ceilingplane, rw_x, rw_stopx-1);
    
    if (markfloor)
	floorplane = R_CheckPlane (floorplane, rw_x, rw_stopx-1);

    R_RenderSegLoop ();

    
    // save sprite clipping info
    if ( ((ds_p->silhouette & SIL_TOP) || maskedtexture)
	 && !ds_p->sprtopclip)
    {
	memcpy (lastopening, ceilingclip+start, 2*(rw_stopx-start));
	ds_p->sprtopclip = lastopening - start;
	lastopening += rw_stopx - start;
    }
    
    if ( ((ds_p->silhouette & SIL_BOTTOM) || maskedtexture)
	 && !ds_p->sprbottomclip)
    {
	memcpy (lastopening, floorclip+start, 2*(rw_stopx-start));
	ds_p->sprbottomclip = lastopening - start;
	lastopening += rw_stopx - start;	
    }

    if (maskedtexture && !(ds_p->silhouette&SIL_TOP))
    {
	ds_p->silhouette |= SIL_TOP;
	ds_p->tsilheight = MININT;
    }
    if (maskedtexture && !(ds_p->silhouette&SIL_BOTTOM))
    {
	ds_p->silhouette |= SIL_BOTTOM;
	ds_p->bsilheight = MAXINT;
    }
    ds_p++;
}

