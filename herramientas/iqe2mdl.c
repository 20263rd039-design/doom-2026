// iqe2mdl in.iqe|in.md5mesh|in.md3 out.mdl gunscale anim... : compact skinned model for the DOOM port
// GUN=file.md3 puts that gun in the hand (tag_weapon), gunscale times its size.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define MAXV 20000
#define MAXT 40000
#define MAXJ 128
#define MAXF 4000
typedef struct { float p[3], n[3], t[4], uv[2]; unsigned char b[4], w[4]; } vert_t;
typedef struct { float m[12]; } mat_t;
typedef struct { char name[32]; int first, count, lodfirst, lodcount; } group_t;
typedef struct { char name[24]; int first, count; float fps, pad; } anim_t;
static vert_t v[MAXV]; static int nv;
static int tri[MAXT][3], tg[MAXT], nt;
static char jname[MAXJ][64]; static int jpar[MAXJ], nj, npose;
static mat_t bind[MAXJ], inv[MAXJ]; static mat_t* frames; static int nf;
static group_t g[32]; static int ng; static anim_t an[32]; static int na;

static mat_t pose (const char* s)
{
    float q[10] = {0,0,0,0,0,0,1,1,1,1}; mat_t m; char* e; int i;
    for (i=0 ; i<10 ; i++) { q[i] = strtof (s, &e); if (e == s) { q[i] = i < 6 ? 0 : 1; break; } s = e; }
    for ( ; i<10 ; i++) if (i > 6) q[i] = 1;
    float l = sqrtf (q[3]*q[3]+q[4]*q[4]+q[5]*q[5]+q[6]*q[6]), x = q[3]/l, y = q[4]/l, z = q[5]/l, w = q[6]/l;
    float r[9] = { 1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w), 2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w), 2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y) };
    for (int a=0 ; a<3 ; a++) { for (int b=0 ; b<3 ; b++) m.m[a*4+b] = r[a*3+b]*q[7+b]; m.m[a*4+3] = q[a]; }
    return m;
}
static mat_t mul (mat_t a, mat_t b)
{
    mat_t m;
    for (int r=0 ; r<3 ; r++) for (int c=0 ; c<4 ; c++)
	m.m[r*4+c] = a.m[r*4]*b.m[c]+a.m[r*4+1]*b.m[4+c]+a.m[r*4+2]*b.m[8+c]+(c == 3 ? a.m[r*4+3] : 0);
    return m;
}
static mat_t invert (mat_t a)
{
    float* m = a.m; mat_t o; float* r = o.m;
    float c0 = m[5]*m[10]-m[6]*m[9], c1 = m[6]*m[8]-m[4]*m[10], c2 = m[4]*m[9]-m[5]*m[8], d = 1/(m[0]*c0+m[1]*c1+m[2]*c2);
    r[0] = c0*d; r[1] = (m[2]*m[9]-m[1]*m[10])*d; r[2] = (m[1]*m[6]-m[2]*m[5])*d;
    r[4] = c1*d; r[5] = (m[0]*m[10]-m[2]*m[8])*d; r[6] = (m[2]*m[4]-m[0]*m[6])*d;
    r[8] = c2*d; r[9] = (m[1]*m[8]-m[0]*m[9])*d; r[10] = (m[0]*m[5]-m[1]*m[4])*d;
    for (int i=0 ; i<3 ; i++) r[i*4+3] = -(r[i*4]*m[3]+r[i*4+1]*m[7]+r[i*4+2]*m[11]);
    return o;
}
static int group (const char* n)
{
    for (int i=0 ; i<ng ; i++) if (!strcmp (g[i].name, n)) return i;
    strncpy (g[ng].name, n, 31); return ng++;
}
static int newgroup (const char* n)
{   // a second pair of hands is a part of its own
    char b[64]; int again = 0;
    for (int i=0 ; i<ng ; i++) if (!strcmp (g[i].name, n)) again = 1;
    snprintf (b, sizeof(b), "%s%s", n, again && strstr (n, "hand") ? "+" : ""); return group (b);
}
static const char* base_name (const char* s) { const char* e = strrchr (s, '/'); return e ? e+1 : s; }

