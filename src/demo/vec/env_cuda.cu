#include <cstdint>
#include <cstring>

#include <cuda_runtime.h>

#include "env_abi.h"

namespace {

// ## kernels:

__global__ void d_fill(const double* val, double* dst, size_t n) {
  size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
  if (i < n)
    dst[i] = *val;
}

__global__ void d_inc(double* cell, size_t n) {
  size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
  if (i < n)
    cell[i] += 1.0;
}

__global__ void d_copy(const double* src, double* dst, size_t n) {
  size_t i = blockIdx.x * (size_t)blockDim.x + threadIdx.x;
  if (i < n)
    dst[i] = src[i];
}

// ## helpers:

constexpr int TPB = 256;
inline unsigned grid_for(size_t n) {
  return (unsigned)((n + TPB - 1) / TPB);
}

// ## kernel wrappers:

// fill:
//      REF[0]: (f64) val -> MUT[1]: (f64*) dst
void k_fill(void* const* v, const uint64_t* len, uint16_t _) {
  const double* val = (const double*)v[0];
  double* dst = (double*)v[1];

  size_t n = len[1] / 8;
  d_fill<<<grid_for(n), TPB>>>(val, dst, n);
}

// inc:
//      MUT[0]: (f64*) cell -> MUT[0]: (f64*) cell
void k_inc(void* const* v, const uint64_t* len, uint16_t _) {
  double* cell = (double*)v[0];

  size_t n = len[0] / 8;
  d_inc<<<grid_for(n), TPB>>>(cell, n);
}

// copy:
//      REF[0]: (f64*) src -> MUT[1]: (f64*) dst
void k_copy(void* const* v, const uint64_t* len, uint16_t _) {
  const double* src = (const double*)v[0];
  double* dst = (double*)v[1];

  size_t n = (len[0] < len[1] ? len[0] : len[1]) / 8;
  d_copy<<<grid_for(n), TPB>>>(src, dst, n);
}

} // namespace

extern "C" const uint32_t env_kernel_count = 3;
extern "C" const EnvKernelMeta env_kernel_table[] = {
  { "fill", k_fill },      // 0
  { "inc",  k_inc  },      // 1
  { "copy", k_copy },      // 2
};
