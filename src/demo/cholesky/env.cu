#include <cblas.h>
#include <lapacke.h>

#include <cublas_v2.h>
#include <cusolverDn.h>
#include <cuda_runtime.h>

#include "env_abi.h"

namespace {

const double ONE = 1.0, NEG_ONE = -1.0;
const double* nullptr_alpha() { return &ONE; }

uint32_t tile_dim(const uint64_t* len) {
  uint32_t t = 1;
  while ((uint64_t)t * t * 8 < len[0])
    t++;
  return t;
}

/* ---- CPU impl ---- */

void k_potrf(void* const* v, const uint64_t* len, uint16_t _) {
  double*  A = (double*)v[0];
  uint32_t n = tile_dim(len);

  LAPACKE_dpotrf(LAPACK_ROW_MAJOR, 'L', n, A, n);
}

void k_trsm(void* const* v, const uint64_t* len, uint16_t) {
  const double* D = (const double*)v[0];
  double* A = (double*)v[1];
  uint32_t n = tile_dim(len);

  cblas_dtrsm(CblasRowMajor, CblasRight, CblasLower, CblasTrans, CblasNonUnit,
              n, n, 1.0, D, n, A, n);
}

void k_syrk(void* const* v, const uint64_t* len, uint16_t) {
  const double* Ak = (const double*)v[0];
  double* A = (double*)v[1];
  uint32_t n = tile_dim(len);

  cblas_dsyrk(CblasRowMajor, CblasLower, CblasNoTrans,
              n, n, -1.0, Ak, n, 1.0, A, n);
}

void k_gemm(void* const* v, const uint64_t* len, uint16_t) {
  const double* Am = (const double*)v[0];
  const double* An = (const double*)v[1];
  double* A = (double*)v[2];
  uint32_t n = tile_dim(len);

  cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasTrans, n, n, n,
              -1.0, Am, n, An, n, 1.0, A, n);
}

/* ---- CUDA impl ---- */
// NOTE: since cuBLAS/cuSolver uses column-major format...
//  > lower triangular ops => upper triangular equivalent

cublasHandle_t blas_handle() {
  static cublasHandle_t h = nullptr;
  if (!h) {
    cublasCreate(&h);
  }
  return h;
}

cusolverDnHandle_t solver_handle() {
  static cusolverDnHandle_t h = nullptr;
  if (!h) {
    cusolverDnCreate(&h);
  }
  return h;
}

void k_cu_potrf(void* const* v, const uint64_t* len, uint16_t) {
  double* A = (double*)v[0];
  int n = (int)tile_dim(len);

  static double* ws = nullptr;
  static int lwork = 0;
  static int* dev_info = nullptr;
  if (!dev_info)
    cudaMalloc(&dev_info, sizeof(int));

  cusolverDnHandle_t h = solver_handle();
  int need = 0;
  cusolverDnDpotrf_bufferSize(h, CUBLAS_FILL_MODE_UPPER, n, A, n, &need);
  if (need > lwork) {
    if (ws) cudaFree(ws);
    cudaMalloc(&ws, (size_t)need * sizeof(double));
    lwork = need;
  }
  cusolverDnDpotrf(h, CUBLAS_FILL_MODE_UPPER, n, A, n, ws, lwork, dev_info);
}

void k_cu_trsm(void* const* v, const uint64_t* len, uint16_t) {
  const double* D = (const double*)v[0];
  double* A = (double*)v[1];
  int n = (int)tile_dim(len);

  cublasDtrsm(blas_handle(), CUBLAS_SIDE_LEFT, CUBLAS_FILL_MODE_UPPER,
              CUBLAS_OP_N, CUBLAS_DIAG_NON_UNIT,
              n, n, nullptr_alpha(), D, n, A, n);
}

void k_cu_syrk(void* const* v, const uint64_t* len, uint16_t) {
  const double* Ak = (const double*)v[0];
  double* A = (double*)v[1];
  int n = (int)tile_dim(len);

  cublasDsyrk(blas_handle(), CUBLAS_FILL_MODE_UPPER, CUBLAS_OP_T,
              n, n, &NEG_ONE, Ak, n, &ONE, A, n);
}

void k_cu_gemm(void* const* v, const uint64_t* len, uint16_t) {
  const double* Am = (const double*)v[0];
  const double* An = (const double*)v[1];
  double* A = (double*)v[2];
  int n = (int)tile_dim(len);

  cublasDgemm(blas_handle(), CUBLAS_OP_T, CUBLAS_OP_N, n, n, n,
              &NEG_ONE, An, n, Am, n, &ONE, A, n);
}

} // namespace

extern "C" const uint32_t env_kernel_count = 8;
extern "C" const EnvKernelMeta env_kernel_table[] = {
  { "potrf",    k_potrf   },    // 0
  { "trsm",     k_trsm    },    // 1
  { "syrk",     k_syrk    },    // 2
  { "gemm",     k_gemm    },    // 3
  { "cu_potrf", k_cu_potrf },   // 4
  { "cu_trsm",  k_cu_trsm  },   // 5
  { "cu_syrk",  k_cu_syrk  },   // 6
  { "cu_gemm",  k_cu_gemm  },   // 7
};
