// Finds strong bridges for the train bridge contest, and is a second judge written apart from bridge.py.
//   search eval <rules> <design.txt>...               heaviest train per design
//   search find <rules> <family> <seed> <seconds>     simulated annealing, prints the best design
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define MJ 64
#define MB 260
#define NP 22
#define NT 12
#define MD 104
#define SZ (MB + NT + MD)
typedef struct { double price, weight, pull, push, buckle, stiff; } Mat;
typedef struct { int nj; double x[MJ], y[MJ]; int nb; int a[MB], b[MB], m[MB]; } Des;   // 0-12 track, 13-15 L1-3, 16-18 R1-3, 19 LB, 20 RB, 21.. own
static Mat mat[4]; static double budget, sinkmax, loco, car, low = -12, high = 16; static int walls = 3; static int maxj = 40, maxb = 150;
static double GX[21] = {0,4,8,12,16,20,24,28,32,36,40,44,48, 0,0,0, 48,48,48, -12, 60}, GY[21] = {0,0,0,0,0,0,0,0,0,0,0,0,0, -4,-8,-12, -4,-8,-12, 0, 0};
static int isfixed(int j) { return j == 0 || j == 12 || (j >= 13 && j <= 20); }

typedef struct { int M, S, nc, cab[MB]; double k[MB], dead[SZ], per[NP][5][SZ], pull[SZ], push[SZ], pair[MB][SZ]; char have[MB]; double own[MB]; int n; double inv[MD][MD]; int dof[MJ][1]; int vn[MB], vp[MB][4]; double vv[MB][4]; int lowd[11]; } Br;

static double len(const Des *d, int i) { return hypot(d->x[d->b[i]] - d->x[d->a[i]], d->y[d->b[i]] - d->y[d->a[i]]); }
static double cost(const Des *d) { double c = 0; for (int i = 0; i < d->nb; i++) c += len(d, i) * mat[d->m[i]].price; return c; }

