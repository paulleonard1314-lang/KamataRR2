// Looks for the gaps that rocks.py opened in a course's scenery: draws it from the road as it was and as it is (nothing but depths), and finds the patches of sky shut in by scenery that were scenery before.
// Usage: rocks <scene before> <scene after> <nodes from one view to the next>
// Prints a line a view with gaps, `hole <pixels>` and places (x y z, metres) of what covered them.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using namespace std;
const int W = 480, H = 270, LEAST = 3;
struct Scene {
  int nn, nt, nl;
  vector<float> P;
  vector<float> T;
  vector<int> blk;
  vector<vector<int>> L;
};
void take(void* to, size_t bytes, FILE* h) {
  if (fread(to, 1, bytes, h) != bytes) {
    fprintf(stderr, "rocks: a scene ends early\n");
    exit(1);
  }
}
Scene readScene(const char* f) {
  Scene s;
  FILE* h = fopen(f, "rb");
  if (h == nullptr) {
    perror(f);
    exit(1);
  }
  int a[4];
  take(a, 16, h);
  s.nn = a[0];
  s.nt = a[1];
  s.nl = a[2];
  int nb = a[3];
  s.P.resize(s.nn * 3);
  take(s.P.data(), 4 * (s.nn * 3), h);
  s.T.resize(9l * s.nt);
  take(s.T.data(), 4 * (9l * s.nt), h);
  s.blk.resize(nb + 1);
  take(s.blk.data(), 4 * (nb + 1), h);
  s.L.resize(s.nl);
  for (auto& l : s.L) {
    int n;
    take(&n, 4, h);
    l.resize(n);
    take(l.data(), 4 * n, h);
  }
  fclose(h);
  return s;
}
void draw(const Scene& s, int node, float turn, vector<float>& z) {
  z.assign(W * H, 0);
  const float *p = &s.P[3 * node], *q = &s.P[3 * ((node + s.nn - 12) % s.nn)];
  float dx = q[0] - p[0], dz = q[2] - p[2], l = hypot(dx, dz);
  dx /= l;
  dz /= l;
  float c = cos(turn), sn = sin(turn), fx = dx * c - dz * sn, fz = dx * sn + dz * c, rx = -fz, rz = fx;
  float ex = p[0], ey = p[1] - 2.2f, ez = p[2];
  float pitch = (q[1] - p[1]) / l * 0.7f;
  float f = W * 0.6f;
  for (int b : s.L[min(node / 20, s.nl - 1)])
    for (long t = s.blk[b]; t < s.blk[b + 1]; ++t) {
      float v[3][3];
      for (int k = 0; k < 3; k++) {
        float x = s.T[9 * t + 3 * k] - ex, y = s.T[9 * t + 3 * k + 1] - ey, w = s.T[9 * t + 3 * k + 2] - ez;
        v[k][0] = x * rx + w * rz;
        v[k][2] = x * fx + w * fz;
        v[k][1] = y - pitch * v[k][2];
      }
      float o[4][3];
      int n = 0;
      const float N = .3f;
      for (int k = 0; k < 3; k++) {
        float *a = v[k], *d = v[(k + 1) % 3];
        if (a[2] > N) memcpy(o[n++], a, 12);
        if ((a[2] > N) != (d[2] > N)) {
          float u = (N - a[2]) / (d[2] - a[2]);
          for (int m = 0; m < 3; m++) o[n][m] = a[m] + u * (d[m] - a[m]);
          n++;
        }
      }
      if (n < 3) continue;
      float X[4], Y[4], Z[4];
      for (int k = 0; k < n; k++) {
        Z[k] = 1 / o[k][2];
        X[k] = W / 2 + f * o[k][0] * Z[k];
        Y[k] = H * .55f + f * o[k][1] * Z[k];
      }
      for (int k = 1; k + 1 < n; k++) {
        float x0 = X[0], y0 = Y[0], x1 = X[k], y1 = Y[k], x2 = X[k + 1], y2 = Y[k + 1];
        float ar = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
        if (fabs(ar) < 1e-6) continue;
        int xa = max(0.f, floor(min({x0, x1, x2}))), xb = min(W - 1.f, ceil(max({x0, x1, x2}))), ya = max(0.f, floor(min({y0, y1, y2}))), yb = min(H - 1.f, ceil(max({y0, y1, y2})));
        for (int y = ya; y <= yb; y++)
          for (int x = xa; x <= xb; x++) {
            float px = x + .5f, py = y + .5f;
            float w1 = ((px - x0) * (y2 - y0) - (x2 - x0) * (py - y0)) / ar, w2 = ((x1 - x0) * (py - y0) - (px - x0) * (y1 - y0)) / ar;
            if (w1 < -1e-4 || w2 < -1e-4 || w1 + w2 > 1.0001) continue;
            float zz = Z[0] + w1 * (Z[k] - Z[0]) + w2 * (Z[k + 1] - Z[0]);
            if (zz > z[y * W + x]) z[y * W + x] = zz;
          }
      }
    }
}
int main(int c, char** v) {
  if (c != 4) return 1;
  const Scene a = readScene(v[1]), b = readScene(v[2]);
  int step = atoi(v[3]);
  float turns[3] = {0, .6f, -.6f};
  atomic<int> next{0};
  mutex m;
  auto go = [&] {
    vector<float> A, B;
    for (int j; (j = next++) < a.nn / step * 3;) {
      int node = j / 3 * step;
      draw(a, node, turns[j % 3], A);
      draw(b, node, turns[j % 3], B);
      // the patches of sky that do not reach the top of the picture, and were mostly scenery
      vector<char> d(W * H, 0);
      string line;
      int holes = 0;
      const float *p = &a.P[3 * node], *q = &a.P[3 * ((node + a.nn - 12) % a.nn)];
      float dx = q[0] - p[0], dz = q[2] - p[2], l = hypot(dx, dz), c = cos(turns[j % 3]), sn = sin(turns[j % 3]), fx = (dx * c - dz * sn) / l, fz = (dx * sn + dz * c) / l,
            pitch = (q[1] - p[1]) / l * 0.7f, f = W * 0.6f;
      for (int s = 0; s < W * H; s++) {
        if (B[s] != 0 || d[s]) continue;
        vector<int> patch{s};
        d[s] = 1;
        int was = 0;
        bool top = false;
        for (size_t i = 0; i < patch.size(); i++) {
          int r = patch[i], x = r % W, y = r / W;
          was += A[r] != 0;
          top |= y == 0;
          for (int k = 0; k < 4; k++) {
            int xx = x + (k == 0) - (k == 1), yy = y + (k == 2) - (k == 3);
            if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
            int o = yy * W + xx;
            if (B[o] == 0 && !d[o]) {
              d[o] = 1;
              patch.push_back(o);
            }
          }
        }
        if (top || was < LEAST || was <= 0.7 * patch.size()) continue;
        holes += was;
        int each = max<int>(1, patch.size() / 40), n = 0;
        for (int r : patch)
          if (A[r] != 0 && n++ % each == 0) {
            float w = 1 / A[r], u = (r % W + .5f - W / 2) / f * w, v = (r / W + .5f - H * .55f) / f * w + pitch * w;
            char t[96];
            snprintf(t, 96, " %.2f %.2f %.2f", p[0] + fx * w - fz * u, p[1] - 2.2f + v, p[2] + fz * w + fx * u);
            line += t;
          }
      }
      if (holes) {
        lock_guard g(m);
        printf("hole %d%s\n", holes, line.c_str());
      }
    }
  };
  vector<thread> t;
  for (unsigned i = 0; i < max(1u, thread::hardware_concurrency()); i++) t.emplace_back(go);
  for (auto& x : t) x.join();
}
