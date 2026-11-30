#include <cstdint>

#include "api.h"
#include "client/client.h"

enum kernels : uint8_t { INIT, PSUM, TOTAL };

void red_demo(Client& c, size_t n_cells = 2, size_t cell_size = 4096) {
  EnvID env = c.declare_env("./demo/reduce/red.so");

  ALLOC_BLOCK_ARRAY(c, init, n_cells, sizeof(double) /* scalar */);
  ALLOC_BLOCK_ARRAY(c, A,    n_cells, (uint64_t)cell_size * 8);
  ALLOC_BLOCK_ARRAY(c, P,    n_cells, 8 /* scalar */);
  ALLOC_BLOCK      (c, out,  /* 1 */  8 /* scalar */);

  // prefill all cells to 1.0
  for (size_t i = 0; i < n_cells; i++) {
    double* x = BLOCK_PTR(c, double, init[i]);
    *x = 1.0;
    SUBMIT(c, env,
      INIT,
        REF(init[i]),
        MUT(A[i])
    );
  }

  // partial cell inside each chunk
  for (size_t i = 0; i < n_cells; i++) {
    SUBMIT(c, env,
      PSUM,
        REF(A[i]),
        MUT(P[i])
    );
  }

  std::vector<Depend> deps;
  for (size_t i = 0; i < n_cells; i++)
    deps.push_back(REF(P[i]));
  deps.push_back(MUT(out));
  SUBMIT(c, env,
    TOTAL,
      deps /* REF P[i], i \in [0, n_cells); MUT out */
  );
}