static int md3 (const char* name, int j, mat_t at, float scale)
{
    FILE* f = fopen (name, "rb"); static char d[1<<20]; int n = f ? (int)fread (d, 1, sizeof(d), f) : 0, *h = (int *)d;
    if (n < 108 || memcmp (d, "IDP3", 4)) return 0;
    fclose (f);
    int ns = h[21], o = h[25];
    for (int s=0 ; s<ns ; s++)
    {
	int* q = (int *)(d+o); char* sh = d+o+q[23]; int gi = newgroup (base_name (sh)), base = nv, cnt = q[20], tc = q[21];
	if (strlen (base_name (sh)) == 0) gi = newgroup (d+o+4);
	int* tr = (int *)(d+o+q[22]); float* st = (float *)(d+o+q[24]); short* xy = (short *)(d+o+q[25]);
	for (int i=0 ; i<cnt ; i++)
	{
	    vert_t* v0 = &v[nv++]; float p[3]; memset (v0, 0, sizeof(*v0));
	    for (int a=0 ; a<3 ; a++) p[a] = xy[i*4+a]/64.0f*scale;
	    for (int a=0 ; a<3 ; a++) v0->p[a] = at.m[a*4]*p[0]+at.m[a*4+1]*p[1]+at.m[a*4+2]*p[2]+at.m[a*4+3];
	    v0->uv[0] = st[i*2]; v0->uv[1] = st[i*2+1]; v0->b[0] = j; v0->w[0] = 255;
	}
	for (int i=0 ; i<tc ; i++) { for (int k=0 ; k<3 ; k++) tri[nt][k] = base+tr[i*3+k]; tg[nt++] = gi; }
	o += q[26];
    }
    return 1;
}

