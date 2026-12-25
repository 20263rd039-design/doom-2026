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
//	Rendering main loop and setup functions,
//	 utility functions (BSP, geometry, trigonometry).
//	See tables.c, too.
//
//-----------------------------------------------------------------------------


static const char rcsid[] = "$Id: r_main.c,v 1.5 1997/02/03 22:45:12 b1 Exp $";



#include <stdlib.h>
#include <math.h>


#include "doomdef.h"
#include "d_net.h"

#include "m_bbox.h"

#include "r_local.h"
#include "r_sky.h"
#include "i_system.h"
#include "p_local.h"
#include "doomstat.h"
#include "v_video.h"
#include "hd.h"








int			viewangleoffset;

// increment every time a check is made
int			validcount = 1;		


lighttable_t*		fixedcolormap;

double			vx, vy, vz;
double			viewcos, viewsin;
double			focalx, focaly;
double			centerx, centery;

// just for profiling purposes
int			framecount;	

int			sscount;
int			linecount;
int			loopcount;

fixed_t			viewx;
fixed_t			viewy;
fixed_t			viewz;

angle_t			viewangle;

player_t*		viewplayer;

// The xtoviewangleangle[] table maps a screen pixel
// to the lowest viewangle that maps back to x ranges
// from clipangle to -clipangle.
angle_t			xtoviewangle[MAXSCRW+1];


// UNUSED.
// The finetangentgent[angle+FINEANGLES/4] table
// holds the fixed_t tangent values for view angles,
// ranging from MININT to 0 to MAXINT.
// fixed_t		finetangent[FINEANGLES/2];

// fixed_t		finesine[5*FINEANGLES/4];
fixed_t*		finecosine = &finesine[FINEANGLES/4];


// bumped light from gun blasts
int			extralight;			



//
// R_AddPointToBox
// Expand a given bbox
// so that it encloses a given point.
//
void
R_AddPointToBox
( int		x,
  int		y,
  fixed_t*	box )
{
    if (x< box[BOXLEFT])
	box[BOXLEFT] = x;
    if (x> box[BOXRIGHT])
	box[BOXRIGHT] = x;
    if (y< box[BOXBOTTOM])
	box[BOXBOTTOM] = y;
    if (y> box[BOXTOP])
	box[BOXTOP] = y;
}


//
// R_PointOnSide
// Traverse BSP (sub) tree,
//  check point against partition plane.
// Returns side 0 (front) or 1 (back).
//
int
R_PointOnSide
( fixed_t	x,
  fixed_t	y,
  node_t*	node )
{
    fixed_t	dx;
    fixed_t	dy;
    fixed_t	left;
    fixed_t	right;
	
    if (!node->dx)
    {
	if (x <= node->x)
	    return node->dy > 0;
	
	return node->dy < 0;
    }
    if (!node->dy)
    {
	if (y <= node->y)
	    return node->dx < 0;
	
	return node->dx > 0;
    }
	
    dx = (x - node->x);
    dy = (y - node->y);
	
    // Try to quickly decide by looking at sign bits.
    if ( (node->dy ^ node->dx ^ dx ^ dy)&0x80000000 )
    {
	if  ( (node->dy ^ dx) & 0x80000000 )
	{
	    // (left is negative)
	    return 1;
	}
	return 0;
    }

    left = FixedMul ( node->dy>>FRACBITS , dx );
    right = FixedMul ( dy , node->dx>>FRACBITS );
	
    if (right < left)
    {
	// front side
	return 0;
    }
    // back side
    return 1;			
}


int
R_PointOnSegSide
( fixed_t	x,
  fixed_t	y,
  seg_t*	line )
{
    fixed_t	lx;
    fixed_t	ly;
    fixed_t	ldx;
    fixed_t	ldy;
    fixed_t	dx;
    fixed_t	dy;
    fixed_t	left;
    fixed_t	right;
	
    lx = line->v1->x;
    ly = line->v1->y;
	
    ldx = line->v2->x - lx;
    ldy = line->v2->y - ly;
	
    if (!ldx)
    {
	if (x <= lx)
	    return ldy > 0;
	
	return ldy < 0;
    }
    if (!ldy)
    {
	if (y <= ly)
	    return ldx < 0;
	
	return ldx > 0;
    }
	
    dx = (x - lx);
    dy = (y - ly);
	
    // Try to quickly decide by looking at sign bits.
    if ( (ldy ^ ldx ^ dx ^ dy)&0x80000000 )
    {
	if  ( (ldy ^ dx) & 0x80000000 )
	{
	    // (left is negative)
	    return 1;
	}
	return 0;
    }

    left = FixedMul ( ldy>>FRACBITS , dx );
    right = FixedMul ( dy , ldx>>FRACBITS );
	
    if (right < left)
    {
	// front side
	return 0;
    }
    // back side
    return 1;			
}


