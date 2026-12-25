// Turns the DOOM world into polygons, materials and lights for the modern
// renderer. Rebuilt every frame, so every moving floor and door just works.
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "doomdef.h"
#include "doomstat.h"
#include "i_system.h"
#include "z_zone.h"
#include "w_wad.h"
#include "m_swap.h"
#include "m_bbox.h"
#include "p_local.h"
#include "r_local.h"
#include "r_sky.h"
#include "v_video.h"
#include "info.h"
#include "hd.h"
#include "voz.h"

#define ZS	1.2f		// DOOM pixels were 1.2 times as tall as wide
#define U(f)	((f)/65536.0f)

int		hd_on;
float		hd_pitch;
int		hd_menu;

extern char*	sprnames[];
extern int	numsprites;
extern int	numtextures, numflats;
extern int	R_TexturePixels (int tex, unsigned** out, int* w, int* h, char* name);

static int FLATID (int f) { return numtextures+f; }
static int SPRID (int s) { return numtextures+numflats+s; }
static int BLOBID (void) { return numtextures+numflats+numspritelumps; }
int HD_NumTextures (void) { return BLOBID ()+1; }

// ------------------------------------------------------------------ materials

static int has (const char* n, const char* list)
{
    char	buf[16];
    int		i;

    while (*list)
    {
	for (i=0 ; *list && *list != ' ' ; list++)
	    if (i < 15) buf[i++] = *list;
	buf[i] = 0;
	while (*list == ' ') list++;
	if (i && !strncasecmp (n, buf, i))
	    return 1;
    }
    return 0;
}

static void HD_Classify (const char* n, int isflat, hdmaterial_t* m)
{
    m->rough = 0.85f; m->metal = 0; m->emissive = 0; m->bump = 1; m->kind = K_STONE;

    if (has (n, "NUKAGE FWATER SWATER LAVA BLOOD SLIME01 SLIME02 SLIME03 SLIME04 SLIME05 SLIME06 SLIME07 SLIME08")
	&& isflat)
    {
	m->kind = K_LIQUID; m->rough = 0.08f; m->bump = 0.4f;
	if (has (n, "LAVA")) { m->emissive = 5; m->rough = 0.6f; }
	if (has (n, "NUKAGE SLIME")) m->emissive = 0.8f;
	return;
    }
    if (has (n, "SHAWN METAL SUPPORT DOOR BIGDOOR STEP PLAT PIPE BRONZE SILVER TEKWALL TEKGREN TEKBRON TEKLITE COMP SPCDOOR SPACEW BROWNPIP STARG STARTAN STARBR GRAY MODWALL SW1 SW2 LITE MIDBARS MIDGRATE MIDBRONZ MIDSPACE NUKEDGE EXIT DOORTRAK WOODMET AQMETL AQPIPE AQPANL AQSUPP AQSECT AQDOOR AQLITE AQRUST AQTRIM FLAT4 FLAT14 FLAT20 FLAT23 FLAT22 FLAT17 FLAT1_ FLAT3 FLAT9 FLOOR4 FLOOR3 FLOOR1 FLOOR0 FLOOR5 CEIL TLITE CONS STEP CRATE CRAT GATE SLIME14 SLIME15 SLIME16 FCGRATE BRNSMAL BRNBIG BROWN COMP01 BASE MOD1 MOD2 MOD3"))
    {
	m->kind = K_METAL; m->rough = 0.42f; m->metal = 0.55f; m->bump = 0.9f;
    }
    else if (has (n, "WOOD PAN CRAT A-WOOD A-MYWOOD FLAT5_1 FLAT5_2 BIGDOOR5 BIGDOOR6 BIGDOOR7"))
    {
	m->kind = K_WOOD; m->rough = 0.6f;
    }
    else if (has (n, "SKIN SKSNAKE SKSPINE SP_FACE DBRAIN SFLR FIRE BFALL SLOPPY"))
    {
	m->kind = K_FLESH; m->rough = 0.35f; m->bump = 1.3f;
    }
    else if (has (n, "MARB GST STUCCO TILE DEM FLOOR7_2"))
    {
	m->rough = 0.3f; m->bump = 0.8f;
    }
    if (has (n, "LITE TLITE AQLITE BRICKLIT TEKLITE CEIL1_2 CEIL1_3 FLOOR1_7 FLAT2 FLAT17 FLAT22 GRNLITE EXITSIGN EXITSGN CEIL3_4 CEIL3_6 GATE4 LITEMET LITESTON CRATELIT"))
	m->emissive = 5;
    else if (has (n, "COMP SW1 SW2 SPACEW PLANET CONS EXIT AQCOMP GATE SILVER3 TEKWALL AQPANL"))
	m->emissive = 2.2f;
    else if (has (n, "FIRE LAVA ROCKRED SP_HOT"))
	m->emissive = 4;
    else if (has (n, "SFALL SLADRIP"))
	m->emissive = 0.8f;
}

static void HD_PatchPixels (patch_t* p, unsigned** out, int* w, int* h)
{
    int		x, i;

    *w = SHORT(p->width);
    *h = SHORT(p->height);
    *out = calloc (*w * *h, 4);
    for (x=0 ; x<*w ; x++)
    {
	column_t* c = (column_t *)((byte *)p + LONG(p->columnofs[x]));
	while (c->topdelta != 0xff)
	{
	    for (i=0 ; i<c->length ; i++)
		if (c->topdelta+i < *h)
		    (*out)[(c->topdelta+i)*(*w)+x] = pal32[((byte *)c)[3+i]];
	    c = (column_t *)((byte *)c + c->length + 4);
	}
    }
}

// Photographed materials, in the order of modelos/mat_*.
enum { P_PLATES=1, P_RUST, P_RIVETS, P_TREAD, P_MARBLE, P_SMOOTH, P_CONCRETE, P_BRICK, P_BLOCKS, P_ROCK, P_SAND, P_PLANKS };
static const struct { int mat; float blend, span, shine; const char* names; } photos[] =
{
    // First match wins. Faces, signs and machines keep their drawing underneath.
    { P_RIVETS, .35f, 128, .35f, "SW1 SW2 COMP LITE TEKLITE EXIT DOORBLU DOORRED DOORYEL PLANET SILVER3 SPACEW CONS TLITE GATE AQLITE AQCOMP AQPANL DLEVSIGN M_TEC DOC DOG DOK DO CR CARL TY EG CUBICLE ZZZFACE" },
    { P_MARBLE, .4f, 128, 0, "MARBFAC GSTLION GSTGARG GSTSATYR GSTFONT STONGARG MURAL BIGMURAL" },
    { P_PLANKS, .4f, 128, 0, "WOODGARG WOODSKUL WOODMET PANBOOK PANCASE BIGDOOR5 BIGDOOR6 BIGDOOR7 PANBORD CRATOP CRATE CRATINY CRATWIDE CRATELIT" },
    { P_ROCK, .3f, 128, 0, "ROCKRED FIRE SKUL SP_ SKIN SKSNAKE SKSPINE DBRAIN SFLR" },
    { P_BRICK, 1, 128, 0, "BRICK BIGBRIK AQBRIK A-BRICK A-BRBRK A-BRBK A-DBRI A-PBR A-BROCK A-BROK ZZWOLF ESPI CR" },
    { P_BLOCKS, 1, 128, 0, "STONE SMSTONE GSTONE GSTVINE BSTONE A-MOSBRI A-MOSBK GRAYVINE STONPOIS BROVINE" },
    { P_ROCK, 1, 160, 0, "ROCK TANROCK ASHWALL RROCK AROCK CAVERN A-ROCK A-DROCK A-REDROK A-MOSR SP_ROCK CRACKLE MTNT GRNROCK BLAKWAL ICKWALL FLAT5_6 ZIMMER SLOPPY" },
    { P_SAND, 1, 160, 0, "FLAT10 A-MUD AQDIRT FLOOR6_ MFLR8_4 MFLR8_2 MFLR8_3 GRASS FLAT5_7 FLAT5_8 SLIME09 SLIME10 SLIME11 SLIME12" },
    { P_MARBLE, 1, 128, .05f, "MARB FLOOR7_2 FLOOR7_1 DEM1 A-MARBLE A-TILE TILE AQTILE FLAT8 CEIL4_ COMPTILE" },
    { P_PLANKS, 1, 128, 0, "WOOD PANEL PANBLACK PANBLUE PANRED A-WOOD A-MYWOOD FLAT5_1 FLAT5_2 FLAT5_5 MFLR8_1" },
    { P_SMOOTH, 1, 160, 0, "STUCCO CEMENT AQCONC A-CONCTE CEIL3_ CEIL5_3 FLAT19 FLAT18 FLAT1_ A-YELLOW" },
    { P_CONCRETE, 1, 160, 0, "ASPHALT FLOOR0_ FLAT5_4 FLAT5_3 FLAT5 FLAT1 FLAT9 GRAY" },
    { P_TREAD, 1, 64, .4f, "FLAT14 FLAT4 FLAT3 FLAT22 FLOOR4_ FLOOR5_ STEP CEIL5_1 SLIME13 SLIME14 SLIME15 SLIME16 MWALK FCGRATE" },
    { P_RUST, .8f, 128, .25f, "BROWN BRN RUST AQRUST AQSECT NUKE SLAD REDWALL BRONZE A-GRATE PIPE" },
    { P_PLATES, .8f, 128, .4f, "SHAWN METAL SILVER AQMETL YELMETAL SUPPORT DOORSTOP DOORTRAK FLAT23 FLAT20 CEIL5_2" },
    { P_RIVETS, .55f, 128, .35f, "" },	// everything else is a machine-made wall
};

