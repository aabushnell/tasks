#include "env_abi.h"

#include <cblas.h>
#include <lapacke.h>

// Tiles are TB x TB doubles, row-major, so both LAPACKE and CBLAS
// row-major entry points line up. TB comes from lengths[0].

namespace {

uint32_t tb(const uint64_t* len) {
  // block size = TB*TB*8 -- demo programs pass square tiles only
  uint32_t t = 1;
  while ((uint64_t)t * t * 8 < len[0]) t++;
  return t;
}

// potrf: MUT A(i,i)         A = chol(A), lower
void potrf(void* const* v, const uint64_t* len, uint16_t) {
  uint32_t n = tb(len);
  LAPACKE_dpotrf(LAPACK_ROW_MAJOR, 'L', n, (double*)v[0], n);
}

// trsm: MUT A(i,j) REF A(j,j)   A <- A * A(j,j)^-T
void trsm(void* const* v, const uint64_t* len, uint16_t) {
  uint32_t n = tb(len);
  cblas_dtrsm(CblasRowMajor, CblasRight, CblasLower, CblasTrans,
              CblasNonUnit, n, n, 1.0,
              (const double*)v[1], n, (double*)v[0], n);
}

// syrk: REF A(i,k) -> MUT A(i,i)   A <- A - A(i,k)A(i,k)^T
void syrk(void* const* v, const uint64_t* len, uint16_t) {
  uint32_t n = tb(len);
  cblas_dsyrk(CblasRowMajor, CblasLower, CblasNoTrans, n, n,
              -1.0, (const double*)v[0], n, 1.0, (double*)v[1], n);
}

// gemm: REF A(i,k) REF A(j,k) -> MUT A(i,j)
//       A(i,j) <- A(i,j) - A(i,k)A(j,k)^T
void gemm(void* const* v, const uint64_t* len, uint16_t) {
  uint32_t n = tb(len);
  cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasTrans, n, n, n,
              -1.0, (const double*)v[0], n, (const double*)v[1], n,
              1.0, (double*)v[2], n);
}

} // namespace

extern "C" {
const uint32_t env_kernel_count = 4;
const EnvKernelMeta env_kernel_table[] = {
  { "potrf", potrf },    // 0
  { "trsm",  trsm  },    // 1
  { "syrk",  syrk  },    // 2
  { "gemm",  gemm  },    // 3
};
}
