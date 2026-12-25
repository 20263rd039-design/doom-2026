// Finds walkable routes for the companion: a flood over a fine grid, checked
// with the game's own collision, spread over several tics.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "p_local.h"
#include "r_state.h"
#include "voz.h"

#define STEP	16
extern line_t*	spechit[];
extern int	numspechit;
void P_TouchSpecialThing (mobj_t* special, mobj_t* toucher);
int		comp_nav;	// PIT_CheckThing lets living things be walked through

typedef struct { int cost, from, tele; short floor; unsigned char seen, kind; } cell_t;	// kind 1 free, 2 blocked, 3 door or lift
static cell_t*	cells;
static int	w, h, max;
static int	(*heap)[2], nheap, maxheap;
static int	goalkind, running, found, bestkey, bestswitch, spent;
static line_t*	pressline;
static mobj_t*	keything;
static byte*	used;		// switches already tried on this level
static int	usedsize;
static mobj_t*	who;
static fixed_t	(*route)[2];
static int	nroute, maxroute;

static int hasKey (int special)
{
    boolean* c = players[consoleplayer].cards;
    switch (special)
    {
      case 1: case 31: case 117: case 118: return 1;
      case 26: case 32: case 99: case 133: return c[it_bluecard] || c[it_blueskull];
      case 27: case 34: case 136: case 137: return c[it_yellowcard] || c[it_yellowskull];
      case 28: case 33: case 134: case 135: return c[it_redcard] || c[it_redskull];
    }
    return 0;
}

static int isLift (sector_t* s)
{
    int		i;

    if (!s->tag)
	return 0;
    for (i=0 ; i<numlines ; i++)
	if (lines[i].tag == s->tag)
	    switch (lines[i].special)
	    {
	      case 10: case 21: case 62: case 88: case 120: case 121: case 122: case 123: case 53: case 87: return 1;
	    }
    return 0;
}

// Switches (1) and trip lines (2) that open, lower or raise something.
static int isTrigger (int s)
{
    static const unsigned char sw[] = { 7,9,14,15,18,20,23,29,41,49,55,71,101,102,103,111,112,113,122,127,131,140,133,135,137,
	42,43,45,60,61,62,63,64,65,66,67,68,69,70,114,115,116,123,132,99,134,136,
	2,4,5,8,10,16,19,22,30,36,37,38,40,44,53,56,58,59,100,108,109,110,119,121,130, 72,75,76,82,83,84,86,87,88,90,91,92,93,94,95,96,98,105,106,107,120,128,129 };
    int i;
    for (i=0 ; i<sizeof(sw) ; i++) if (sw[i] == s) return i < 47 ? 1 : 2;
    return 0;
}

static int isNewKey (mobj_t* m)
{
    boolean* c = players[consoleplayer].cards;
    switch (m->type)
    {
      case MT_MISC4: return !c[it_bluecard];
      case MT_MISC5: return !c[it_redcard];
      case MT_MISC6: return !c[it_yellowcard];
      case MT_MISC7: return !c[it_yellowskull];
      case MT_MISC8: return !c[it_redskull];
      case MT_MISC9: return !c[it_blueskull];
      default: return 0;
    }
}

int Nav_Lift (void* s) { return isLift (s); }

static void push (int c, int cost)
{
    int		i, p;

    if (nheap == maxheap) { maxheap = maxheap*2+4096; heap = realloc (heap, maxheap*sizeof(*heap)); }
    for (i=nheap++ ; i>0 && heap[p=(i-1)/2][0] > cost ; i=p) { heap[i][0] = heap[p][0]; heap[i][1] = heap[p][1]; }
    heap[i][0] = cost; heap[i][1] = c;
}

static int pop (int* cost)
{
    int		c = heap[0][1], i = 0, k, lc, li;

    *cost = heap[0][0];
    lc = heap[--nheap][0]; li = heap[nheap][1];
    while ((k = 2*i+1) < nheap)
    {
	if (k+1 < nheap && heap[k+1][0] < heap[k][0]) k++;
	if (heap[k][0] >= lc) break;
	heap[i][0] = heap[k][0]; heap[i][1] = heap[k][1];
	i = k;
    }
    heap[i][0] = lc; heap[i][1] = li;
    return c;
}

static fixed_t cx (int c) { return bmaporgx+(c%w*STEP+STEP/2)*FRACUNIT; }
static fixed_t cy (int c) { return bmaporgy+(c/w*STEP+STEP/2)*FRACUNIT; }