//
// R_PointToAngle
// To get a global angle from cartesian coordinates,
//  the coordinates are flipped until they are in
//  the first octant of the coordinate system, then
//  the y (<=x) is scaled and divided by x to get a
//  tangent (slope) value which is looked up in the
//  tantoangle[] table.

//




angle_t
R_PointToAngle
( fixed_t	x,
  fixed_t	y )
{	
    x -= viewx;
    y -= viewy;
    
    if ( (!x) && (!y) )
	return 0;

    if (x>= 0)
    {
	// x >=0
	if (y>= 0)
	{
	    // y>= 0

	    if (x>y)
	    {
		// octant 0
		return tantoangle[ SlopeDiv(y,x)];
	    }
	    else
	    {
		// octant 1
		return ANG90-1-tantoangle[ SlopeDiv(x,y)];
	    }
	}
	else
	{
	    // y<0
	    y = -y;

	    if (x>y)
	    {
		// octant 8
		return -tantoangle[SlopeDiv(y,x)];
	    }
	    else
	    {
		// octant 7
		return ANG270+tantoangle[ SlopeDiv(x,y)];
	    }
	}
    }
    else
    {
	// x<0
	x = -x;

	if (y>= 0)
	{
	    // y>= 0
	    if (x>y)
	    {
		// octant 3
		return ANG180-1-tantoangle[ SlopeDiv(y,x)];
	    }
	    else
	    {
		// octant 2
		return ANG90+ tantoangle[ SlopeDiv(x,y)];
	    }
	}
	else
	{
	    // y<0
	    y = -y;

	    if (x>y)
	    {
		// octant 4
		return ANG180+tantoangle[ SlopeDiv(y,x)];
	    }
	    else
	    {
		 // octant 5
		return ANG270-1-tantoangle[ SlopeDiv(x,y)];
	    }
	}
    }
    return 0;
}


angle_t
R_PointToAngle2
( fixed_t	x1,
  fixed_t	y1,
  fixed_t	x2,
  fixed_t	y2 )
{	
    viewx = x1;
    viewy = y1;
    
    return R_PointToAngle (x2, y2);
}


fixed_t
R_PointToDist
( fixed_t	x,
  fixed_t	y )
{
    int		angle;
    fixed_t	dx;
    fixed_t	dy;
    fixed_t	temp;
    fixed_t	dist;
	
    dx = abs(x - viewx);
    dy = abs(y - viewy);
	
    if (dy>dx)
    {
	temp = dx;
	dx = dy;
	dy = temp;
    }
	
    if (!dx)
	return 0;		// standing exactly on the vertex

    angle = (tantoangle[ FixedDiv(dy,dx)>>DBITS ]+ANG90) >> ANGLETOFINESHIFT;

    // use as cosine
    dist = FixedDiv (dx, finesine[angle] );	
	
    return dist;
}




//
// R_InitPointToAngle
//
void R_InitPointToAngle (void)
{
    // UNUSED - now getting from tables.c
#if 0
    int	i;
    long	t;
    float	f;
//
// slope (tangent) to angle lookup
//
    for (i=0 ; i<=SLOPERANGE ; i++)
    {
	f = atan( (float)i/SLOPERANGE )/(3.141592657*2);
	t = 0xffffffff*f;
	tantoangle[i] = t;
    }
#endif
}


// Light map for a sector light level at 1/distance. The original falls off
//  the same way, but in coarse steps.
lighttable_t* R_LightMap (int lightnum, double scale, boolean isplane)
{
    double	level = 1280*scale;
    int		i;

    if (fixedcolormap)
	return fixedcolormap;
    if (!isplane && level > 23.5)
	level = 23.5;
    if (lightnum < 0)
	lightnum = 0;
    else if (lightnum >= LIGHTLEVELS)
	lightnum = LIGHTLEVELS-1;
    level = ((LIGHTLEVELS-1-lightnum)*4 - level)*LIGHTSUB;
    i = level < 0 ? 0 : level > (NUMCOLORMAPS-1)*LIGHTSUB
	? (NUMCOLORMAPS-1)*LIGHTSUB : (int)level;
    return colormaps + i*256;
}



