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

// acc:
//      REF[0]: (f64) inc, MUT[1]: (f64) dst
//          -> MUT[1]: (f64) dst
void k_acc(void* const* v, const uint64_t*, uint16_t) {
  const double* inc = (const double*)v[0];
  double* dst = (double*)v[1];

  *dst += *inc;
}

// scale:
//      REF[0]: (f64) factor, MUT[1]: (f64) dst
//          -> MUT[1]: (f64) dst
void k_scale(void* const* v, const uint64_t*, uint16_t) {
  const double* factor = (const double*)v[0];
  double* dst = (double*)v[1];

  *dst *= *factor;
}

// combine:
//      REF[0]: (f64) left, REF[1]: (f64) right
//          -> MUT[2]: (f64) dst
void k_combine(void* const* v, const uint64_t*, uint16_t) {
  const double* left = (const double*)v[0];
  const double* right = (const double*)v[1];
  double* dst = (double*)v[2];

  *dst = *left + *right;
}

} // namespace

extern "C" const uint32_t env_kernel_count = 4;
extern "C" const EnvKernelMeta env_kernel_table[] = {
  { "init",    k_init    },   // 0
  { "acc",     k_acc     },   // 1
  { "scale",   k_scale   },   // 2
  { "combine", k_combine },   // 3
};