static void look (int c)
{
    cell_t*	q = &cells[c];
    boolean	ok;
    int		i;

    comp_nav = 1;
    ok = P_CheckPosition (who, cx (c), cy (c));
    comp_nav = 0;
    q->floor = tmfloorz>>FRACBITS;
    q->kind = 2;
    if (!ok)
	return;
    for (i=0 ; i<numspechit ; i++)
	if ((spechit[i]->special == 97 || spechit[i]->special == 39) && !P_PointOnLineSide (cx (c), cy (c), spechit[i]))
	{
	    thinker_t* th;
	    for (th=thinkercap.next ; th!=&thinkercap ; th=th->next)
		if (th->function.acp1 == (actionf_p1)P_MobjThinker && ((mobj_t *)th)->type == MT_TELEPORTMAN
		    && ((mobj_t *)th)->subsector->sector->tag == spechit[i]->tag)
		{
		    mobj_t* m = (mobj_t *)th;
		    int d = ((m->y-bmaporgy)>>FRACBITS)/STEP*w+((m->x-bmaporgx)>>FRACBITS)/STEP;
		    if (d > 0 && d < w*h) { q->tele = d+1; cells[d].floor = m->subsector->sector->floorheight>>FRACBITS; }
		    break;
		}
	}
    if (tmceilingz-tmfloorz >= 56*FRACUNIT)
	q->kind = 1;
    else
	for (i=0 ; i<numspechit ; i++)
	    if (hasKey (spechit[i]->special)) q->kind = 3;
    if (q->kind == 1 && isLift (R_PointInSubsector (cx (c), cy (c))->sector))
	q->kind = 3;
}

void Nav_Stop (void) { running = found = nroute = 0; }

// goal: 1 the exit, 2 the nearest enemy. Falls back on a key within reach.
void Nav_Start (void* mo, int goal)
{
    int		n, c;

    who = mo;
    w = bmapwidth*(128/STEP); h = bmapheight*(128/STEP);
    n = w*h;
    if (n > max) { max = n; cells = realloc (cells, n*sizeof(*cells)); }
    memset (cells, 0, n*sizeof(*cells));
    nheap = nroute = found = spent = 0;
    goalkind = goal; bestkey = bestswitch = -1;
    pressline = NULL; keything = NULL;
    running = 1;
    c = ((who->y-bmaporgy)>>FRACBITS)/STEP*w+((who->x-bmaporgx)>>FRACBITS)/STEP;
    if (c < 0 || c >= n) { running = 0; return; }
    // She stands between marks: start from every free one around her.
    {
	int i, j, k, any = 0;
	for (j=-1 ; j<=1 ; j++)
	    for (i=-1 ; i<=1 ; i++)
	    {
		k = c+j*w+i;
		if (k < 0 || k >= n) continue;
		look (k);
		if (cells[k].kind == 2 || abs (cells[k].floor-(who->floorz>>FRACBITS)) > 24) continue;
		cells[k].seen = 1; cells[k].from = -1; cells[k].cost = 1+5*(abs (i)+abs (j));
		push (k, cells[k].cost);
		any = 1;
	    }
	if (!any)
	{
	    cells[c].seen = 1; cells[c].kind = 1; cells[c].floor = who->floorz>>FRACBITS; cells[c].from = -1;
	    push (c, 0);
	}
    }
}

static void finish (int c)
{
    int		n = 0, k, i;

    for (k=c ; k >= 0 ; k=cells[k].from) n++;
    if (n > maxroute) { maxroute = n; route = realloc (route, n*sizeof(*route)); }
    for (k=c, i=n-1 ; k >= 0 ; k=cells[k].from, i--) { route[i][0] = cx (k); route[i][1] = cy (k); }
    nroute = n;
    running = 0;
}

static int isGoal (int c)
{
    fixed_t	x = cx (c), y = cy (c);
    int		i;
    thinker_t*	th;
    static mobj_t* list[2048];
    static int	num, *ex, nex, *tr, ntr;

    if (c < 0)
    {
	// gather what to look for
	num = nex = ntr = 0;
	tr = realloc (tr, (numlines+1)*sizeof(int));
	for (i=0 ; i<numlines ; i++)
	    if (isTrigger (lines[i].special) && !used[i]) tr[ntr++] = i;
	ex = realloc (ex, (numlines+1)*sizeof(int));
	if (goalkind == 1)
	    for (i=0 ; i<numlines ; i++)
		if (lines[i].special == 11 || lines[i].special == 52 || lines[i].special == 197) ex[nex++] = i;
	for (th=thinkercap.next ; th!=&thinkercap && num<2048 ; th=th->next)
	    if (th->function.acp1 == (actionf_p1)P_MobjThinker)
	    {
		mobj_t* m = (mobj_t *)th;
		if ((goalkind == 2 && (m->flags & MF_COUNTKILL) && m->health > 0)
		    || isNewKey (m)) list[num++] = m;
	    }
	return 0;
    }
    for (i=0 ; i<nex ; i++)
    {
	line_t* l = &lines[ex[i]];
	fixed_t* b = l->bbox;
	if (x > b[2]-40*FRACUNIT && x < b[3]+40*FRACUNIT && y > b[1]-40*FRACUNIT && y < b[0]+40*FRACUNIT
	    && P_PointOnLineSide (x, y, l) == 0)
	    return 1;
    }
    for (i=0 ; i<num ; i++)
	if (abs (list[i]->x-x) < 24*FRACUNIT && abs (list[i]->y-y) < 24*FRACUNIT)
	{
	    if (list[i]->flags & MF_COUNTKILL) return 1;
	    if (bestkey < 0) { bestkey = c; keything = list[i]; }
	}
    if (bestswitch < 0)
	for (i=0 ; i<ntr ; i++)
	{
	    line_t* l = &lines[tr[i]];
	    fixed_t* b = l->bbox;
	    double dx, dy, t2, ex2, ey2;
	    if (x < b[2]-36*FRACUNIT || x > b[3]+36*FRACUNIT || y < b[1]-36*FRACUNIT || y > b[0]+36*FRACUNIT || P_PointOnLineSide (x, y, l))
		continue;
	    dx = l->dx/65536.0; dy = l->dy/65536.0;
	    t2 = ((x-l->v1->x)/65536.0*dx+(y-l->v1->y)/65536.0*dy)/(dx*dx+dy*dy+1e-9);
	    t2 = t2 < 0 ? 0 : t2 > 1 ? 1 : t2;
	    ex2 = (l->v1->x-x)/65536.0+t2*dx; ey2 = (l->v1->y-y)/65536.0+t2*dy;
	    if (hypot (ex2, ey2) < 34) { bestswitch = c; pressline = l; break; }
	}
    return 0;
}