static void result(const Br *b, const double *u, double *out) {
  for (int m = 0; m < b->M; m++) { double s = 0; for (int q = 0; q < b->vn[m]; q++) s += b->vv[m][q] * u[b->vp[m][q]]; out[m] = s * b->k[m]; }
  memcpy(out + b->M, u, b->n * sizeof(double));
}
static int build(const Des *d, Br *b) {
  int n = 0; for (int j = 0; j < d->nj; j++) { if (isfixed(j)) b->dof[j][0] = -1; else { b->dof[j][0] = n; n += 2; } }
  if (n > MD) return 0;
  b->n = n; b->M = 12 + d->nb; b->S = b->M + n; b->nc = 0; static __thread double K[MD][MD], L[MD][MD]; double f[MD] = {0};
  for (int i = 0; i < n; i++) memset(K[i], 0, n * sizeof(double));
  for (int m = 0; m < b->M; m++) {
    int a = m < 12 ? m : d->a[m - 12], c = m < 12 ? m + 1 : d->b[m - 12], t = m < 12 ? 3 : d->m[m - 12];
    double dx = d->x[c] - d->x[a], dy = d->y[c] - d->y[a], l = hypot(dx, dy); b->k[m] = mat[t].stiff / l; b->own[m] = mat[t].weight * l / 2; b->vn[m] = 0; b->have[m] = 0;
    for (int e = 0; e < 2; e++) { int j = e ? c : a, q = b->dof[j][0]; double s = e ? 1 : -1; if (q < 0) continue;
      b->vp[m][b->vn[m]] = q; b->vv[m][b->vn[m]++] = s * dx / l; b->vp[m][b->vn[m]] = q + 1; b->vv[m][b->vn[m]++] = s * dy / l; f[q + 1] -= mat[t].weight * l / 2; }
    for (int p = 0; p < b->vn[m]; p++) for (int q = 0; q < b->vn[m]; q++) K[b->vp[m][p]][b->vp[m][q]] += b->k[m] * b->vv[m][p] * b->vv[m][q];
    b->pull[m] = mat[t].pull; b->push[m] = t == 3 ? mat[t].push : fmin(mat[t].push, mat[t].buckle / (l * l)); if (t == 2) b->cab[b->nc++] = m;
  }
  for (int j = 0; j < 11; j++) b->lowd[j] = b->dof[j + 1][0] + 1;
  for (int j = 0; j < n; j++) b->pull[b->M + j] = b->push[b->M + j] = sinkmax;
  double top = 0; for (int i = 0; i < n; i++) top = fmax(top, K[i][i]);
  for (int i = 0; i < n; i++) for (int j = 0; j <= i; j++) {
    double s = K[i][j]; for (int k = 0; k < j; k++) s -= L[i][k] * L[j][k];
    if (i == j) { if (s < 1e-9 * top) return 0; L[i][i] = sqrt(s); } else L[i][j] = s / L[j][j]; }
  static __thread double Li[MD][MD];
  for (int c = 0; c < n; c++) { for (int i = 0; i < c; i++) Li[i][c] = 0; Li[c][c] = 1 / L[c][c]; for (int i = c + 1; i < n; i++) { double s = 0; for (int k = c; k < i; k++) s -= L[i][k] * Li[k][c]; Li[i][c] = s / L[i][i]; } }
  for (int i = 0; i < n; i++) for (int j = 0; j <= i; j++) { double s = 0; for (int k = i; k < n; k++) s += Li[k][i] * Li[k][j]; b->inv[i][j] = b->inv[j][i] = s; }
  double u[MD], unit[13][SZ]; memset(unit, 0, sizeof unit);
  for (int i = 0; i < n; i++) { u[i] = 0; for (int j = 0; j < n; j++) u[i] += b->inv[i][j] * f[j]; }
  result(b, u, b->dead);
  for (int j = 1; j < 12; j++) { for (int i = 0; i < n; i++) u[i] = -b->inv[i][b->lowd[j - 1]]; result(b, u, unit[j]); }
  for (int p = 0; p < NP; p++) for (int c = 0; c < 5; c++) { int i = p - 2 * c, h = i - 1;
    for (int m = 0; m < b->S; m++) b->per[p][c][m] = ((i >= 0 && i <= 12 ? unit[i][m] : 0) + (h >= 0 && h <= 12 ? unit[h][m] : 0)) / 2; }
  return 1;
}
static const double *pair(Br *b, int r) {
  if (!b->have[r]) { double u[MD]; for (int i = 0; i < b->n; i++) { u[i] = 0; for (int q = 0; q < b->vn[r]; q++) u[i] += b->vv[r][q] * b->inv[i][b->vp[r][q]]; } result(b, u, b->pair[r]); b->have[r] = 1; }
  return b->pair[r];
}
static void without(Br *b, const double *full, const int *out, int n, double *V) {
  const double g = 1 - 1e-8; double A[64][65]; memcpy(V, full, b->S * sizeof(double)); if (!n) return;
  if (n > 64) { V[b->M] = 1e9; return; }
  for (int r = 0; r < n; r++) { for (int s = 0; s < n; s++) A[r][s] = (r == s) - g * pair(b, out[s])[out[r]]; A[r][n] = full[out[r]]; }
  for (int c = 0; c < n; c++) { int p = c; for (int r = c + 1; r < n; r++) if (fabs(A[r][c]) > fabs(A[p][c])) p = r;
    if (p != c) for (int k = c; k <= n; k++) { double t = A[c][k]; A[c][k] = A[p][k]; A[p][k] = t; }
    for (int r = 0; r < n; r++) if (r != c && A[r][c]) { double f = A[r][c] / A[c][c]; for (int k = c; k <= n; k++) A[r][k] -= f * A[c][k]; } }
  for (int r = 0; r < n; r++) { double y = g * A[r][n] / (A[r][r] ? A[r][r] : 1e-12); const double *P = pair(b, out[r]); for (int m = 0; m < b->S; m++) V[m] += y * P[m]; }
}
// slack[] per place is kept as a bitmap over b->cab
static void settle(Br *b, const double *full, const int *broken, int nb, char *slack, double *V) {
  int out[MB], turn = 0; char gone[MB] = {0}; for (int i = 0; i < nb; i++) gone[broken[i]] = 1;
  while (1) { int n = 0; for (int i = 0; i < nb; i++) out[n++] = broken[i]; for (int i = 0; i < b->nc; i++) if (slack[i] && !gone[b->cab[i]]) out[n++] = b->cab[i];
    without(b, full, out, n, V); int pick = -1; double worst = 0;
    for (int i = 0; i < b->nc; i++) { int c = b->cab[i]; if (gone[c]) continue; if (slack[i] ? V[c] > 1e-7 : V[c] < -1e-7) { if (turn >= 3 * b->nc) { pick = i; break; } if (fabs(V[c]) > worst) { worst = fabs(V[c]); pick = i; } } }
    if (pick < 0 || turn > 5000) { for (int i = 0; i < n; i++) V[out[i]] = 0; return; }
    slack[pick] = !slack[pick]; turn++; }
}
static __thread int firstbreak;
// exact: one ton per crossing on car 4, 3, 2, 1, as in the contest. Otherwise 10 tons per crossing spread evenly, with a fraction at the end (for the search)
static double run(Br *b, int exact) {
  static __thread double F[NP][SZ]; double w[5] = {loco, car, car, car, car}; static __thread char slack[NP][MB]; memset(slack, 0, sizeof slack); int broken[MB], nb = 0, S = b->S; double best = 0, before = 1; firstbreak = -1;
  for (int p = 0; p < NP; p++) for (int m = 0; m < S; m++) { F[p][m] = b->dead[m]; for (int c = 0; c < 5; c++) F[p][m] += w[c] * b->per[p][c][m]; }
  for (int lev = 0; lev <= 2000; lev++) { double most = 0;
    if (lev) for (int c = 1; c < 5; c++) { double add = exact ? (c == 4 - (lev - 1) % 4) : 2.5; if (add) { w[c] += add; for (int p = 0; p < NP; p++) for (int m = 0; m < S; m++) F[p][m] += add * b->per[p][c][m]; } }
    for (int p = 0; p < NP; p++) while (1) { double tmp[SZ], *V = F[p]; int slow = nb > 0;
      if (!slow) for (int i = 0; i < b->nc; i++) if (slack[p][i] || V[b->cab[i]] < -1e-7) { slow = 1; break; }
      if (slow) { settle(b, F[p], broken, nb, slack[p], tmp); V = tmp; }
      double r[SZ], worst = 0, sunk = 0; int k = -1; for (int m = 0; m < S; m++) { r[m] = V[m] >= 0 ? V[m] / b->pull[m] : b->push[m] ? -V[m] / b->push[m] : 0; if (m < b->M) { if (r[m] > worst) worst = r[m]; } else { if (r[m] > sunk) sunk = r[m]; if (k < 0 && r[m] > 1 + 1e-5) k = m; } }
      if (worst > most) most = worst; if (sunk > most) most = sunk;
      if (k < 0) { if (worst <= 1 + 1e-5) break; for (k = 0; r[k] < worst * (1 - 1e-5); k++); }
      if (firstbreak < 0) firstbreak = k;
      if (k >= b->M || k < 12) { if (exact) return best; if (!lev) return 20 * pow(most, -.3); double f = (1 - before) / (most - before); return best + 10 * (f < 0 ? 0 : f > .999 ? .999 : f); }
      broken[nb++] = k; { double u[MD], w_[SZ]; for (int i = 0; i < b->n; i++) { u[i] = 0; for (int q = 0; q < b->vn[k]; q += 2) u[i] -= b->own[k] * b->inv[i][b->vp[k][q] + 1]; } result(b, u, w_); for (int q = 0; q < NP; q++) for (int m = 0; m < S; m++) F[q][m] -= w_[m]; } }
    best = 0; for (int c = 0; c < 5; c++) best += w[c]; before = most < 1 ? most : 1 - 1e-6; }
  return best;
}