static void HD_Photo (const char* n, hdmaterial_t* m)
{
    int		i, last = sizeof(photos)/sizeof(photos[0])-1;

    if (m->kind == K_LIQUID || m->kind == K_SKY)
	return;
    for (i=0 ; i<last ; i++)
	if (has (n, photos[i].names))
	    break;
    m->photo = photos[i].mat;
    m->blend = photos[i].blend;
    m->span = photos[i].span;
    m->shine = photos[i].shine;
}

int HD_TexturePixels (int id, unsigned** out, int* w, int* h, hdmaterial_t* m)
{
    char	name[9];
    int		i;

    memset (m, 0, sizeof(*m));
    if (id == BLOBID ())
    {
	*w = *h = 4;
	*out = calloc (16, 4);
	m->kind = K_BLOB;
    }
    else if (id >= SPRID (0))
    {
	HD_PatchPixels (W_CacheLumpNum (firstspritelump+id-SPRID (0), PU_CACHE), out, w, h);
	m->kind = K_SPRITE; m->rough = 0.55f; m->bump = 1; m->emissive = 3;
    }
    else if (id >= FLATID (0))
    {
	byte* src = W_CacheLumpNum (firstflat+id-FLATID (0), PU_CACHE);
	*w = *h = 64;
	*out = malloc (4096*4);
	for (i=0 ; i<4096 ; i++)
	    (*out)[i] = pal32[src[i]];
	memcpy (name, lumpinfo[firstflat+id-FLATID (0)].name, 8);
	name[8] = 0;
	HD_Classify (name, 1, m);
	HD_Photo (name, m);
	if (id == FLATID (skyflatnum))
	    m->kind = K_SKY;
    }
    else
    {
	R_TexturePixels (id, out, w, h, name);
	HD_Classify (name, 0, m);
	HD_Photo (name, m);
    }
    m->w = *w;
    m->h = *h;
    return 1;
}

// ------------------------------------------------------------------- geometry

typedef struct { double x, y; } pt_t;
typedef struct { int first, num; sector_t* sec; float cx, cy, area; } poly_t;
typedef struct { int tex, first, count; } prim_t;	// convex fans

static pt_t*	pts;
static int	numpts, maxpts;
static poly_t*	polys;

static hdvert_t* verts;
static int	nverts, maxverts;
static unsigned* indices;
static int	nindex, maxindex;
static prim_t*	prims;
static int	nprims, maxprims;
static int*	texstart;
static hdbatch_t* batches;

typedef struct
{
    float	x, y, z;
    float	r, g, b, radius;
    sector_t*	sec;		// scales with the light level, may be NULL
    int		ceiling;	// 1: follow the ceiling, -1: the floor
    int*	lines;
    int		numlines;
    float	importance;
    int		dynamic;
} light_t;
#define MAXSRC 6000
static light_t	srcs[MAXSRC];
static int	numstatic, numsrcs;
static float	texavg[8192][4];	// average color, 4th: known

static sector_t* levelsectors;
static int	jumped;

static void* grow (void* p, int need, int* max, int size)
{
    if (need <= *max)
	return p;
    *max = need*3/2 + 1024;
    p = realloc (p, (size_t)*max*size);
    if (!p)
	I_Error ("HD: out of memory");
    return p;
}

static hdvert_t* HD_Prim (int tex, int count)
{
    verts = grow (verts, nverts+count, &maxverts, sizeof(*verts));
    prims = grow (prims, nprims+1, &maxprims, sizeof(*prims));
    prims[nprims].tex = tex;
    prims[nprims].first = nverts;
    prims[nprims++].count = count;
    nverts += count;
    return verts+nverts-count;
}

static void
setv
( hdvert_t* v, float x, float y, float z, float u, float w,
  float nx, float ny, float nz, float tx, float ty, float tz, float light, float glow, float alpha )
{
    v->pos[0] = x; v->pos[1] = y; v->pos[2] = z*ZS;
    v->uv[0] = u; v->uv[1] = w;
    v->n[0] = nx; v->n[1] = ny; v->n[2] = nz;
    v->t[0] = tx; v->t[1] = ty; v->t[2] = tz;
    v->light = light; v->glow = glow; v->alpha = alpha;
}

static int HD_Clip (pt_t* in, int n, pt_t* out, double x, double y, double dx, double dy)
{
    // Keeps the right hand side, which is the front in DOOM.
    int		i, m = 0;

    for (i=0 ; i<n ; i++)
    {
	pt_t	a = in[i], b = in[(i+1)%n];
	double	da = (a.x-x)*dy - (a.y-y)*dx;
	double	db = (b.x-x)*dy - (b.y-y)*dx;

	if (da >= 0)
	    out[m++] = a;
	if ((da > 0 && db < 0) || (da < 0 && db > 0))
	{
	    double t = da/(da-db);
	    out[m].x = a.x + t*(b.x-a.x);
	    out[m++].y = a.y + t*(b.y-a.y);
	}
	if (m > 250)
	    break;
    }
    return m;
}

