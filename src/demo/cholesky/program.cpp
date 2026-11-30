#include "api.h"
#include "client/client.h"

// Lower-triangular tile id: A(i,j), j <= i
static inline BlockID& tile(std::vector<BlockID>& t, int nt, int i, int j) {
  return t[i * (i + 1) / 2 + j];
}

void chol_demo(Client& c, int nt = 6, int tb_size = 128) {
  // env resolved through the nix closure (NixEnvSource): the package
  // carries openblas, so lib/env.so dlopens with its BLAS intact
  EnvID env = c.declare_env("./result");

  int n_tiles = nt * (nt + 1) / 2;
  ALLOC_BLOCK_ARRAY(c, A, n_tiles, (uint64_t)tb_size * tb_size * 8);

  // toy SPD-ish init from the client: dominant diagonal tiles.
  // (Demo scaffolding only; a correctness harness is its own program.)
  for (int i = 0; i < nt; i++)
    for (int j = 0; j <= i; j++) {
      double* d = BLOCK_PTR(c, double, tile(A, nt, i, j));
      for (int r = 0; r < tb_size; r++)
        for (int col = 0; col < tb_size; col++) {
          int gr = i * tb_size + r, gc = j * tb_size + col;
          d[r * tb_size + col] =
              (gr == gc) ? 1.0 + nt        // global diagonal
                         : 1.0 / (1 + ((gr - gc) * (gr - gc)));
        }
    }

  // --- the algorithm, verbatim from the textbook ---
  for (int k = 0; k < nt; k++) {
    SUBMIT(c, env, 0 /*potrf*/,           MUT(tile(A, nt, k, k)));
    for (int i = k + 1; i < nt; i++) {
      SUBMIT(c, env, 1 /*trsm*/,          MUT(tile(A, nt, i, k)),
                                          REF(tile(A, nt, k, k)));
      SUBMIT(c, env, 2 /*syrk*/,          REF(tile(A, nt, i, k)),
                                          MUT(tile(A, nt, i, i)));
      for (int j = k + 1; j < i; j++)
        SUBMIT(c, env, 3 /*gemm*/,        REF(tile(A, nt, i, k)),
                                          REF(tile(A, nt, j, k)),
                                          MUT(tile(A, nt, i, j)));
    }
  }
}