static mat_t md5pose (const float* t, const float* r)
{
    char b[256]; float w = 1-r[0]*r[0]-r[1]*r[1]-r[2]*r[2]; w = w < 0 ? 0 : -sqrtf (w);
    snprintf (b, sizeof(b), "%.9g %.9g %.9g %.9g %.9g %.9g %.9g", t[0], t[1], t[2], r[0], r[1], r[2], w); return pose (b);
}
static int md5 (const char* name, int argc, char** argv)
{
    static struct { float uv[2]; int first, n; } mv[MAXV]; static struct { int j; float b, p[3]; } mw[MAXV*4]; static char l[1024];
    FILE* f = fopen (name, "r"); int gi = 0, nmv = 0, nmw = 0, a, b, c, d, injoints = 0; float x[8]; char s[256], *q;
    if (!f) return 0;
    while (fgets (l, sizeof(l), f))
    {
	if (!strncmp (l, "joints", 6)) injoints = 1;
	else if (l[0] == '}')
	{
	    if (nmv)
	    {
		for (int i=0 ; i<nmv ; i++)
		{
		    vert_t* o = &v[nv+i]; memset (o, 0, sizeof(*o)); o->uv[0] = mv[i].uv[0]; o->uv[1] = mv[i].uv[1];
		    int n = mv[i].n, ord[64]; float sum = 0;
		    for (int k=0 ; k<n ; k++)
		    {
			int e = mv[i].first+k; float* m = bind[mw[e].j].m; ord[k] = e;
			for (int y=0 ; y<3 ; y++) o->p[y] += mw[e].b*(m[y*4]*mw[e].p[0]+m[y*4+1]*mw[e].p[1]+m[y*4+2]*mw[e].p[2]+m[y*4+3]);
		    }
		    for (int k=0 ; k<n ; k++) for (int z=k+1 ; z<n ; z++) if (mw[ord[z]].b > mw[ord[k]].b) { int u = ord[k]; ord[k] = ord[z]; ord[z] = u; }
		    if (n > 4) n = 4;
		    for (int k=0 ; k<n ; k++) sum += mw[ord[k]].b;
		    int left = 255; for (int k=n-1 ; k>=0 ; k--) { int w = k ? (int)(mw[ord[k]].b/sum*255+0.5f) : left; o->b[k] = mw[ord[k]].j; o->w[k] = w; left -= w; }
		}
		nv += nmv; nmv = nmw = 0;
	    }
	    injoints = 0;
	}
	else if (injoints && sscanf (l, " \"%63[^\"]\" %d ( %f %f %f ) ( %f %f %f )", jname[nj], &jpar[nj], x, x+1, x+2, x+3, x+4, x+5) == 8)
	    { bind[nj] = md5pose (x, x+3); inv[nj] = invert (bind[nj]); nj++; }
	else if (sscanf (l, " shader \"%255[^\"]\"", s) == 1) gi = newgroup (base_name (s));
	else if (sscanf (l, " vert %d ( %f %f ) %d %d", &a, x, x+1, &b, &c) == 5) { mv[a].uv[0] = x[0]; mv[a].uv[1] = x[1]; mv[a].first = b; mv[a].n = c; if (a >= nmv) nmv = a+1; }
	else if (sscanf (l, " tri %d %d %d %d", &a, &b, &c, &d) == 4) { tri[nt][0] = nv+b; tri[nt][1] = nv+c; tri[nt][2] = nv+d; tg[nt++] = gi; }
	else if (sscanf (l, " weight %d %d %f ( %f %f %f )", &a, &b, x, x+1, x+2, x+3) == 6) { mw[a].j = b; mw[a].b = x[0]; mw[a].p[0] = x[1]; mw[a].p[1] = x[2]; mw[a].p[2] = x[3]; nmw++; }
    }
    fclose (f);
    for (int i=4 ; i<argc ; i++)
    {
	char fn[512]; snprintf (fn, sizeof(fn), "%s", name); q = strstr (fn, ".md5mesh"); snprintf (q, 64, "_%s.md5anim", argv[i]);
	int fl[MAXJ], st[MAXJ], n = 0, mode = 0, nb = 0, nd = 0; static float bf[MAXJ][6], data[MAXJ*6];
	if (!(f = fopen (fn, "r"))) { printf ("no %s\n", fn); continue; }
	strncpy (an[na].name, argv[i], 23); an[na].first = nf; an[na].fps = 24;
	while (fgets (l, sizeof(l), f))
	{
	    if (sscanf (l, "frameRate %f", x) == 1) an[na].fps = x[0];
	    else if (!strncmp (l, "hierarchy", 9)) mode = 1;
	    else if (!strncmp (l, "baseframe", 9)) mode = 2;
	    else if (!strncmp (l, "frame ", 6)) { mode = 3; nd = 0; }
	    else if (l[0] == '}')
	    {
		if (mode == 3)
		{
		    static mat_t cur[MAXJ];
		    for (int j=0 ; j<nj ; j++)
		    {
			float v6[6]; int k = st[j]; for (int e=0 ; e<6 ; e++) v6[e] = fl[j]>>e&1 ? data[k++] : bf[j][e];
			mat_t m = md5pose (v6, v6+3); cur[j] = jpar[j] < 0 ? m : mul (cur[jpar[j]], m); frames[nf*nj+j] = mul (cur[j], inv[j]);
		    }
		    nf++; an[na].count++;
		}
		mode = 0;
	    }
	    else if (mode == 1 && sscanf (l, " \"%*[^\"]\" %d %d %d", &a, &b, &c) == 3) { fl[n] = b; st[n++] = c; }
	    else if (mode == 2 && sscanf (l, " ( %f %f %f ) ( %f %f %f )", x, x+1, x+2, x+3, x+4, x+5) == 6) memcpy (bf[nb++], x, 24);
	    else if (mode == 3) { char* e; q = l; for (;;) { float y = strtof (q, &e); if (e == q) break; data[nd++] = y; q = e; } }
	}
	fclose (f); na++;
    }
    return 1;
}
static int flashjoint = -1; static float flashpos[3];