static void HD_Split (int num, pt_t* in, int n)
{
    pt_t	a[256], b[256];
    int		i;

    if (num & NF_SUBSECTOR)
    {
	int		s = num == -1 ? 0 : num & ~NF_SUBSECTOR;
	subsector_t*	sub = &subsectors[s];
	double		area = 0, cx = 0, cy = 0;

	memcpy (a, in, n*sizeof(pt_t));
	for (i=0 ; i<sub->numlines && n>=3 ; i++)
	{
	    seg_t* g = &segs[sub->firstline+i];
	    double x = g->v1->x/65536.0, y = g->v1->y/65536.0;
	    double dx = g->v2->x/65536.0-x, dy = g->v2->y/65536.0-y;
	    double l = sqrt (dx*dx+dy*dy);
	    if (l < 0.01)
		continue;
	    dx /= l; dy /= l;
	    // A little slack closes cracks from rounded vertices.
	    n = HD_Clip (a, n, b, x-dy*0.05, y+dx*0.05, dx, dy);
	    memcpy (a, b, n*sizeof(pt_t));
	}
	polys[s].sec = sub->sector;
	polys[s].num = 0;
	if (n < 3)
	    return;
	pts = grow (pts, numpts+n, &maxpts, sizeof(*pts));
	polys[s].first = numpts;
	polys[s].num = n;
	for (i=0 ; i<n ; i++)
	{
	    pt_t p = a[i], q = a[(i+1)%n];
	    double c = p.x*q.y - q.x*p.y;
	    area += c; cx += (p.x+q.x)*c; cy += (p.y+q.y)*c;
	    pts[numpts++] = p;
	}
	if (fabs (area) > 1e-3)
	{
	    polys[s].cx = cx/(3*area);
	    polys[s].cy = cy/(3*area);
	}
	polys[s].area = fabs (area)/2;
	return;
    }
    {
	node_t* nd = &nodes[num];
	double x = nd->x/65536.0, y = nd->y/65536.0, dx = nd->dx/65536.0, dy = nd->dy/65536.0;

	n = n < 250 ? n : 250;
	i = HD_Clip (in, n, a, x, y, dx, dy);
	HD_Split (nd->children[0] == 0xffff ? -1 : nd->children[0], a, i);
	i = HD_Clip (in, n, b, x, y, -dx, -dy);
	HD_Split (nd->children[1] == 0xffff ? -1 : nd->children[1], b, i);
    }
}

// Average color of a texture's bright part, as a light color.
static float* HD_Average (int id)
{
    static float	none[4] = { 1, 1, 1, 1 };
    unsigned*		p;
    int			w, h, i, c;
    double		s[3] = { 0, 0, 0 }, n = 0, m;
    hdmaterial_t	mat;

    if (id >= 8192)
	return none;
    if (!texavg[id][3])
    {
	HD_TexturePixels (id, &p, &w, &h, &mat);
	for (i=0 ; i<w*h ; i++)
	{
	    int r = p[i]>>16&255, g = p[i]>>8&255, b = p[i]&255;
	    double l = (r > g ? r > b ? r : b : g > b ? g : b)/255.0;
	    l = l*l*l;
	    s[0] += r*l; s[1] += g*l; s[2] += b*l; n += l;
	}
	free (p);
	m = s[0] > s[1] ? s[0] : s[1];
	m = m > s[2] ? m : s[2];
	for (c=0 ; c<3 ; c++)
	    texavg[id][c] = m > 0 ? 0.12+0.88*s[c]/m : 1;
	texavg[id][3] = 1;
    }
    return texavg[id];
}

static light_t* HD_AddLight (float x, float y, float z, const float* rgb, float power, float radius)
{
    light_t*	l;

    if (numsrcs >= MAXSRC)
	return NULL;
    l = &srcs[numsrcs++];
    memset (l, 0, sizeof(*l));
    l->x = x; l->y = y; l->z = z;
    l->r = rgb[0]*power; l->g = rgb[1]*power; l->b = rgb[2]*power;
    l->radius = radius;
    l->dynamic = 1;
    return l;
}

static int HD_Close (float x, float y, float d, int from)
{
    int		i;

    for (i=from ; i<numsrcs ; i++)
	if (fabs (srcs[i].x-x) < d && fabs (srcs[i].y-y) < d)
	    return 1;
    return 0;
}

static float emissive (int id)
{
    static float*	cache;
    static int		size;
    int			i, w, h;
    unsigned*		p;
    hdmaterial_t	m;

    if (!cache)
    {
	size = HD_NumTextures ();
	cache = malloc (size*sizeof(float));
	for (i=0 ; i<size ; i++)
	    cache[i] = -1;
    }
    if (cache[id] < 0)
    {
	HD_TexturePixels (id, &p, &w, &h, &m);
	free (p);
	cache[id] = m.emissive;
    }
    return cache[id];
}

void HD_LevelInit (void)
{
    static byte*	used;
    pt_t		box[4];
    int			i, j, k, n;
    light_t*		l;
    int*		ids;

    if (!hd_on)
	return;

    for (i=0 ; i<numstatic ; i++)
	free (srcs[i].lines);
    numstatic = numsrcs = 0;
    free (polys);
    polys = calloc (numsubsectors, sizeof(*polys));
    numpts = 0;
    box[0].x = -33000; box[0].y = -33000; box[1].x = -33000; box[1].y = 33000;
    box[2].x = 33000; box[2].y = 33000; box[3].x = 33000; box[3].y = -33000;
    HD_Split (numnodes ? numnodes-1 : -1, box, 4);

    // Glowing ceilings and floors, and a soft light in every lit room.
    for (i=0 ; i<numsubsectors ; i++)
    {
	poly_t*		p = &polys[i];
	sector_t*	s = p->sec;
	int		c, f;

	if (p->num < 3 || p->area < 200)
	    continue;
	c = s->ceilingpic == skyflatnum ? 0 : emissive (FLATID (s->ceilingpic)) >= 4;
	f = emissive (FLATID (s->floorpic)) >= 0.7;
	if (c && !HD_Close (p->cx, p->cy, 72, 0))
	{
	    l = HD_AddLight (p->cx, p->cy, 0, HD_Average (FLATID (s->ceilingpic)),
			     1.5+p->area/9000, 300+p->area/120);
	    if (l) { l->ceiling = 1; l->sec = s; }
	}
	if (f && p->area > 900 && !HD_Close (p->cx, p->cy, 110, 0))
	{
	    l = HD_AddLight (p->cx, p->cy, 0, HD_Average (FLATID (s->floorpic)),
			     emissive (FLATID (s->floorpic)) > 3 ? 2.2 : 0.9, 260);
	    if (l) l->ceiling = -1;
	}
    }
    // Glowing walls.
    for (i=0 ; i<numlines ; i++)
	for (j=0 ; j<2 ; j++)
	{
	    line_t*	ln = &lines[i];
	    side_t*	sd;
	    float	x1, y1, dx, dy, len, z;
	    int		t[3];

	    if (ln->sidenum[j] == -1)
		continue;
	    sd = &sides[ln->sidenum[j]];
	    t[0] = sd->midtexture; t[1] = sd->toptexture; t[2] = sd->bottomtexture;
	    for (k=0 ; k<3 ; k++)
		if (t[k] && emissive (t[k]) >= (k || ln->sidenum[1] == -1 ? 2 : 4))
		{
		    x1 = U(ln->v1->x); y1 = U(ln->v1->y);
		    dx = U(ln->dx); dy = U(ln->dy);
		    len = sqrt (dx*dx+dy*dy);
		    if (len < 6)
			continue;
		    z = U(sd->sector->floorheight)*0.5+U(sd->sector->ceilingheight)*0.5;
		    if (k == 2) z = U(sd->sector->floorheight)+12;
		    if (k == 1) z = U(sd->sector->ceilingheight)-12;
		    if (j) { x1 += dx; y1 += dy; dx = -dx; dy = -dy; }
		    x1 += dx/2 + dy/len*14;
		    y1 += dy/2 - dx/len*14;
		    if (!HD_Close (x1, y1, 48, 0))
			HD_AddLight (x1, y1, z, HD_Average (t[k]),
				     emissive (t[k]) >= 4 ? 2.0 : 0.7,
				     emissive (t[k]) >= 4 ? 320 : 170);
		}
	}
    for (i=0 ; i<numsubsectors ; i++)
    {
	poly_t*		p = &polys[i];
	sector_t*	s = p->sec;
	static const float warm[3] = { 1, 0.80, 0.58 }, cool[3] = { 0.62, 0.82, 1 };

	if (p->num < 3 || p->area < 2500 || s->ceilingpic == skyflatnum
	    || s->ceilingheight-s->floorheight < 48*FRACUNIT)
	    continue;
	if (HD_Close (p->cx, p->cy, 190, 0))
	    continue;
	l = HD_AddLight (p->cx, p->cy, 0, ((s-sectors)*7+3)%5 < 2 ? cool : warm, 1.7, 420);
	if (l) { l->ceiling = 1; l->sec = s; }
    }

    // Walls near every fixed light, for its shadows.
    numstatic = numsrcs;
    for (i=0 ; i<numstatic ; i++)
    {
	l = &srcs[i];
	l->dynamic = 0;
	l->lines = NULL;
	for (k=0 ; k<2 ; k++)
	{
	    for (j=n=0 ; j<numlines ; j++)
		if (U(lines[j].bbox[BOXLEFT]) < l->x+l->radius
		    && U(lines[j].bbox[BOXRIGHT]) > l->x-l->radius
		    && U(lines[j].bbox[BOXBOTTOM]) < l->y+l->radius
		    && U(lines[j].bbox[BOXTOP]) > l->y-l->radius)
		{
		    if (k) l->lines[n] = j;
		    n++;
		}
	    if (!k) l->lines = malloc ((n+1)*sizeof(int));
	}
	l->numlines = n;
    }

    levelsectors = sectors;
    HD_ActorsReset ();
    hd_pitch = 0;
    jumped = 1;

    // Prepare the materials now, not in the middle of the action.
    used = realloc (used, HD_NumTextures ());
    memset (used, 0, HD_NumTextures ());
    for (i=0 ; i<numsectors ; i++)
    {
	used[FLATID (flattranslation[sectors[i].floorpic])] = 1;
	used[FLATID (flattranslation[sectors[i].ceilingpic])] = 1;
    }
    for (i=0 ; i<numsides ; i++)
    {
	used[sides[i].toptexture] = used[sides[i].bottomtexture] = used[sides[i].midtexture] = 1;
    }
    {
	thinker_t* th;
	for (th=thinkercap.next ; th!=&thinkercap ; th=th->next)
	    if (th->function.acp1 == (actionf_p1)P_MobjThinker)
	    {
		mobj_t* mo = (mobj_t *)th;
		spritedef_t* sd = &sprites[mo->sprite];
		for (i=0 ; i<sd->numframes ; i++)
		    for (j=0 ; j<8 ; j++)
			if (sd->spriteframes[i].lump[j] >= 0
			    && sd->spriteframes[i].lump[j] < numspritelumps)
			    used[SPRID (sd->spriteframes[i].lump[j])] = 1;
	    }
    }
    {
	// Weapons, shots and effects can turn up anywhere.
	static const char always[] = "PISG PISF SHTG SHTF CHGG CHGF MISG MISF PLSG PLSF BFGG BFGF SAWG PUNG SHT2 PUFF BLUD MISL PLSS PLSE BFS1 BFE1 BFE2 BAL1 BAL2 BAL7 BEXP TFOG IFOG CLIP SHOT MGUN";
	for (k=0 ; k<numsprites ; k++)
	    if (strstr (always, sprnames[k]))
		for (i=0 ; i<sprites[k].numframes ; i++)
		    for (j=0 ; j<8 ; j++)
			if (sprites[k].spriteframes[i].lump[j] >= 0
			    && sprites[k].spriteframes[i].lump[j] < numspritelumps)
			    used[SPRID (sprites[k].spriteframes[i].lump[j])] = 1;
	used[BLOBID ()] = 1;
    }
    used[0] = 0;
    ids = malloc (HD_NumTextures ()*sizeof(int));
    for (i=n=0 ; i<HD_NumTextures () ; i++)
	if (used[i])
	    ids[n++] = i;
    Mac_HDReset (ids, n);
    Mac_HDPrecache (ids, n);
    free (ids);
}

