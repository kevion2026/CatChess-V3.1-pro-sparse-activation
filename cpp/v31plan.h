#pragma once
// V3 pairwise long-plan head (PlanHeadV1) inference. Weights: v31plan_v3_weights.h (104,772 params, fp32).
// hc: 460->128 ReLU; plan: [hc128 | g162_std] (290) -> 128 -> 64 ReLU; 4 heads -> 400*tanh (D2,D4,D8,dM).
// g_raw162 = [geometry160, prior, phase] in the same lane order as the Python dataset (standardized here with MU_G/SD_G).
#include <cmath>
#if defined(__AVX2__) && defined(__FMA__)
#include <immintrin.h>
#endif
#include "v31plan_v3_weights.h"

namespace v31plan {
static inline float dotf(const float* w, const float* x, int n) {
  float s = 0.f;
  int i = 0;
#if defined(__AVX2__) && defined(__FMA__)
  __m256 sum0 = _mm256_setzero_ps(), sum1 = sum0, sum2 = sum0, sum3 = sum0;
  for (; i + 32 <= n; i += 32) {
    sum0 = _mm256_fmadd_ps(_mm256_loadu_ps(w + i), _mm256_loadu_ps(x + i), sum0);
    sum1 = _mm256_fmadd_ps(_mm256_loadu_ps(w + i + 8), _mm256_loadu_ps(x + i + 8), sum1);
    sum2 = _mm256_fmadd_ps(_mm256_loadu_ps(w + i + 16), _mm256_loadu_ps(x + i + 16), sum2);
    sum3 = _mm256_fmadd_ps(_mm256_loadu_ps(w + i + 24), _mm256_loadu_ps(x + i + 24), sum3);
  }
  __m256 sum = _mm256_add_ps(_mm256_add_ps(sum0, sum1), _mm256_add_ps(sum2, sum3));
  for (; i + 8 <= n; i += 8)
    sum = _mm256_fmadd_ps(_mm256_loadu_ps(w + i), _mm256_loadu_ps(x + i), sum);
  alignas(32) float lanes[8];
  _mm256_store_ps(lanes, sum);
  for (float lane : lanes) s += lane;
#endif
  for (; i < n; ++i) s += w[i] * x[i];
  return s;
}

// h_s: 460-dim static hidden (clamp(sum,0,8)^2/4). g_raw: 162-dim raw [geometry160, prior, phase]. out: D2,D4,D8,DM in cp.
static inline void eval(const float* h_s, const float* g_raw, float out[4]) {
  float hc[128];
  for (int k = 0; k < 128; ++k) {
    float v = HC_B[k] + dotf(HC_W[k], h_s, 460);
    hc[k] = v > 0.f ? v : 0.f;
  }
  float p[290];
  for (int i = 0; i < 128; ++i) p[i] = hc[i];
  for (int i = 0; i < 162; ++i) p[128 + i] = (g_raw[i] - MU_G[i]) / SD_G[i];
  float a[128];
  for (int k = 0; k < 128; ++k) {
    float v = P0_B[k] + dotf(P0_W[k], p, 290);
    a[k] = v > 0.f ? v : 0.f;
  }
  float b[64];
  for (int k = 0; k < 64; ++k) {
    float v = P2_B[k] + dotf(P2_W[k], a, 128);
    b[k] = v > 0.f ? v : 0.f;
  }
  out[0] = 400.f * std::tanh(dotf(H0_W[0], b, 64) + H0_B[0]);
  out[1] = 400.f * std::tanh(dotf(H1_W[0], b, 64) + H1_B[0]);
  out[2] = 400.f * std::tanh(dotf(H2_W[0], b, 64) + H2_B[0]);
  out[3] = 400.f * std::tanh(dotf(H3_W[0], b, 64) + H3_B[0]);
}
}  // namespace v31plan