//
// Smooth motion. The game still runs at 35 tics per second; the renderer
//  draws positions between the previous tic and the current one.
//
double		r_frac = 1;
fixed_t		oldpsprites[NUMPSPRITES][2];
static fixed_t	oldviewz[MAXPLAYERS];
static mobj_t*	oldmo[MAXPLAYERS];
static sector_t* oldsectors;
static int	oldnumsectors;
static fixed_t	(*oldheights)[2];
static fixed_t	(*realheights)[2];

fixed_t R_Lerp (fixed_t from, fixed_t to)
{
    double	d = (double)to-from;

    // Nothing moves this far in one tic, except by teleporting.
    if (r_frac >= 1 || d > 128.0*FRACUNIT || d < -128.0*FRACUNIT)
	return to;
    return from + (fixed_t)(d*r_frac);
}

angle_t R_LerpAngle (angle_t from, angle_t to)
{
    if (r_frac >= 1)
	return to;
    return from + (angle_t)(int)((double)(int)(to-from)*r_frac);
}

void R_ResetInterp (mobj_t* mo)
{
    int		i;

    mo->oldx = mo->x;
    mo->oldy = mo->y;
    mo->oldz = mo->z;
    mo->oldangle = mo->angle;
    for (i=0 ; i<MAXPLAYERS ; i++)
	if (oldmo[i] == mo)
	    oldmo[i] = NULL;
}

// Called before every tic.
void R_Snapshot (void)
{
    thinker_t*	th;
    int		i;

    for (th=thinkercap.next ; th && th!=&thinkercap ; th=th->next)
	if (th->function.acp1 == (actionf_p1)P_MobjThinker)
	    R_ResetInterp ((mobj_t *)th);
    for (i=0 ; i<MAXPLAYERS ; i++)
    {
	oldmo[i] = playeringame[i] && leveltime ? players[i].mo : NULL;
	oldviewz[i] = players[i].viewz;
    }
    for (i=0 ; i<NUMPSPRITES ; i++)
    {
	oldpsprites[i][0] = players[displayplayer].psprites[i].sx;
	oldpsprites[i][1] = players[displayplayer].psprites[i].sy;
    }
    if (numsectors != oldnumsectors)
    {
	oldheights = realloc (oldheights, numsectors*sizeof(*oldheights));
	realheights = realloc (realheights, numsectors*sizeof(*realheights));
	if (!oldheights || !realheights)
	    I_Error ("R_Snapshot: out of memory");
    }
    oldnumsectors = numsectors;
    oldsectors = sectors;
    for (i=0 ; i<numsectors ; i++)
    {
	oldheights[i][0] = sectors[i].floorheight;
	oldheights[i][1] = sectors[i].ceilingheight;
    }
}

// Moving floors and ceilings: the renderer sees the in-between heights,
//  the real ones come back right after drawing.
static boolean R_MoveSectors (void)
{
    int		i;

    if (r_frac >= 1 || sectors != oldsectors || numsectors != oldnumsectors)
	return false;
    for (i=0 ; i<numsectors ; i++)
    {
	realheights[i][0] = sectors[i].floorheight;
	realheights[i][1] = sectors[i].ceilingheight;
	sectors[i].floorheight = R_Lerp (oldheights[i][0], sectors[i].floorheight);
	sectors[i].ceilingheight = R_Lerp (oldheights[i][1], sectors[i].ceilingheight);
    }
    return true;
}

static void R_RestoreSectors (void)
{
    int		i;

    for (i=0 ; i<numsectors ; i++)
    {
	sectors[i].floorheight = realheights[i][0];
	sectors[i].ceilingheight = realheights[i][1];
    }
}



//
// R_SetViewSize
// Do not really change anything here,
//  because it might be in the middle of a refresh.
// The change will take effect next refresh.
//
boolean		setsizeneeded;
int		setblocks;
int		setdetail;


void
R_SetViewSize
( int		blocks,
  int		detail )
{
    setsizeneeded = true;
    setblocks = blocks;
    setdetail = detail;
}