static float lightof (sector_t* s)
{
    return s->lightlevel < 0 ? 0 : s->lightlevel > 255 ? 1 : s->lightlevel/255.0f;
}

static void
HD_Wall
( float x1, float y1, float x2, float y2, float top, float bottom,
  int tex, float u, float v, float light )
{
    float	dx = x2-x1, dy = y2-y1, len = sqrtf (dx*dx+dy*dy);
    float	w, h, nx, ny;
    hdvert_t*	p;

    if (top <= bottom || len < 0.01f)
	return;
    tex = texturetranslation[tex];
    w = R_TextureWidth (tex);
    h = U(textureheight[tex]);
    dx /= len; dy /= len;
    nx = dy; ny = -dx;
    p = HD_Prim (tex, 4);
    setv (p+0, x1, y1, top, u/w, v/h, nx,ny,0, dx,dy,0, light, 0, 1);
    setv (p+1, x2, y2, top, (u+len)/w, v/h, nx,ny,0, dx,dy,0, light, 0, 1);
    setv (p+2, x2, y2, bottom, (u+len)/w, (v+top-bottom)/h, nx,ny,0, dx,dy,0, light, 0, 1);
    setv (p+3, x1, y1, bottom, u/w, (v+top-bottom)/h, nx,ny,0, dx,dy,0, light, 0, 1);
}

static void HD_Walls (void)
{
    int		i, j;

    for (i=0 ; i<numlines ; i++)
	for (j=0 ; j<2 ; j++)
	{
	    line_t*	ln = &lines[i];
	    side_t*	sd;
	    sector_t	*f, *b;
	    float	x1, y1, x2, y2, u, r, fc, ff, bc, bf, li, th;

	    if (ln->sidenum[j] == -1)
		continue;
	    sd = &sides[ln->sidenum[j]];
	    f = sd->sector;
	    b = ln->sidenum[!j] == -1 || !(ln->flags & ML_TWOSIDED) ? NULL : sides[ln->sidenum[!j]].sector;
	    x1 = U(ln->v1->x); y1 = U(ln->v1->y);
	    x2 = U(ln->v2->x); y2 = U(ln->v2->y);
	    if (j)
	    {
		float t = x1; x1 = x2; x2 = t;
		t = y1; y1 = y2; y2 = t;
	    }
	    u = U(sd->textureoffset); r = U(sd->rowoffset);
	    fc = U(f->ceilingheight); ff = U(f->floorheight);
	    li = lightof (f);
	    if (!b)
	    {
		if (sd->midtexture)
		{
		    th = U(textureheight[texturetranslation[sd->midtexture]]);
		    HD_Wall (x1,y1,x2,y2, fc, ff, sd->midtexture, u,
			     r + (ln->flags & ML_DONTPEGBOTTOM ? th-(fc-ff) : 0), li);
		}
		continue;
	    }
	    bc = U(b->ceilingheight); bf = U(b->floorheight);
	    if (bc < fc && !(f->ceilingpic == skyflatnum && b->ceilingpic == skyflatnum)
		&& sd->toptexture)
	    {
		th = U(textureheight[texturetranslation[sd->toptexture]]);
		HD_Wall (x1,y1,x2,y2, fc, bc > ff ? bc : ff, sd->toptexture, u,
			 r + (ln->flags & ML_DONTPEGTOP ? 0 : th-(fc-bc)), li);
	    }
	    if (bf > ff && sd->bottomtexture)
		HD_Wall (x1,y1,x2,y2, bf < fc ? bf : fc, ff, sd->bottomtexture, u,
			 r + (ln->flags & ML_DONTPEGBOTTOM ? fc-bf : 0)
			 + (bf > fc ? bf-fc : 0), li);
	    if (sd->midtexture)
	    {
		float top = fc < bc ? fc : bc, bot = ff > bf ? ff : bf, zt, v = 0, zb;
		th = U(textureheight[texturetranslation[sd->midtexture]]);
		zt = (ln->flags & ML_DONTPEGBOTTOM ? bot+th : top) + r;
		zb = zt-th;
		if (zt > top) { v = zt-top; zt = top; }
		if (zb < bot) zb = bot;
		HD_Wall (x1,y1,x2,y2, zt, zb, sd->midtexture, u, v, li);
	    }
	}
}