int main (int argc, char** argv)
{
    FILE* f = fopen (argv[1], "r"); static char l[1024]; float gun = atof (argv[3]); int base = 0, cg = 0, keep = -1, fi = 0, pi = 0; float fps = 60; char mesh[64] = "";
    static mat_t cur[MAXJ];
    if (!f) return 1;
    frames = calloc (sizeof(mat_t)*MAXJ, MAXF);
    if (strstr (argv[1], ".md5mesh")) { fclose (f); if (!md5 (argv[1], argc, argv)) return 1; goto loaded; }
    if (strstr (argv[1], ".md3"))
    {
	fclose (f); jpar[0] = -1; strcpy (jname[0], "root"); nj = 1; bind[0] = inv[0] = frames[0] = pose ("0 0 0 0 0 0 1");
	strcpy (an[0].name, "idle"); an[0].count = nf = na = 1; an[0].fps = 24;
	if (!md3 (argv[1], 0, bind[0], 1)) return 1;
	goto loaded;
    }
    while (fgets (l, sizeof(l), f))
    {
	char* s = l; while (*s == ' ' || *s == '\t') s++;
	if (!strncmp (s, "joint", 5)) { sscanf (s, "joint \"%63[^\"]\" %d", jname[nj], &jpar[nj]); nj++; }
	else if (!strncmp (s, "pq", 2))
	{
	    if (keep == -1) { mat_t m = pose (s+2); bind[npose] = jpar[npose] < 0 ? m : mul (bind[jpar[npose]], m); inv[npose] = invert (bind[npose]); npose++; }
	    else if (keep >= 0 && pi >= 0)
	    {
		mat_t m = pose (s+2); cur[pi] = jpar[pi] < 0 ? m : mul (cur[jpar[pi]], m);
		frames[nf*nj+pi] = mul (cur[pi], inv[pi]);
		if (++pi == nj) { nf++; an[keep].count++; pi = -1; }
	    }
	}
	else if (!strncmp (s, "mesh", 4)) { sscanf (s, "mesh \"%63[^\"]", mesh); base = nv; }
	else if (!strncmp (s, "material", 8))
	{
	    char* e = strrchr (s, '/'); char n[64]; sscanf (e ? e+1 : s+10, "%63[^\"]", n);
	    if (!strcmp (n, "armor") && !strstr ("armor_chest armor_shoe.L armor_shoe.R armor_groin armor_neck", mesh)) strcpy (n, "armor+");
	    cg = strstr (n, "hand") ? newgroup (n) : group (n);
	}
	else if (!strncmp (s, "vp", 2)) { sscanf (s+2, "%f %f %f", &v[nv].p[0], &v[nv].p[1], &v[nv].p[2]); nv++; }
	else if (!strncmp (s, "vt", 2)) sscanf (s+2, "%f %f", &v[nv-1].uv[0], &v[nv-1].uv[1]);
	else if (!strncmp (s, "vn", 2)) sscanf (s+2, "%f %f %f", &v[nv-1].n[0], &v[nv-1].n[1], &v[nv-1].n[2]);
	else if (!strncmp (s, "vx", 2)) sscanf (s+2, "%f %f %f %f", &v[nv-1].t[0], &v[nv-1].t[1], &v[nv-1].t[2], &v[nv-1].t[3]);
	else if (!strncmp (s, "vb", 2))
	{
	    int b[8]; float w[8], sum = 0; int n = 0; char *q = s+2, *e;
	    while (n < 8) { b[n] = strtol (q, &e, 10); if (e == q) break; q = e; w[n] = strtof (q, &e); if (e == q) break; q = e; n++; }
	    for (int i=0 ; i<n ; i++) for (int k=i+1 ; k<n ; k++) if (w[k] > w[i]) { float t = w[i]; int u = b[i]; w[i] = w[k]; b[i] = b[k]; w[k] = t; b[k] = u; }
	    if (n > 4) n = 4;
	    for (int i=0 ; i<n ; i++) sum += w[i];
	    int left = 255; for (int i=n-1 ; i>=0 ; i--) { int q8 = i ? (int)(w[i]/sum*255+0.5f) : left; v[nv-1].b[i] = b[i]; v[nv-1].w[i] = q8; left -= q8; }
	}
	else if (!strncmp (s, "fm", 2)) { int a, b, c; sscanf (s+2, "%d %d %d", &a, &b, &c); tri[nt][0] = base+a; tri[nt][1] = base+b; tri[nt][2] = base+c; tg[nt++] = cg; }
	else if (!strncmp (s, "animation", 9))
	{
	    char n[64]; sscanf (s, "animation \"%63[^\"]", n); keep = -2; fi = 0; fps = 60;
	    for (int i=4 ; i<argc ; i++) if (!strcmp (argv[i], n)) { keep = na++; strncpy (an[keep].name, n, 23); an[keep].first = nf; }
	}
	else if (!strncmp (s, "framerate", 9)) { sscanf (s+9, "%f", &fps); if (keep >= 0) an[keep].fps = fps > 45 ? 30 : fps; }
	else if (!strncmp (s, "frame", 5)) { int step = fps > 100 ? 4 : fps > 45 ? 2 : 1; pi = keep >= 0 && fi%step == 0 ? 0 : -1; if (keep >= 0) an[keep].fps = fps/step; fi++; }
    }
loaded:
    if (nv && v[0].n[0] == 0 && v[0].n[1] == 0 && v[0].n[2] == 0)
    {   // smooth normals across points in the same place
	static float acc[MAXV][3]; static int first[MAXV];
	for (int i=0 ; i<nv ; i++) { first[i] = i; for (int k=0 ; k<i ; k++) if (first[k] == k && fabsf (v[k].p[0]-v[i].p[0]) < 1e-4f && fabsf (v[k].p[1]-v[i].p[1]) < 1e-4f && fabsf (v[k].p[2]-v[i].p[2]) < 1e-4f) { first[i] = k; break; } }
	static float fn[MAXT][3];
	for (int t=0 ; t<nt ; t++)
	{
	    float *a = v[tri[t][0]].p, *b = v[tri[t][1]].p, *c = v[tri[t][2]].p, e[3], h[3];
	    for (int x=0 ; x<3 ; x++) { e[x] = c[x]-a[x]; h[x] = b[x]-a[x]; }
	    fn[t][0] = e[1]*h[2]-e[2]*h[1]; fn[t][1] = e[2]*h[0]-e[0]*h[2]; fn[t][2] = e[0]*h[1]-e[1]*h[0];
	    for (int k=0 ; k<3 ; k++) for (int x=0 ; x<3 ; x++) acc[first[tri[t][k]]][x] += fn[t][x];
	}
	for (int i=0 ; i<nv ; i++) { float* q = acc[first[i]], l = sqrtf (q[0]*q[0]+q[1]*q[1]+q[2]*q[2])+1e-12f; for (int x=0 ; x<3 ; x++) v[i].n[x] = q[x]/l; }
    }
    for (int j=0 ; j<nj ; j++) if (!strcmp (jname[j], "tag_flash")) { flashjoint = j; for (int x=0 ; x<3 ; x++) flashpos[x] = bind[j].m[x*4+3]; }
    // the gun goes in before the tangents are made, on the hand's own axes
    if (gun > 0)
	for (int j=0 ; j<nj ; j++) if (!strcmp (jname[j], "tag_weapon"))
	{
	    mat_t now = mul (frames[an[0].first*nj+j], bind[j]), turn; int fa = 0, ua = 0; float best = 0;
	    memset (&turn, 0, sizeof(turn));
	    for (int a=0 ; a<3 ; a++) if (fabsf (now.m[a]) > best) { best = fabsf (now.m[a]); fa = a; }
	    best = 0; for (int a=0 ; a<3 ; a++) if (a != fa && fabsf (now.m[8+a]) > best) { best = fabsf (now.m[8+a]); ua = a; }
	    float F[3] = {0}, Up[3] = {0}; F[fa] = now.m[fa] < 0 ? -1 : 1; Up[ua] = now.m[8+ua] < 0 ? -1 : 1;
	    for (int a=0 ; a<3 ; a++) { turn.m[a*4] = F[a]; turn.m[a*4+2] = Up[a]; }
	    turn.m[1] = Up[1]*F[2]-Up[2]*F[1]; turn.m[5] = Up[2]*F[0]-Up[0]*F[2]; turn.m[9] = Up[0]*F[1]-Up[1]*F[0];
	    int from = nv, ft = nt; mat_t at = mul (bind[j], turn);
	    if (!md3 (getenv ("GUN"), j, at, gun)) { printf ("no gun\n"); return 1; }
	    for (int t=ft ; t<nt ; t++)
	    {
		float *a = v[tri[t][0]].p, *b = v[tri[t][1]].p, *c = v[tri[t][2]].p, e[3], h[3];
		for (int x=0 ; x<3 ; x++) { e[x] = c[x]-a[x]; h[x] = b[x]-a[x]; }
		float n[3] = { e[1]*h[2]-e[2]*h[1], e[2]*h[0]-e[0]*h[2], e[0]*h[1]-e[1]*h[0] };
		for (int k=0 ; k<3 ; k++) for (int x=0 ; x<3 ; x++) v[tri[t][k]].n[x] += n[x];
	    }
	    for (int i=from ; i<nv ; i++) { float* q = v[i].n, l = sqrtf (q[0]*q[0]+q[1]*q[1]+q[2]*q[2])+1e-20f; for (int x=0 ; x<3 ; x++) q[x] /= l; v[i].t[0] = 1; v[i].t[3] = 1; }
	}
    if (nv && v[0].t[0] == 0 && v[0].t[1] == 0 && v[0].t[2] == 0)
    {
	static float ta[MAXV][3], bi[MAXV][3];
	for (int t=0 ; t<nt ; t++)
	{
	    vert_t *a = &v[tri[t][0]], *b = &v[tri[t][1]], *c = &v[tri[t][2]];
	    float u1 = b->uv[0]-a->uv[0], v1 = b->uv[1]-a->uv[1], u2 = c->uv[0]-a->uv[0], v2 = c->uv[1]-a->uv[1], d = u1*v2-u2*v1;
	    if (fabsf (d) < 1e-12f) continue;
	    for (int k=0 ; k<3 ; k++) for (int x=0 ; x<3 ; x++)
	    {
		ta[tri[t][k]][x] += ((b->p[x]-a->p[x])*v2-(c->p[x]-a->p[x])*v1)/d;
		bi[tri[t][k]][x] += ((c->p[x]-a->p[x])*u1-(b->p[x]-a->p[x])*u2)/d;
	    }
	}
	for (int i=0 ; i<nv ; i++)
	{
	    float *n = v[i].n, *q = ta[i], *w = bi[i], d = n[0]*q[0]+n[1]*q[1]+n[2]*q[2], l = 0;
	    for (int x=0 ; x<3 ; x++) { q[x] -= n[x]*d; l += q[x]*q[x]; }
	    l = sqrtf (l); if (l < 1e-9f) { q[0] = 1; l = 1; }
	    for (int x=0 ; x<3 ; x++) v[i].t[x] = q[x]/l;
	    float h = (n[1]*q[2]-n[2]*q[1])*w[0]+(n[2]*q[0]-n[0]*q[2])*w[1]+(n[0]*q[1]-n[1]*q[0])*w[2];
	    v[i].t[3] = h < 0 ? -1 : 1;
	}
    }
    // groups in order, then a lighter copy made by merging nearby points
    float lo[3] = {1e9,1e9,1e9}, hi[3] = {-1e9,-1e9,-1e9}, size = 0;
    for (int i=0 ; i<nv ; i++) for (int a=0 ; a<3 ; a++) { if (v[i].p[a] < lo[a]) lo[a] = v[i].p[a]; if (v[i].p[a] > hi[a]) hi[a] = v[i].p[a]; }
    for (int a=0 ; a<3 ; a++) if (hi[a]-lo[a] > size) size = hi[a]-lo[a];
    unsigned* idx = malloc (nt*6*4); int ni = 0; int* rep = malloc (nv*4); float cell = size/36;
    for (int i=0 ; i<ng ; i++) { g[i].first = ni; for (int t=0 ; t<nt ; t++) if (tg[t] == i) for (int k=0 ; k<3 ; k++) idx[ni++] = tri[t][k]; g[i].count = ni-g[i].first; }
    for (int i=0 ; i<ng ; i++)
    {
	g[i].lodfirst = ni; memset (rep, -1, nv*4);
	static int used[MAXV]; int nu = 0;
	for (int t=0 ; t<nt ; t++) if (tg[t] == i)
	{
	    int r[3];
	    for (int k=0 ; k<3 ; k++)
	    {
		int a = tri[t][k];
		if (rep[a] < 0)
		{
		    int u; for (u=0 ; u<nu ; u++) if (floorf (v[used[u]].p[0]/cell) == floorf (v[a].p[0]/cell) && floorf (v[used[u]].p[1]/cell) == floorf (v[a].p[1]/cell) && floorf (v[used[u]].p[2]/cell) == floorf (v[a].p[2]/cell)
			&& v[used[u]].n[0]*v[a].n[0]+v[used[u]].n[1]*v[a].n[1]+v[used[u]].n[2]*v[a].n[2] > 0) break;
		    if (u == nu) used[nu++] = a;
		    rep[a] = used[u];
		}
		r[k] = rep[a];
	    }
	    if (r[0] != r[1] && r[1] != r[2] && r[0] != r[2]) for (int k=0 ; k<3 ; k++) idx[ni++] = r[k];
	}
	g[i].lodcount = ni-g[i].lodfirst;
    }
    FILE* o = fopen (argv[2], "wb"); int hdr[8] = { 0x324c444d, nv, ni, nj, ng, na, nf, flashjoint };
    fwrite (hdr, 4, 8, o); fwrite (g, sizeof(g[0]), ng, o); fwrite (an, sizeof(an[0]), na, o); fwrite (v, sizeof(v[0]), nv, o); fwrite (idx, 4, ni, o); fwrite (frames, sizeof(mat_t), nf*nj, o); fwrite (flashpos, 4, 3, o); fclose (o);
    printf ("%s: v %d tri %d lod", argv[2], nv, nt); int lt = 0; for (int i=0 ; i<ng ; i++) lt += g[i].lodcount/3; printf (" %d joints %d frames %d\n", lt, nj, nf);
    for (int i=0 ; i<ng ; i++) printf ("  [%s %d]", g[i].name, g[i].count/3); printf ("\n");
    if (getenv ("PARTS")) for (int i=0 ; i<ng ; i++)
    {   // where each part is while idle
	float a[3] = {1e9,1e9,1e9}, b[3] = {-1e9,-1e9,-1e9};
	for (int e=0 ; e<g[i].count ; e++) { vert_t* q = &v[idx[g[i].first+e]]; float p[3] = {0,0,0}; for (int w=0 ; w<4 ; w++) { float* m = frames[an[0].first*nj+q->b[w]].m; for (int c=0 ; c<3 ; c++) p[c] += q->w[w]/255.0f*(m[c*4]*q->p[0]+m[c*4+1]*q->p[1]+m[c*4+2]*q->p[2]+m[c*4+3]); }
	    for (int c=0 ; c<3 ; c++) { if (p[c] < a[c]) a[c] = p[c]; if (p[c] > b[c]) b[c] = p[c]; } }
	printf ("  part %s x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f\n", g[i].name, a[0], b[0], a[1], b[1], a[2], b[2]);
    }
    for (int i=0 ; i<na ; i++)
    {   // size in the pose, to scale it
	float a[3] = {1e9,1e9,1e9}, b[3] = {-1e9,-1e9,-1e9};
	for (int k=0 ; k<nv ; k++) { float p[3] = {0,0,0}; for (int w=0 ; w<4 ; w++) { float* m = frames[an[i].first*nj+v[k].b[w]].m; for (int c=0 ; c<3 ; c++) p[c] += v[k].w[w]/255.0f*(m[c*4]*v[k].p[0]+m[c*4+1]*v[k].p[1]+m[c*4+2]*v[k].p[2]+m[c*4+3]); }
	    for (int c=0 ; c<3 ; c++) { if (p[c] < a[c]) a[c] = p[c]; if (p[c] > b[c]) b[c] = p[c]; } }
	printf ("  %s n%d fps%.0f x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f\n", an[i].name, an[i].count, an[i].fps, a[0], b[0], a[1], b[1], a[2], b[2]);
    }
    return 0;
}