// At the end of a route to a key or a switch: does what has to be done there.
void Nav_Act (void)
{
    mobj_t*	p = players[consoleplayer].mo;
    thinker_t*	th;

    if (found == 2 && keything)
    {
	// Still there? He may have taken it himself.
	for (th=thinkercap.next ; th!=&thinkercap ; th=th->next)
	    if ((mobj_t *)th == keything && th->function.acp1 == (actionf_p1)P_MobjThinker)
	    {
		P_UnsetThingPosition (keything);
		keything->x = p->x; keything->y = p->y; keything->z = p->z;
		P_SetThingPosition (keything);
		P_TouchSpecialThing (keything, p);
		break;
	    }
    }
    if (found == 3 && pressline)
    {
	used[pressline-lines] = 1;
	if (isTrigger (pressline->special) == 1) P_UseSpecialLine (p, pressline, 0);
	else P_CrossSpecialLine (pressline-lines, 0, p);
    }
}

void Nav_LevelInit (void)
{
    if (numlines > usedsize) { usedsize = numlines; used = realloc (used, usedsize); }
    memset (used, 0, usedsize);
}

// Returns 0 searching, 1 there is a route, 2 to a key instead, 3 to a switch, -1 none.
int Nav_Run (int budget)
{
    int		c, cost, i;

    if (found) return found;
    if (!running) return -1;
    if (!spent) isGoal (-1);
    while (nheap && budget-- > 0)
    {
	c = pop (&cost);
	spent++;
	if (cells[c].seen == 2)
	    continue;
	cells[c].seen = 2;
	if (isGoal (c)) { finish (c); return found = 1; }
	if (cells[c].tele)
	{
	    int n = cells[c].tele-1;
	    if (!cells[n].seen) { cells[n].kind = 1; cells[n].seen = 1; cells[n].cost = cost+30; cells[n].from = c; push (n, cost+30); }
	}
	for (i=0 ; i<8 ; i++)
	{
	    static const signed char dx[] = { 1,0,-1,0,1,1,-1,-1 }, dy[] = { 0,1,0,-1,1,-1,1,-1 };
	    int x = c%w+dx[i], y = c/w+dy[i], n = y*w+x, k, up;
	    if (x < 1 || y < 1 || x >= w-1 || y >= h-1 || cells[n].seen == 2)
		continue;
	    if (!cells[n].kind) look (n);
	    if (cells[n].kind == 2)
		continue;
	    if (i > 3)
	    {
		// No cutting across corners.
		if (!cells[c+dx[i]].kind) look (c+dx[i]);
		if (!cells[c+dy[i]*w].kind) look (c+dy[i]*w);
		if (cells[c+dx[i]].kind == 2 || cells[c+dy[i]*w].kind == 2) continue;
	    }
	    up = cells[n].floor-cells[c].floor;
	    if (up > 24 && cells[n].kind != 3 && cells[c].kind != 3)
		continue;
	    k = cost+(i < 4 ? 10 : 14)+(cells[n].kind == 3 ? 12 : 0)+(up < -64 ? 20 : 0);
	    if (cells[n].seen && cells[n].cost <= k)
		continue;
	    cells[n].seen = 1; cells[n].cost = k; cells[n].from = c;
	    push (n, k);
	}
    }
    if (nheap) return 0;
    if (bestkey >= 0) { finish (bestkey); return found = 2; }
    if (bestswitch >= 0) { finish (bestswitch); return found = 3; }
    running = 0;
    return found = -1;
}

int Nav_Route (int i, int* x, int* y)
{
    if (i >= nroute) return 0;
    *x = route[i][0]; *y = route[i][1];
    return 1;
}
int Nav_Length (void) { return nroute; }