static void HD_Flats (void)
{
    int		i, j;

    for (i=0 ; i<numsubsectors ; i++)
    {
	poly_t*		p = &polys[i];
	pt_t*		q = pts+p->first;
	sector_t*	s = p->sec;
	hdvert_t*	v;
	float		z, li;

	if (p->num < 3)
	    continue;
	li = lightof (s);
	z = U(s->floorheight);
	v = HD_Prim (FLATID (flattranslation[s->floorpic]), p->num);
	for (j=0 ; j<p->num ; j++)
	    setv (v+j, q[j].x, q[j].y, z, q[j].x/64, -q[j].y/64, 0,0,1, 1,0,0, li, 0, 1);
	z = U(s->ceilingheight);
	v = HD_Prim (FLATID (flattranslation[s->ceilingpic]), p->num);
	for (j=0 ; j<p->num ; j++)
	{
	    pt_t* a = &q[p->num-1-j];
	    setv (v+j, a->x, a->y, z, a->x/64, -a->y/64, 0,0,-1, 1,0,0, li, 0, 1);
	}
    }
}

// Light given off by things, by sprite name.
static const struct { char name[5]; float r, g, b, power, radius, height; } glow[] =
{
    { "TLMP", .75,.88,1, 2.6,380,60 }, { "TLP2", .75,.88,1, 2.2,320,40 },
    { "COLU", 1,.85,.5, 2.4,340,40 }, { "CAND", 1,.6,.25, .9,150,14 },
    { "CBRA", 1,.62,.28, 2.2,300,50 }, { "TRED", 1,.25,.08, 3,360,75 },
    { "SMRT", 1,.25,.08, 2.2,280,50 }, { "TBLU", .2,.4,1, 3,360,75 },
    { "SMBT", .2,.4,1, 2.2,280,50 }, { "TGRN", .25,1,.3, 2.6,360,75 },
    { "SMGT", .25,1,.3, 2,280,50 }, { "FCAN", 1,.5,.15, 3,340,45 },
    { "CEYE", .3,1,.3, 1.6,220,40 }, { "FSKU", 1,.45,.1, 2.2,280,40 },
    { "BAL1", 1,.42,.1, 3.4,300,6 }, { "BAL2", 1,.25,.2, 3.4,300,6 },
    { "BAL7", .3,1,.2, 3.4,300,6 }, { "MISL", 1,.6,.25, 4,380,4 },
    { "PLSS", .25,.5,1, 3,280,4 }, { "PLSE", .25,.5,1, 3,280,4 },
    { "BFS1", .3,1,.3, 5,480,8 }, { "BFE1", .3,1,.3, 7,600,8 },
    { "BFE2", .3,1,.3, 3,300,8 }, { "APLS", .5,1,.2, 2.6,240,4 },
    { "APBX", .5,1,.2, 2.6,240,4 }, { "FATB", 1,.5,.2, 3.4,300,4 },
    { "FBXP", 1,.55,.2, 4.5,420,4 }, { "MANF", 1,.5,.15, 3.4,300,6 },
    { "BEXP", 1,.55,.2, 9,620,30 }, { "TFOG", .35,1,.4, 4,360,30 },
    { "IFOG", .35,1,.4, 2.5,240,20 }, { "PUFF", 1,.7,.35, 1.1,110,0 },
    { "SKUL", 1,.45,.12, 2,240,25 }, { "FIRE", 1,.45,.1, 4.5,360,30 },
    { "SOUL", .3,.5,1, 1.8,220,20 }, { "MEGA", .7,.6,1, 1.8,220,20 },
    { "PINV", .3,1,.3, 1.8,220,20 }, { "PINS", 1,.3,.3, 1.2,170,20 },
    { "ARM1", .3,1,.3, .7,110,10 }, { "ARM2", .4,.5,1, .8,120,10 },
    { "BON1", .3,.45,1, .35,70,8 }, { "BON2", .3,1,.3, .3,60,8 },
    { "BKEY", .2,.4,1, .9,120,10 }, { "RKEY", 1,.2,.15, .9,120,10 },
    { "YKEY", 1,.85,.2, .9,120,10 }, { "BSKU", .2,.4,1, .9,120,10 },
    { "RSKU", 1,.2,.15, .9,120,10 }, { "YSKU", 1,.85,.2, .9,120,10 },
    { "BAR1", .35,1,.25, .5,90,30 },
};

extern char* sprnames[];

static void
HD_Quad
( int tex, float cx, float cy, float zt, float zb, float left, float right,
  float rx, float ry, boolean flip, float li, float gl, float al )
{
    hdvert_t*	p = HD_Prim (tex, 4);
    float	u0 = flip ? 1 : 0, u1 = 1-u0;
    float	nx = -ry, ny = rx;		// toward the viewer
    float	s = flip ? -1 : 1;

    setv (p+0, cx+rx*left, cy+ry*left, zt, u0, 0, nx,ny,0, rx*s,ry*s,0, li, gl, al);
    setv (p+1, cx+rx*right, cy+ry*right, zt, u1, 0, nx,ny,0, rx*s,ry*s,0, li, gl, al);
    setv (p+2, cx+rx*right, cy+ry*right, zb, u1, 1, nx,ny,0, rx*s,ry*s,0, li, gl, al);
    setv (p+3, cx+rx*left, cy+ry*left, zb, u0, 1, nx,ny,0, rx*s,ry*s,0, li, gl, al);
}

static float flicker (int seed, float t)
{
    return 0.86f + 0.09f*sinf (t*11+seed) + 0.05f*sinf (t*23+seed*3);
}

