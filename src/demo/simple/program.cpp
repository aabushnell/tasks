#include <cstdint>

#include "api.h"
#include "client/client.h"
#include "common.h"

enum kernels : uint8_t { INIT, ACC, SCALE, COMBINE };

void simple_demo(Client& c, double a_arg, double b_arg, double k_arg) {
  EnvID env = c.declare_env("./demo/simple/simple.so");

  // argument vars
  ALLOC_BLOCK(c, a_init, 8);
  ALLOC_BLOCK(c, b_init, 8);
  ALLOC_BLOCK(c, k, 8);
  *BLOCK_PTR(c, double, a_init) = a_arg;
  *BLOCK_PTR(c, double, b_init) = b_arg;
  *BLOCK_PTR(c, double, k)  = k_arg;

  ALLOC_BLOCK(c, a, 8);
  ALLOC_BLOCK(c, b, 8);
  ALLOC_BLOCK(c, x, 8);
  *BLOCK_PTR(c, double, x) = 1.0;
  ALLOC_BLOCK(c, y, 8);

  ALLOC_BLOCK(c, out, 8);

  // initialize: a <- a_init(1.0);
  SUBMIT(c, { env, INVALID_ENV },
    { INIT, INVALID_KERNEL }, {
      REF(a_init),
      MUT(a)
  });

  // initialize: b <- b_init(10.0);
  SUBMIT(c, { env, INVALID_ENV },
    { INIT, INVALID_KERNEL }, {
     REF(b_init),
     MUT(b)
  });

  // accumulate: x <- x(1.0) + a;
  SUBMIT(c, { env, INVALID_ENV },
    { ACC, INVALID_KERNEL }, {
      REF(a),
      MUT(x)
  });

  // scale: a <- a * k;
  SUBMIT(c, { env, INVALID_ENV },
    { SCALE, INVALID_KERNEL }, {
      REF(k),
      MUT(a)
  });

  // combine: y <- a + b;
  SUBMIT(c, { env, INVALID_ENV },
    { COMBINE, INVALID_KERNEL }, {
      REF(a),
      REF(b),
      MUT(y)
  });

  // combine: out <- x + y;
  SUBMIT(c, { env, INVALID_ENV },
    { COMBINE, INVALID_KERNEL }, {
      REF(x),
      REF(y),
      MUT(out)
  });
}
