#include <cstdint>

#include "api.h"
#include "client/client.h"
#include "common.h"

enum kernels : uint8_t {
  POTRF, TRSM, SYRK, GEMM,                  // cpu:    0..3
  CU_POTRF = 4, CU_TRSM, CU_SYRK, CU_GEMM   // device: 4..7
};

// Lower-triangular: A(i,j), j <= i
static inline BlockID& tile(std::vector<BlockID>& t, int nt, int i, int j) {
  return t[i * (i + 1) / 2 + j];
}

static void init_tile(double* d, int nt, int tb, int i, int j) {
  for (int r = 0; r < tb; r++) {
    for (int col = 0; col < tb; col++) {
      const int gr = i * tb + r;      // global row
      const int gc = j * tb + col;    // global col
      const int dg = gr - gc;
      d[r * tb + col] =
          (gr == gc) ? 1.0 + nt
                     : 1.0 / (1 + dg * dg);
    }
  }
}

void chol_demo(Client& c, int NT = 6, int TB = 128) {
  EnvID env = c.declare_env("./result"); /* env via nix-store pkg */

  int n_blocks = NT * (NT + 1) / 2;
  ALLOC_BLOCK_ARRAY(c, A, n_blocks, (uint64_t)TB * TB * 8);

  // -- init block-tile --
  for (int i = 0; i < NT; i++) {
    for (int j = 0; j <= i; j++) {
      init_tile(BLOCK_PTR(c, double, tile(A, NT, i, j)),
                NT, TB, i, j);
    }
  }

  // -- algorithm from thibault hdr
  for (int k = 0; k < NT; k++) {
    SUBMIT(c, { env, env },
      { POTRF, CU_POTRF }, {
        MUT(tile(A, NT, k, k))
    });

    for (int m = k + 1; m < NT; m++) {
      SUBMIT(c, { env, env },
        { TRSM, CU_TRSM }, {
          REF(tile(A, NT, k, k)),
          MUT(tile(A, NT, m, k))
      });
    }

    for (int n = k + 1; n < NT; n++) {
      SUBMIT(c, { env, env },
        { SYRK, CU_SYRK }, {
          REF(tile(A, NT, n, k)),
          MUT(tile(A, NT, n, n))
      });

      for (int m = n + 1; m < NT; m++) {
        SUBMIT(c, { env, env },
          { GEMM, CU_GEMM }, {
            REF(tile(A, NT, m, k)),
            REF(tile(A, NT, n, k)),
            MUT(tile(A, NT, m, n))
        });
      }
    }
  }
}