static void HD_Things (float rx, float ry, float t, const float* cam, const float* fwd, const float* right)
{
    thinker_t*	th;
    int		i;

    for (th=thinkercap.next ; th!=&thinkercap ; th=th->next)
    {
	mobj_t*		mo = (mobj_t *)th;
	spriteframe_t*	fr;
	float		x, y, z, w, h, zt, zb, left, fl, gl;
	int		rot = 0, lump, solid;
	char*		name;
	hdvert_t*	v;

	if (th->function.acp1 != (actionf_p1)P_MobjThinker
	    || mo == viewplayer->mo || (mo->flags & MF_NOSECTOR))
	    continue;
	if (mo->sprite >= numsprites || (mo->frame&FF_FRAMEMASK) >= sprites[mo->sprite].numframes)
	    continue;
	x = U(R_Lerp (mo->oldx, mo->x));
	y = U(R_Lerp (mo->oldy, mo->y));
	z = U(R_Lerp (mo->oldz, mo->z));
	fr = &sprites[mo->sprite].spriteframes[mo->frame&FF_FRAMEMASK];
	if (fr->rotate)
	{
	    angle_t a = (angle_t)(long long)(atan2 (y-vy, x-vx)*(2147483648.0/M_PI));
	    rot = (a-R_LerpAngle (mo->oldangle, mo->angle)+(unsigned)(ANG45/2)*9)>>29;
	}
	lump = fr->lump[rot];
	w = U(spritewidth[lump]);
	left = -U(spriteoffset[lump]);
	zt = z+U(spritetopoffset[lump]);
	h = SHORT(((patch_t *)W_CacheLumpNum (firstspritelump+lump, PU_CACHE))->height);
	zb = zt-h;
	fl = U(mo->subsector->sector->floorheight);
	if (zb < fl && fl-zb < 14 && z-fl < 2)
	{
	    zt += fl-zb;
	    zb = fl;
	}
	gl = mo->frame & FF_FULLBRIGHT ? 1 : 0;
	solid = mo->type == MT_BLOOD || mo->type == MT_PUFF ? 2	// drops and sparks instead
	    : HD_Effect (mo, x, y, z*ZS, lightof (mo->subsector->sector));
	if (!solid && (mo->type == MT_SKULL || mo->type == MT_HEAD || mo->type == MT_PAIN))
	    solid = HD_Floater (mo, t, lightof (mo->subsector->sector), cam, fwd);
	if (!solid && !(mo->flags & (MF_SPECIAL|MF_COUNTKILL|MF_MISSILE)))
	    solid = HD_Static (mo->sprite, mo, 0, lightof (mo->subsector->sector), cam, fwd);
	if (!solid)
	    solid = HD_Actor (mo, t, lightof (mo->subsector->sector), cam, fwd, right);
	if (!solid)
		HD_Quad (SPRID (lump), x, y, zt, zb, left, left+w, rx, ry, fr->flip[rot],
		     lightof (mo->subsector->sector), gl, mo->flags & MF_SHADOW ? 0.3f : 1);

	// Soft contact shadow.
	if (!gl && solid != 2 && z-fl < 80 && !(mo->flags & MF_MISSILE))
	{
	    float r = solid ? (mo->flags & MF_SPECIAL ? 14 : U(mo->radius)*1.5f) : (w < 90 ? w : 90)*0.55f, a = 0.75f*(1-(z-fl)/80);
	    v = HD_Prim (BLOBID (), 4);
	    setv (v+0, x-r, y-r, fl+0.3f, -1,-1, 0,0,1, 1,0,0, 0,0,a);
	    setv (v+1, x-r, y+r, fl+0.3f, -1,1, 0,0,1, 1,0,0, 0,0,a);
	    setv (v+2, x+r, y+r, fl+0.3f, 1,1, 0,0,1, 1,0,0, 0,0,a);
	    setv (v+3, x+r, y-r, fl+0.3f, 1,-1, 0,0,1, 1,0,0, 0,0,a);
	}

	name = sprnames[mo->sprite];
	for (i=0 ; i<sizeof(glow)/sizeof(glow[0]) ; i++)
	    if (!strncasecmp (name, glow[i].name, 4))
		break;
	if (i < sizeof(glow)/sizeof(glow[0]))
	{
	    // Smoke at the end of an effect gives no light.
	    float p = glow[i].power;
	    if (!strncmp (name, "BAL", 3) || !strncmp (name, "PUFF", 4))
		p *= gl;
	    if (!strncmp (name, "BEXP", 4) && !gl)
		p = 0;
	    p *= flicker ((int)(size_t)mo>>5&1023, t);
	    if (p > 0.05f)
		HD_AddLight (x, y, z+glow[i].height, &glow[i].r, p, glow[i].radius);
	}
	else if (gl && (mo->flags & MF_COUNTKILL))
	{
	    static const float fire[3] = { 1, .7, .35 };
	    HD_AddLight (x-ry*14, y+rx*14, z+36, fire, 3.5, 320);
	}
    }
}

static void
HD_Weapon (float* right, float* up, float* fwd, float tanx, float tany, float li, hdscene_t* sc)
{
    extern fixed_t	oldpsprites[NUMPSPRITES][2];
    int			i, solid;
    float		cam[3];
    const float		d = 9;

    cam[0] = vx; cam[1] = vy; cam[2] = sc->z;
    solid = HD_ViewWeapon (viewplayer, cam, fwd, right, up, li);
    for (i=0 ; i<NUMPSPRITES ; i++)
    {
	pspdef_t*	ps = &viewplayer->psprites[i];
	spriteframe_t*	fr;
	int		lump, k;
	float		x0, y0, w, h, gl;
	hdvert_t*	v;

	if (!ps->state)
	    continue;
	if (!solid)
	{
	fr = &sprites[ps->state->sprite].spriteframes[ps->state->frame&FF_FRAMEMASK];
	lump = fr->lump[0];
	w = U(spritewidth[lump]);
	h = SHORT(((patch_t *)W_CacheLumpNum (firstspritelump+lump, PU_CACHE))->height);
	x0 = U(R_Lerp (oldpsprites[i][0], ps->sx)-spriteoffset[lump]) - 160;
	y0 = U(R_Lerp (oldpsprites[i][1], ps->sy)-spritetopoffset[lump]) - 100;
	gl = ps->state->frame & FF_FULLBRIGHT ? 1 : 0;
	v = HD_Prim (SPRID (lump), 4);
	for (k=0 ; k<4 ; k++)
	{
	    float sx = (x0 + (k == 1 || k == 2 ? w : 0))/100*0.8333f*tany;
	    float sy = -(y0 + (k >= 2 ? h : 0))/100*tany;
	    // A little closer at the bottom, so the light plays over it.
	    float p[3];
	    int c;
	    for (c=0 ; c<3 ; c++)
		p[c] = (fwd[c] + right[c]*sx*1.0f + up[c]*sy)*(d+i*-0.05f);
	    setv (v+k, vx+p[0], vy+p[1], 0, k == 1 || k == 2, k >= 2,
		  -fwd[0], -fwd[1], -fwd[2], right[0], right[1], right[2], li, gl,
		  viewplayer->powers[pw_invisibility] > 4*32
		  || viewplayer->powers[pw_invisibility] & 8 ? 0.35f : 1);
	    v[k].pos[2] = sc->z+p[2];
	}
	}
	if (i == ps_flash)
	{
	    static const float hot[3] = { 1, .72, .4 }, blue[3] = { .35, .55, 1 }, green[3] = { .3, 1, .35 };
	    int wp = viewplayer->readyweapon;
	    HD_AddLight (vx+fwd[0]*26+right[0]*3, vy+fwd[1]*26+right[1]*3, vz-4,
			 wp == wp_plasma ? blue : wp == wp_bfg ? green : hot,
			 wp == wp_shotgun || wp == wp_supershotgun ? 7 : 5, 560);
	}
    }
}

// --------------------------------------------------------------------- lights

static float shadowmap[HD_MAXLIGHTS][HD_SHADOWBINS];
static hdlight_t outlights[HD_MAXLIGHTS];

// Direction on a diamond instead of a circle: no trigonometry in the shader.
static float diamond (float x, float y)
{
    float p = x/(fabsf (x)+fabsf (y)+1e-6f);
    return y >= 0 ? (1-p)/4 : (3+p)/4;
}

static void HD_ShadowLine (light_t* l, float* row, line_t* ln)
{
    float	x1, y1, x2, y2, u1, u2, c, len;
    int		i, a, n;

    if (ln->sidenum[1] != -1 && (ln->flags & ML_TWOSIDED))
    {
	sector_t *f = ln->frontsector, *b = ln->backsector;
	fixed_t top = f->ceilingheight < b->ceilingheight ? f->ceilingheight : b->ceilingheight;
	fixed_t bot = f->floorheight > b->floorheight ? f->floorheight : b->floorheight;
	if (top-bot > 2*FRACUNIT)
	    return;
    }
    x1 = U(ln->v1->x)-l->x; y1 = U(ln->v1->y)-l->y;
    x2 = U(ln->v2->x)-l->x; y2 = U(ln->v2->y)-l->y;
    c = x1*y2-x2*y1;
    len = sqrtf ((x2-x1)*(x2-x1)+(y2-y1)*(y2-y1));
    if (fabsf (c) < 0.5f*len)
	return;
    u1 = diamond (x1, y1)*HD_SHADOWBINS;
    u2 = diamond (x2, y2)*HD_SHADOWBINS;
    if (c < 0) { float t = u1; u1 = u2; u2 = t; }
    if (u2 < u1)
	u2 += HD_SHADOWBINS;
    a = (int)ceilf (u1-0.5f);
    n = (int)floorf (u2-0.5f)-a+1;
    for (i=0 ; i<n ; i++)
    {
	int	bin = (a+i) & (HD_SHADOWBINS-1);
	float	u = (bin+0.5f)/HD_SHADOWBINS, dx, dy, q, m, t;

	if (u < 0.5f) { dx = 1-4*u; dy = 1-fabsf (dx); }
	else { dx = 4*u-3; dy = -(1-fabsf (dx)); }
	m = 1/sqrtf (dx*dx+dy*dy);
	dx *= m; dy *= m;
	q = dx*(y2-y1)-dy*(x2-x1);
	if (fabsf (q) < 1e-5f)
	    continue;
	t = c/q;
	if (t > 0 && t < row[bin])
	    row[bin] = t;
    }
}

