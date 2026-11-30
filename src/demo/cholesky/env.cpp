#include <cblas.h>
#include <lapacke.h>

#include "env_abi.h"

namespace {

uint32_t tile_dim(const uint64_t* len) {
  // block size = dim * dim * 8
  uint32_t t = 1;
  while ((uint64_t)t * t * 8 < len[0])
    t++;
  return t;
}

// potrf:
//      MUT[0]: (f64*) A(k,k)
//        -> MUT[0]: (f64*) A(k,k)
void k_potrf(void* const* v, const uint64_t* len, uint16_t _) {
  double*  A = (double*)v[0];
  uint32_t n = tile_dim(len);

  LAPACKE_dpotrf(LAPACK_ROW_MAJOR, 'L', n, A, n);
}

// trsm:
//      REF[0]: (f64*) A(k,k)
//        -> MUT[1]: (f64*) A(m,k)
void k_trsm(void* const* v, const uint64_t* len, uint16_t _) {
  const double* D = (const double*)v[0];
  double* A = (double*)v[1];
  uint32_t n = tile_dim(len);

  cblas_dtrsm(CblasRowMajor, CblasRight, CblasLower, CblasTrans, CblasNonUnit,
              n, n, 1.0, D, n, A, n);
}

// syrk:
//      REF[0]: (f64*) A(n,k)
//        -> MUT[1]: (f64*) A(n,n)
void k_syrk(void* const* v, const uint64_t* len, uint16_t _) {
  const double* Ak = (const double*)v[0];
  double* A = (double*)v[1];
  uint32_t n = tile_dim(len);

  cblas_dsyrk(CblasRowMajor, CblasLower, CblasNoTrans,
              n, n, -1.0, Ak, n, 1.0, A, n);
}

// gemm:
//      REF[0]: (f64*) A(m,k), REF[1]: (f64*) A(n,k)
//        -> MUT[2]: (f64*) A(m,n)
void k_gemm(void* const* v, const uint64_t* len, uint16_t _) {
  const double* Am = (const double*)v[0];
  const double* An = (const double*)v[1];
  double* A = (double*)v[2];
  uint32_t n = tile_dim(len);

  cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasTrans, n, n, n,
              -1.0, Am, n, An, n, 1.0, A, n);
}

} // namespace

extern "C" const uint32_t env_kernel_count = 4;
extern "C" const EnvKernelMeta env_kernel_table[] = {
  { "potrf", k_potrf },    // 0
  { "trsm",  k_trsm  },    // 1
  { "syrk",  k_syrk  },    // 2
  { "gemm",  k_gemm  },    // 3
};
