#pragma once

#include <cuda_runtime.h>

#include "common.h"

bool cuda_dev_init(int device);
cudaStream_t cuda_stream();

bool acquire_block_dev(ArenaHeader* ah, const TaskSpec& cur,
                 BlockID id, AccessMode mode);

void writeback_block_dev(ArenaHeader* ah, BlockID id);

inline void acquire_block_host(ArenaHeader* ah, BlockID id, AccessMode mode) {
  PoolResidency& h = ah->resident[id][MEM_HOST];
  PoolResidency& d = ah->resident[id][MEM_DEV];

  if (mode == Mut) {
    h = RES_M;
    d = RES_I;
  }
}