static int bylight (const void* a, const void* b)
{
    float x = (*(light_t **)a)->importance, y = (*(light_t **)b)->importance;
    return x < y ? 1 : x > y ? -1 : 0;
}

static light_t*	chosen[MAXSRC];

static void HD_ShadowRow (int i)
{
    light_t*	l = chosen[i];
    int		j;

    for (j=0 ; j<HD_SHADOWBINS ; j++)
	shadowmap[i][j] = 1e6;
    if (l->lines)
	for (j=0 ; j<l->numlines ; j++)
	    HD_ShadowLine (l, shadowmap[i], &lines[l->lines[j]]);
    else
	for (j=0 ; j<numlines ; j++)
	    if (U(lines[j].bbox[BOXLEFT]) < l->x+l->radius
		&& U(lines[j].bbox[BOXRIGHT]) > l->x-l->radius
		&& U(lines[j].bbox[BOXBOTTOM]) < l->y+l->radius
		&& U(lines[j].bbox[BOXTOP]) > l->y-l->radius)
		HD_ShadowLine (l, shadowmap[i], &lines[j]);
}

extern void Mac_Parallel (int count, void (*work) (int index));

static int HD_ChooseLights (float* fwd, float camz)
{
    int		i, n = 0, num;
    float	cut;

    for (i=0 ; i<numsrcs ; i++)
    {
	light_t* l = &srcs[i];
	float dx, dy, d, level = 1;

	dx = l->x-vx; dy = l->y-vy;
	d = sqrtf (dx*dx+dy*dy);
	if (d > 3200 || (d > l->radius && dx*fwd[0]+dy*fwd[1] < -l->radius))
	    continue;
	if (l->sec)
	{
	    level = lightof (l->sec);
	    level = level*level*1.5f;
	    if (level < 0.12f)
		continue;
	}
	l->importance = (l->r+l->g+l->b)*level*l->radius/(d+60);
	if (l->dynamic)
	    l->importance *= 2;
	chosen[n++] = l;
    }
    qsort (chosen, n, sizeof(chosen[0]), bylight);
    num = n < HD_MAXLIGHTS ? n : HD_MAXLIGHTS;
    cut = n > HD_MAXLIGHTS ? chosen[HD_MAXLIGHTS]->importance : 0;
    for (i=0 ; i<num ; i++)
    {
	light_t* l = chosen[i];
	float k = cut > 0 ? (l->importance-cut)/(cut*0.4f) : 1, z = l->z;

	if (k > 1) k = 1;
	if (l->sec)
	{
	    float lv = lightof (l->sec);
	    k *= lv*lv*1.5f;
	}
	if (l->ceiling)
	{
	    sector_t* s = R_PointInSubsector ((fixed_t)(l->x*65536), (fixed_t)(l->y*65536))->sector;
	    z = l->ceiling > 0 ? U(s->ceilingheight)-14 : U(s->floorheight)+16;
	}
	outlights[i].pos.x = l->x; outlights[i].pos.y = l->y;
	outlights[i].pos.z = z*ZS; outlights[i].pos.w = l->radius;
	outlights[i].color.x = l->r*k; outlights[i].color.y = l->g*k;
	outlights[i].color.z = l->b*k; outlights[i].color.w = 1;
    }
    Mac_Parallel (num, HD_ShadowRow);
    return num;
}

// ------------------------------------------------------------------ particles

typedef struct { float x, y, z, vx, vy, vz, life, max, size, r, g, b; int kind; float floor; } part_t;
#define MAXPARTS 3000
static part_t	parts[MAXPARTS];
static int	nparts;
static hdpvert_t pverts[MAXPARTS*6+36+2600*6];
static float rnd (void) { return (rand () & 32767)/32767.0f; }

// kind 0: bullet sparks, 1: blood, 2: explosion
void HD_Sparks (int x, int y, int z, int kind)
{
    int		i, n = kind == 0 ? 14 : kind == 1 ? 16 : 90;

    if (!hd_on)
	return;
    if (kind == 2)
	HD_Explosion (U(x), U(y), U(z)*ZS+8, 38);
    if (kind == 3)			// a small one
    {
	HD_Explosion (U(x), U(y), U(z)*ZS+4, 17);
	kind = 0;
    }
    for (i=0 ; i<n && nparts<MAXPARTS ; i++)
    {
	part_t* p = &parts[nparts++];
	float a = rnd ()*6.2832f, s = kind == 2 ? 60+rnd ()*340 : 30+rnd ()*130;
	p->x = U(x); p->y = U(y); p->z = U(z)*ZS;
	p->vx = cosf (a)*s; p->vy = sinf (a)*s;
	p->vz = (rnd ()*1.4f-0.25f)*s;
	p->max = p->life = kind == 2 ? 0.5f+rnd ()*1.1f : 0.25f+rnd ()*0.5f;
	p->size = kind == 1 ? 0.3f+rnd ()*0.45f : 0.35f+rnd ()*0.5f;
	p->kind = kind;
	if (kind == 1) { p->r = 0.10f; p->g = 0.004f; p->b = 0.003f; }
	else { p->r = 14; p->g = 6; p->b = 1.6f; }
	p->floor = U(R_PointInSubsector (x, y)->sector->floorheight)*ZS;
    }
}

static int HD_Particles (hdpvert_t* pverts, float dt, float* cam, float* right, float* up)
{
    static const signed char cs[6][2] = { {-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1} };
    int		i, k, n = 0;
    float	fp[3], rgb[3], size;

    // Flame at the muzzle: a round heart and a few tongues.
    if (HD_ViewFlash (fp, rgb, &size))
	for (i=0 ; i<6 ; i++)
	{
	    float a = i*1.2566f+rnd ()*0.8f, w = i ? 0.30f : 0.65f, h = i ? 0.6f+rnd ()*0.5f : 0.65f, x, y;
	    for (k=0 ; k<6 ; k++)
	    {
		hdpvert_t* v = &pverts[n++];
		int c;
		x = cs[k][0]*w; y = cs[k][1]*h+(i ? h*0.7f : 0);
		for (c=0 ; c<3 ; c++)
		{
		    v->pos[c] = fp[c]-(cam[c]-fp[c])*0.06f+((right[c]*cosf (a)+up[c]*sinf (a))*x+(up[c]*cosf (a)-right[c]*sinf (a))*y)*size;
		    v->color[c] = rgb[c]*(i ? 3.5f : 7);
		}
		v->color[3] = 0;
		v->uv[0] = cs[k][0]; v->uv[1] = cs[k][1]; v->seed = 0;
	    }
	}
    for (i=0 ; i<nparts ; i++)
    {
	part_t* p = &parts[i];
	float len, f, d[3], q[3], s;

	p->life -= dt;
	if (p->life <= 0)
	{
	    *p = parts[--nparts];
	    i--;
	    continue;
	}
	p->vz -= 420*dt;
	p->x += p->vx*dt; p->y += p->vy*dt; p->z += p->vz*dt;
	if (p->z < p->floor)
	{
	    p->z = p->floor+0.2f;
	    p->vz *= -0.35f; p->vx *= 0.5f; p->vy *= 0.5f;
	}
	len = sqrtf (p->vx*p->vx+p->vy*p->vy+p->vz*p->vz)+1e-3f;
	d[0] = p->vx/len; d[1] = p->vy/len; d[2] = p->vz/len;
	q[0] = p->x-cam[0]; q[1] = p->y-cam[1]; q[2] = p->z-cam[2];
	{
	    float c0 = d[1]*q[2]-d[2]*q[1], c1 = d[2]*q[0]-d[0]*q[2], c2 = d[0]*q[1]-d[1]*q[0];
	    float m = sqrtf (c0*c0+c1*c1+c2*c2)+1e-3f;
	    q[0] = c0/m; q[1] = c1/m; q[2] = c2/m;
	}
	f = p->life/p->max;
	s = p->size + (p->kind == 1 ? 0.25f : len*0.012f);
	for (k=0 ; k<6 ; k++)
	{
	    hdpvert_t* v = &pverts[n++];
	    int c;
	    for (c=0 ; c<3 ; c++)
		v->pos[c] = (c == 0 ? p->x : c == 1 ? p->y : p->z)
		    + d[c]*cs[k][0]*s + q[c]*cs[k][1]*p->size;
	    v->color[0] = p->r*(p->kind == 1 ? 1 : f*f);
	    v->color[1] = p->g*(p->kind == 1 ? 1 : f*f*f);
	    v->color[2] = p->b*(p->kind == 1 ? 1 : f*f*f);
	    v->color[3] = p->kind == 1 ? f : 0;
	    v->uv[0] = cs[k][0]; v->uv[1] = cs[k][1]; v->seed = 0;
	}
    }
    return n;
}