//
// R_ExecuteSetViewSize
//
void R_ExecuteSetViewSize (void)
{
    int		i;

    setsizeneeded = false;

    if (setblocks == 11)
    {
	scaledviewwidth = scrw;
	viewheight = scrh;
    }
    else if (setblocks == 10)
    {
	scaledviewwidth = scrw;
	viewheight = V_Y (SCREENHEIGHT-32);
    }
    else
    {
	scaledviewwidth = setblocks*scrw/10;
	viewheight = setblocks*V_Y (SCREENHEIGHT-32)/10;
    }
    viewwidth = scaledviewwidth;
	
    // The original field of view on the central 4:3 area, more at the sides.
    centerx = viewwidth*0.5;
    centery = viewheight*0.5;
    focalx = v_w*0.5*viewwidth/scrw;
    focaly = scrh*0.8*viewwidth/scrw;

    R_InitBuffer (scaledviewwidth, viewheight);
	
    for (i=0 ; i<=viewwidth ; i++)
	xtoviewangle[i] = (angle_t)(int)(atan ((centerx-i-0.5)/focalx)
					  *(2147483648.0/M_PI));
    
    // thing clipping
    for (i=0 ; i<viewwidth ; i++)
	screenheightarray[i] = viewheight;
}



//
// R_Init
//
extern int	detailLevel;
extern void	R_NextFuzz (void);
extern void	R_DropDraw (void);
extern int	screenblocks;



void R_Init (void)
{
    R_InitData ();
    printf ("\nR_InitData");
    R_InitPointToAngle ();
    printf ("\nR_InitPointToAngle");
    // viewwidth / viewheight / detailLevel are set by the defaults
    printf ("\nR_InitTables");

    R_SetViewSize (screenblocks, detailLevel);
    R_InitPlanes ();
    printf ("\nR_InitPlanes");
    R_InitSkyMap ();
    printf ("\nR_InitSkyMap");
    R_InitTranslationTables ();
    printf ("\nR_InitTranslationsTables");
	
    framecount = 0;
}


//
// R_PointInSubsector
//
subsector_t*
R_PointInSubsector
( fixed_t	x,
  fixed_t	y )
{
    node_t*	node;
    int		side;
    int		nodenum;

    // single subsector is a special case
    if (!numnodes)				
	return subsectors;
		
    nodenum = numnodes-1;

    while (! (nodenum & NF_SUBSECTOR) )
    {
	node = &nodes[nodenum];
	side = R_PointOnSide (x, y, node);
	nodenum = node->children[side];
    }
	
    return &subsectors[nodenum & ~NF_SUBSECTOR];
}



//
// R_SetupFrame
//
void R_SetupFrame (player_t* player)
{		
    mobj_t*	mo = player->mo;
    int		p = player-players;
    double	frac = r_frac;
    double	a;

    // Just spawned or teleported: no motion to smooth.
    if (oldmo[p] != mo)
	r_frac = 1;

    viewplayer = player;
    viewx = R_Lerp (mo->oldx, mo->x);
    viewy = R_Lerp (mo->oldy, mo->y);
    viewz = R_Lerp (oldviewz[p], player->viewz);
    viewangle = R_LerpAngle (mo->oldangle, mo->angle) + viewangleoffset;
    r_frac = frac;
    extralight = player->extralight;

    vx = viewx/65536.0;
    vy = viewy/65536.0;
    vz = viewz/65536.0;
    a = viewangle*(M_PI/2147483648.0);
    viewsin = sin (a);
    viewcos = cos (a);
	
    sscount = 0;
	
    if (player->fixedcolormap)
	fixedcolormap = colormaps + player->fixedcolormap*LIGHTSUB*256;
    else
	fixedcolormap = 0;
		
    framecount++;
    validcount++;
    R_NextFuzz ();
}



//
// R_RenderView
//
void R_RenderPlayerView (player_t* player)
{	
    boolean	moved = R_MoveSectors ();

    R_SetupFrame (player);

    // Clear buffers.
    R_ClearClipSegs ();
    R_ClearDrawSegs ();
    R_ClearPlanes ();
    R_ClearSprites ();
    
    // check for new console commands.
    NetUpdate ();

    // The head node is the last node output.
    R_RenderBSPNode (numnodes-1);
    
    // Check for new console commands.
    NetUpdate ();
    
    if (hd_on)
    {
	// The old renderer only marked the lines seen for the map.
	R_DropDraw ();
	HD_Render ();
	if (moved)
	    R_RestoreSectors ();
	return;
    }

    R_DrawPlanes ();
    
    // Check for new console commands.
    NetUpdate ();
    
    R_DrawMasked ();
    R_FlushDraw ();
    if (moved)
	R_RestoreSectors ();

    // Check for new console commands.
    NetUpdate ();				
}
