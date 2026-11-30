#include "env_abi.h"

#include <cstdint>

namespace {

// init:
//      REF[0]: (f64) param -> MUT[1]: (f64) dst
void k_init(void* const* v, const uint64_t*, uint16_t) {
  const double* param = (const double*)v[0];
  double* dst = (double*)v[1];

  *dst = *param;
}

// psum:
//      REF[0]: (f64*) src -> MUT[1]: (f64) partial
void k_psum(void* const* v, const uint64_t* len, uint16_t _) {
  double* src = (double*)v[0];
  double* partial = (double*)v[1];

  double s = 0;
  for (uint64_t i = 0; i < len[0] / 8; i++)
    s += src[i];

  *partial = s;
}

// total:
//      REF[0..n-1]: (f64) inps -> MUT[n-1]: (f64) out
void k_total(void* const* v, const uint64_t*, uint16_t n) {
  double* out = (double*)v[n-1];

  double t = 0;
  for (uint16_t i = 0; i < n - 1; i++) {
    double* inp = (double*)v[i];
    t += *inp;
  }

  *out = t;
}

} // namespace

extern "C" const uint32_t env_kernel_count = 3;
extern "C" const EnvKernelMeta env_kernel_table[] = {
  { "init",  k_init  },    // 0
  { "psum",  k_psum  },    // 1
  { "total", k_total },    // 2
};