// ---------------------------------------------------------------------- frame

static char	message[96];
static double	messagetime;

void HD_Message (const char* s)
{
    strncpy (message, s, sizeof(message)-1);
    messagetime = I_GetTime ()+TICRATE*4;
}

void HD_Look (int dy)
{
    extern int mouseSensitivity;

    hd_pitch -= dy*0.0011f*(mouseSensitivity+3)*0.4f;
    if (hd_pitch > 1.0f) hd_pitch = 1.0f;
    if (hd_pitch < -1.0f) hd_pitch = -1.0f;
}

int HD_Slope (void* mo)
{
    if (!hd_on || netgame || demoplayback || demorecording || mo != players[consoleplayer].mo)
	return 0;
    return (int)(tanf (hd_pitch)/ZS*65536);
}

static void HD_Batches (hdscene_t* sc)
{
    static int	size;
    int		nt = HD_NumTextures (), i, k, n;

    if (nt != size)
    {
	texstart = realloc (texstart, (nt+1)*sizeof(int));
	batches = realloc (batches, nt*sizeof(*batches));
	size = nt;
    }
    memset (texstart, 0, (nt+1)*sizeof(int));
    for (i=0 ; i<nprims ; i++)
	texstart[prims[i].tex+1] += (prims[i].count-2)*3;
    for (i=n=0 ; i<nt ; i++)
    {
	if (texstart[i+1])
	{
	    batches[n].tex = i;
	    batches[n].first = texstart[i];
	    batches[n++].count = texstart[i+1];
	}
	texstart[i+1] += texstart[i];
    }
    nindex = texstart[nt];
    indices = grow (indices, nindex, &maxindex, sizeof(*indices));
    for (i=0 ; i<nprims ; i++)
    {
	unsigned* o = indices+texstart[prims[i].tex];
	for (k=2 ; k<prims[i].count ; k++)
	{
	    *o++ = prims[i].first;
	    *o++ = prims[i].first+k-1;
	    *o++ = prims[i].first+k;
	}
	texstart[prims[i].tex] = o-indices;
    }
    sc->verts = verts; sc->nverts = nverts;
    sc->index = indices; sc->nindex = nindex;
    sc->batches = batches; sc->nbatches = n;
}

// Called with the view already set up and the moving sectors in place.
void HD_Render (void)
{
    static double	lasttime;
    static float	lx, ly;
    hdscene_t		sc;
    double		t = (gametic+(r_frac < 1 ? r_frac : 1))/(double)TICRATE;
    float		dt = t-lasttime, yaw, cp, sp, fwd[3], right[3], up[3], cam[3];
    float		tany = 0.75f*(1/1.0f), tanx = tany*scrw/scrh, li;
    float*		sky;
    int			i, a;
    player_t*		pl = viewplayer;

    if (levelsectors != sectors || !polys)
	return;
    if (dt < 0 || dt > 0.2) dt = 0.03f;
    lasttime = t;

    memset (&sc, 0, sizeof(sc));
    nverts = nprims = 0;
    numsrcs = numstatic;

    yaw = viewangle*(M_PI/2147483648.0);
    cp = cosf (hd_pitch); sp = sinf (hd_pitch);
    fwd[0] = cosf (yaw)*cp; fwd[1] = sinf (yaw)*cp; fwd[2] = sp;
    right[0] = sinf (yaw); right[1] = -cosf (yaw); right[2] = 0;
    up[0] = -cosf (yaw)*sp; up[1] = -sinf (yaw)*sp; up[2] = cp;
    cam[0] = sc.x = vx; cam[1] = sc.y = vy; cam[2] = sc.z = vz*ZS;
    sc.yaw = yaw; sc.pitch = hd_pitch;
    li = lightof (pl->mo->subsector->sector);

    HD_Walls ();
    HD_Flats ();
    HD_ActorsBegin (dt);
    HD_FxBegin (cam, right, up, dt, t);
    HD_Things (right[0], right[1], t, cam, fwd, right);
    sc.actors = HD_ActorList (&sc.nactors);
    HD_Weapon (right, up, fwd, tanx, tany, li, &sc);
    HD_ActorList (&sc.nactors);
    HD_Batches (&sc);

    sc.nlights = HD_ChooseLights (fwd, cam[2]);
    sc.lights = outlights;
    sc.shadows = shadowmap[0];
    sc.nparts = HD_FxQuads (pverts, 2600*6);
    sc.nparts += HD_Particles (pverts+sc.nparts, dt, cam, right, up);
    sc.parts = pverts;

    sky = HD_Average (skytexture);
    for (i=0 ; i<3 ; i++)
	sc.skycolor[i] = sky[i];
    for (i=0 ; i<numsectors ; i++)
	if (sectors[i].ceilingpic == skyflatnum)
	    break;
    sc.outdoors = i < numsectors;
    sc.cut = jumped || fabsf (lx-(float)vx)+fabsf (ly-(float)vy) > 130;
    lx = vx; ly = vy;
    jumped = 0;
    sc.invul = pl->fixedcolormap == 32;
    sc.amp = pl->fixedcolormap == 1;

    sc.hud.visible = !demoplayback;
    sc.hud.health = pl->health > 0 ? pl->health : 0;
    sc.hud.armor = pl->armorpoints;
    sc.hud.weapon = pl->readyweapon;
    a = weaponinfo[pl->readyweapon].ammo;
    sc.hud.ammo = a == am_noammo ? -1 : pl->ammo[a];
    sc.hud.ammomax = a == am_noammo ? 0 : pl->maxammo[a];
    for (i=0 ; i<NUMCARDS ; i++)
	if (pl->cards[i])
	    sc.hud.keys |= 1<<(i%3);
    for (i=0 ; i<NUMWEAPONS ; i++)
	if (pl->weaponowned[i])
	    sc.hud.owned |= 1<<i;
    if (I_GetTime () < messagetime)
	strcpy (sc.hud.message, message);

    sc.hud.mate = Comp_Hud (sc.hud.subtitle, sizeof(sc.hud.subtitle), &sc.hud.matehealth, &sc.hud.mic, &sc.hud.level);
    Mac_HDScene (&sc);
}