// ───────── half a bridge (x <= 24) that is mirrored; b >= 100 means the mirror image of joint b - 100 ─────────
static unsigned long long rs; static double U(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (rs >> 11) * (1.0 / 9007199254740992.0); } static int RI(int n) { return (int)(U() * n); }
static double G(void) { return sqrt(-2 * log(U() + 1e-300)) * cos(6.283185307 * U()); }
static int mir(int j) { return j <= 12 ? 12 - j : j <= 15 ? j + 3 : j <= 18 ? j - 3 : j == 19 ? 20 : 19; }
static int expand(const Des *h, Des *d) {
  int map[MJ], im[MJ]; for (int j = 0; j < 21; j++) { map[j] = j; im[j] = mir(j); d->x[j] = GX[j]; d->y[j] = GY[j]; } d->nj = 21; d->nb = 0;
  for (int j = 21; j < h->nj; j++) { if (d->nj + 2 > MJ) return 0; map[j] = im[j] = d->nj; d->x[d->nj] = h->x[j]; d->y[d->nj++] = h->y[j]; if (h->x[j] < 24) { im[j] = d->nj; d->x[d->nj] = 48 - h->x[j]; d->y[d->nj++] = h->y[j]; } }
  if (d->nj - 21 > maxj) return 0;
  for (int i = 0; i < h->nb; i++) { int a = h->a[i], b = h->b[i], mb = b >= 100; if (mb) b -= 100; int p = map[a], q = mb ? im[b] : map[b], r = im[a], s = mb ? map[b] : im[b]; if (p == q) return 0;
    if (d->nb + 2 > MB || d->nb + 2 > maxb) return 0;
    d->a[d->nb] = p; d->b[d->nb] = q; d->m[d->nb++] = h->m[i];
    if (!((p == r && q == s) || (p == s && q == r))) { d->a[d->nb] = r; d->b[d->nb] = s; d->m[d->nb++] = h->m[i]; } }
  for (int i = 21; i < d->nj; i++) for (int j = 0; j < i; j++) if (fabs(d->x[i] - d->x[j]) < .05 && fabs(d->y[i] - d->y[j]) < .05) return 0;
  for (int i = 0; i < d->nb; i++) { int a = d->a[i], b = d->b[i]; double l = len(d, i); if (l < .5 || l > 30) return 0; if (isfixed(a) && isfixed(b)) return 0;
    for (int e = 0; e < 2; e++) { double E = e ? 48 : 0, x1 = d->x[a], x2 = d->x[b]; if ((x1 - E) * (x2 - E) < 0 && d->y[a] + (d->y[b] - d->y[a]) * (E - x1) / (x2 - x1) < -1e-9) return 0; } }
  return 1;
}
static int use_walls = 1, use_banks = 1, side = 0, use_mat[3] = {1, 1, 1};     // family limits
static int legal(const Des *h) {
  for (int j = 21; j < h->nj; j++) { if (h->x[j] > 24 || h->x[j] < -12 || h->y[j] < low || h->y[j] > high) return 0; if (h->y[j] < 0 && h->x[j] < 0) return 0; if (side < 0 && h->y[j] > -.4) return 0; if (side > 0 && h->y[j] < .4) return 0; }
  for (int i = 0; i < h->nb; i++) { int a = h->a[i], b = h->b[i] % 100; double x1 = h->x[a], y1 = h->y[a], x2 = h->b[i] >= 100 ? 48 - h->x[b] : h->x[b], y2 = h->y[b]; if (x1 > x2) { double t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    if (x1 < 0 && fmin(y1, x2 <= 0 ? y2 : y1 + (y2 - y1) * -x1 / (x2 - x1)) < -1e-9) return 0;
    if (!use_mat[h->m[i]]) return 0; if (!use_walls && ((a >= 13 && a <= 18) || (b >= 13 && b <= 18))) return 0; if (!use_banks && (a == 19 || b == 19)) return 0; if ((a >= 13 + walls && a <= 15) || (b >= 13 + walls && b <= 15)) return 0; }
  return 1;
}
static void dropjoint(Des *h, int j) { int n = 0; for (int i = 0; i < h->nb; i++) { int a = h->a[i], b = h->b[i], bb = b % 100; if (a == j || bb == j) continue; if (a > j) a--; if (bb > j) b--; h->a[n] = a; h->b[n] = b; h->m[n++] = h->m[i]; } h->nb = n; for (int k = j; k + 1 < h->nj; k++) { h->x[k] = h->x[k + 1]; h->y[k] = h->y[k + 1]; } h->nj--; }
static void tidy(Des *h) { for (int j = h->nj - 1; j >= 21; j--) { int u = 0; for (int i = 0; i < h->nb; i++) u += (h->a[i] == j) + (h->b[i] % 100 == j); if (u < 2) dropjoint(h, j); } }
static int anyj(const Des *h) { while (1) { int j = RI(h->nj); if (j >= 7 && j <= 12) continue; if (j >= 16 && j <= 18) continue; if (j == 20) continue; if (j >= 13 && j <= 15 && !use_walls) continue; if (j >= 13 + walls && j <= 15) continue; if (j == 19 && !use_banks) continue; return j; } }
static double r1(double v) { return round(v * 10) / 10 + 0.0; }
static int rmat(void) { while (1) { int m = RI(3); if (use_mat[m]) return m; } }
static void addbeam(Des *h, int a, int b, int m) { if (h->nb < MB - 2) { h->a[h->nb] = a; h->b[h->nb] = b; h->m[h->nb++] = m; } }
static void mutate(Des *h, double heat) {
  int k = RI(100);
  if (k < 40 && h->nj > 21) { int j = 21 + RI(h->nj - 21); double s = .3 + 2 * heat; if (h->x[j] == 24 && U() < .8) h->y[j] = r1(h->y[j] + s * G()); else { h->x[j] = r1(h->x[j] + s * G()); h->y[j] = r1(h->y[j] + s * G()); if (h->x[j] > 24) h->x[j] = 24; } }
  else if (k < 60 && h->nb) h->m[RI(h->nb)] = rmat();
  else if (k < 68 && h->nb) { int i = RI(h->nb); h->nb--; h->a[i] = h->a[h->nb]; h->b[i] = h->b[h->nb]; h->m[i] = h->m[h->nb]; }
  else if (k < 78) { int a = anyj(h), b = anyj(h); if (a != b || U() < .3) addbeam(h, a, a == b ? b + 100 : U() < .1 ? b + 100 : b, rmat()); }
  else if (k < 84 && h->nb) { int i = RI(h->nb); addbeam(h, h->a[i], h->b[i], U() < .5 ? h->m[i] : rmat()); }
  else if (k < 90 && h->nb) { int i = RI(h->nb); if (U() < .5) h->a[i] = anyj(h); else h->b[i] = h->b[i] >= 100 ? anyj(h) + 100 : anyj(h); }
  else if (k < 95 && h->nb && h->nj < MJ - 2) { int i = RI(h->nb), a = h->a[i], b = h->b[i]; if (b < 100) { int j = h->nj++; h->x[j] = r1((h->x[a] + h->x[b]) / 2 + G()); h->y[j] = r1((h->y[a] + h->y[b]) / 2 + G()); if (h->x[j] > 24) h->x[j] = 24; h->b[i] = j; addbeam(h, j, b, h->m[i]); addbeam(h, j, anyj(h), rmat()); } }
  else if (h->nj > 21) dropjoint(h, 21 + RI(h->nj - 21));
  for (int i = h->nb - 1; i >= 0; i--) if (h->a[i] == h->b[i]) { h->nb--; h->a[i] = h->a[h->nb]; h->b[i] = h->b[h->nb]; h->m[i] = h->m[h->nb]; }
  tidy(h);
}
static void start(Des *h, const char *fam) {
  h->nj = 21; h->nb = 0; for (int j = 0; j < 21; j++) { h->x[j] = GX[j]; h->y[j] = GY[j]; }
  int o[7]; double d = 4 + 4 * U();
  if (!strcmp(fam, "arch")) { side = -1; use_banks = 0; for (int i = 1; i <= 6; i++) { double t = (4. * i - 24) / 24; o[i] = h->nj++; h->x[o[i]] = 4 * i; h->y[o[i]] = r1(-1.5 - (-low - 2) * t * t); } addbeam(h, 12 + walls, o[1], 1); addbeam(h, 11 + walls, o[1], 0); addbeam(h, 0, o[1], 0); }
  else if (!strcmp(fam, "under")) { side = -1; use_walls = use_banks = 0; for (int i = 1; i <= 6; i++) { o[i] = h->nj++; h->x[o[i]] = 4 * i; h->y[o[i]] = r1(-d); } addbeam(h, 0, o[1], 1); }
  else if (!strcmp(fam, "over")) { side = 1; use_walls = use_banks = 0; for (int i = 1; i <= 6; i++) { o[i] = h->nj++; h->x[o[i]] = 4 * i; h->y[o[i]] = r1(d); } addbeam(h, 0, o[1], 1); }
  else if (!strcmp(fam, "hang")) { side = 1; use_walls = 0; use_mat[2] = 1; int t = h->nj++; h->x[t] = 0; h->y[t] = 12; for (int i = 1; i <= 6; i++) { double s = (24 - 4. * i) / 24; o[i] = h->nj++; h->x[o[i]] = 4 * i; h->y[o[i]] = r1(2 + 10 * s * s); } addbeam(h, 0, t, 1); addbeam(h, 0, t, 1); addbeam(h, 19, t, 2); addbeam(h, 19, t, 2); addbeam(h, t, o[1], 1); }
  else { for (int i = 1; i <= 6; i++) { o[i] = h->nj++; h->x[o[i]] = 4 * i; h->y[o[i]] = r1(U() < .5 ? -d : d); } double s = h->y[o[6]] < 0 ? -1 : 1; for (int i = 1; i <= 6; i++) h->y[o[i]] = s * d; addbeam(h, 0, o[1], 1); }
  for (int i = 1; i <= 6; i++) { addbeam(h, i, o[i], 1); if (i < 6) { addbeam(h, o[i], o[i + 1], 1); addbeam(h, i, o[i + 1], 1); addbeam(h, o[i], i + 1, 1); } }
}
static const char *MN[3] = {"wood", "steel", "cable"};
#pragma GCC diagnostic ignored "-Wformat-overflow"
static void nm(int j, char *s) { if (j <= 12) sprintf(s, "T%d", j); else if (j <= 15) sprintf(s, "L%d", j - 12); else if (j <= 18) sprintf(s, "R%d", j - 15); else if (j == 19) strcpy(s, "LB"); else if (j == 20) strcpy(s, "RB"); else sprintf(s, "j%d", j - 20); }
static void json(const Des *d, FILE *f) { char s[9], t[9]; fprintf(f, "{\"joints\": {"); for (int j = 21; j < d->nj; j++) { nm(j, s); fprintf(f, "%s\"%s\": [%.1f, %.1f]", j > 21 ? ", " : "", s, d->x[j], d->y[j]); } fprintf(f, "}, \"beams\": ["); for (int i = 0; i < d->nb; i++) { nm(d->a[i], s); nm(d->b[i], t); fprintf(f, "%s[\"%s\", \"%s\", \"%s\"]", i ? ", " : "", s, t, MN[d->m[i]]); } fprintf(f, "]}\n"); }

int main(int c, char **v) {
  FILE *f = fopen(v[2], "r"); if (!f) return 2; if (fscanf(f, "%lf %lf %lf %lf %lf %d", &budget, &sinkmax, &loco, &car, &low, &walls) != 6) return 2;
  for (int i = 0; i < 4; i++) if (fscanf(f, "%lf %lf %lf %lf %lf %lf", &mat[i].price, &mat[i].weight, &mat[i].pull, &mat[i].push, &mat[i].buckle, &mat[i].stiff) != 6) return 2;
  fclose(f); Br *b = malloc(sizeof(Br));
  if (!strcmp(v[1], "eval")) { for (int q = 3; q < c; q++) { Des d; f = fopen(v[q], "r"); int own; if (fscanf(f, "%d %d", &own, &d.nb) != 2) return 3; for (int j = 0; j < 21; j++) { d.x[j] = GX[j]; d.y[j] = GY[j]; } d.nj = 21 + own; for (int j = 21; j < d.nj; j++) if (fscanf(f, "%lf %lf", &d.x[j], &d.y[j]) != 2) return 3; for (int i = 0; i < d.nb; i++) if (fscanf(f, "%d %d %d", &d.a[i], &d.b[i], &d.m[i]) != 3) return 3; fclose(f);
      if (!build(&d, b)) { printf("loose\n"); continue; } printf("%d\n", (int)lround(run(b, 1))); } return 0; }
  rs = 88172645463325252ULL ^ (atoll(v[4]) * 0x9E3779B97F4A7C15ULL); for (int i = 0; i < 20; i++) U(); double secs = atof(v[5]); start(&(Des){0}, "x"); side = 0; use_walls = use_banks = 1;
  static Des cur, next, best, full; start(&cur, v[3]); if (c > 6) for (int i = 0; i < 3; i++) use_mat[i] = strchr(v[6], "wsc"[i]) != NULL; if (!use_mat[0]) for (int i = 0; i < cur.nb; i++) if (cur.m[i] == 0) cur.m[i] = 1; if (!use_mat[1]) for (int i = 0; i < cur.nb; i++) if (cur.m[i] == 1) cur.m[i] = 0;
  double craw = 0, cover = 0, es = -1e9, bs = -1e9, T0 = 4, T1 = .1; struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0); long it = 0, calc = 0; double el = 0; double volg = 0; int spoor = getenv("SPOOR") != NULL;      // calc: bridges whose forces were really calculated
  if (getenv("SHOW")) { int l = legal(&cur), e = expand(&cur, &full), bb = e ? build(&full, b) : -1; fprintf(stderr, "start %s: legal %d expand %d build %d cost %.0f score %.2f first break %d of 12+%d\n", v[3], l, e, bb, cost(&full), bb == 1 ? run(b, 0) : -1, firstbreak, full.nb); json(&full, stdout); return 0; }
  while (1) { if (it % 50 == 0) { clock_gettime(CLOCK_MONOTONIC, &t1); el = (t1.tv_sec - t0.tv_sec + (t1.tv_nsec - t0.tv_nsec) * 1e-9) / secs; if (el >= 1) break; }
    double T = T0 * pow(T1 / T0, el), sc = -1e9; next = cur; if (it++) { int r = 1 + (U() < .3) + (U() < .1); while (r--) mutate(&next, 1 - el); }
    if (!legal(&next) || !expand(&next, &full)) continue; double over = cost(&full) - budget; if (!build(&full, b)) continue;
    calc++; double raw = run(b, 0), pen = .5 + 3 * el; if (!(raw > -1 && raw < 1e5)) continue; sc = raw - (over > 0 ? over * pen : 0); if (es > -1e8) es = craw - (cover > 0 ? cover * pen : 0);
    if (sc > es || U() < exp((sc - es) / T)) { cur = next; es = sc; craw = raw; cover = over; if (over <= 0 && el > .5 && sc > bs) { bs = sc; best = cur; } }
    if (spoor && el >= volg) { volg = el * 1.1 > 2e-5 ? el * 1.1 : 2e-5; if (expand(&cur, &full)) { fprintf(stderr, "@ %.6f %.1f %ld ", el, es, calc); json(&full, stderr); fprintf(stderr, "\n"); } }      /* SPOOR=1: writes down the design of this moment, each time after a tenth more time, for the film. It does not touch the search: no random number, no choice */
    if (getenv("TRACE") && it % 4000 == 0) fprintf(stderr, "%.2f it %ld es %.1f sc %.1f over %.0f nj %d nb %d best %.1f\n", el, it, es, sc, over, cur.nj - 21, cur.nb, bs);
    if (el > .5 && it % 20000 == 0 && bs > -1e8 && U() < .5) { cur = best; es = craw = bs; cover = 0; } }
  if (bs < -1e8) { printf("nothing\n"); return 1; }
  expand(&best, &full); build(&full, b); printf("%.1f %.1f %d %d %ld ", run(b, 1), cost(&full), full.nj - 21, full.nb, calc); json(&full, stdout); return 0;
}
