#include <cstdint>

#include "memory_coherence.h"

namespace {

// process-local:
// NOTE: for now legacy stream (single-stream) behavior
// cudaStream_t stream = nullptr;
uint64_t lru_tick[MAX_BLOCKS];
uint64_t tick = 0;

void push_transfer_rec(ArenaHeader* ah, TraceKind kind,
                       uint64_t t0, uint64_t t1) {
  TaskTrace tr{};
  tr.id = 0;
  tr.kind = kind;
  tr.enqueue_ts = tr.pop_ts = tr.start_ts = t0;
  tr.end_ts = t1;
  tr.status = 0;
  ah->completion_ring.push(tr);
}

void* cuda_malloc_or_null(uint64_t size) {
  void* p = nullptr;
  if (cudaMalloc(&p, size) != cudaSuccess) {
    cudaGetLastError();
    return nullptr;
  }
  return p;
}

bool in_deps(const TaskSpec& cur, BlockID id) {
  for (int i = 0; i < cur.n_depends; i++)
    if (cur.dependencies[i].id == id)
      return true;
  return false;
}

// host -> device; NOTE: seperate from residency tracking logic
void transfer_h2d(ArenaHeader* ah, BlockID id) {
  const uint64_t size = ah->blocks[id].size;
  uint64_t t0 = now_ns();
  cudaMemcpyAsync((void*)ah->dev_ptr[id],
                  (uint8_t*)ah + ah->blocks[id].offset,
                  size, cudaMemcpyHostToDevice, cuda_stream());
  cudaStreamSynchronize(cuda_stream());
  push_transfer_rec(ah, TRACE_H2D_TRANSFER, t0, now_ns());
}

// device -> host; NOTE: seperate from residency tracking logic
void transfer_d2h(ArenaHeader* ah, BlockID id) {
  const uint64_t size = ah->blocks[id].size;
  uint64_t t0 = now_ns();
  cudaMemcpyAsync((uint8_t*)ah + ah->blocks[id].offset,
                  (void*)ah->dev_ptr[id], size,
                  cudaMemcpyDeviceToHost, cuda_stream());
  cudaStreamSynchronize(cuda_stream());
  push_transfer_rec(ah, TRACE_D2H_TRANSFER, t0, now_ns());
}

bool evict_one(ArenaHeader* ah, const TaskSpec& cur) {
  BlockID victim = INVALID_BLOCK;
  uint64_t oldest = UINT64_MAX;

  for (BlockID id = 0; id < ah->n_blocks; id++) {
    if (!ah->dev_ptr[id])
      continue;
    if (in_deps(cur, id))
      continue;
    uint64_t key =
      ah->resident[id][MEM_DEV] == RES_I ? 0 : lru_tick[id];
    if (key < oldest) { oldest = key; victim = id; }
  }
  if (victim == INVALID_BLOCK) return false;

  PoolResidency& h = ah->resident[victim][MEM_HOST];
  PoolResidency& d = ah->resident[victim][MEM_DEV];

  if (d == RES_M) {
    transfer_d2h(ah, victim);
    h = RES_M;
  }
  cudaFree((void*)ah->dev_ptr[victim]);
  ah->dev_ptr[victim] = 0;
  d = RES_I;
  return true;
}

void* dev_alloc(ArenaHeader* ah, const TaskSpec& cur, uint64_t size) {
  while (true) {
    void* p = cuda_malloc_or_null(size);
    if (p)
      return p;
    if (!evict_one(ah, cur))
      return nullptr;
  }
}

} // namespace

bool cuda_dev_init(int device) {
  if (cudaSetDevice(device) != cudaSuccess)
    return false;
  cudaFree(0);
  return true;
}

cudaStream_t cuda_stream() {
  // NOTE: default (legacy) stream
  return NULL;
}

bool acquire_block_h2d(ArenaHeader* ah, const TaskSpec& cur,
                 BlockID id, AccessMode mode) {
  PoolResidency& h = ah->resident[id][MEM_HOST];
  PoolResidency& d = ah->resident[id][MEM_DEV];

  if (!ah->dev_ptr[id]) {
    // add to device cache
    void* p = dev_alloc(ah, cur, ah->blocks[id].size);
    if (!p)
      return false;
    ah->dev_ptr[id] = (uint64_t)p;
  }

  if (mode == Ref) {
    if (d == RES_I) {
      transfer_h2d(ah, id);
      h = RES_S;
      d = RES_S;
    }
  } else /* mode == Mut */ {
    if (d != RES_M) {
      if (d == RES_I)
        // NOTE: future write-only access would skip transfer here
        transfer_h2d(ah, id);
      d = RES_M;
      h = RES_I;
    }
  }

  lru_tick[id] = ++tick;
  return true;
}

void writeback_block_d2h(ArenaHeader* ah, BlockID id) {
  PoolResidency& h = ah->resident[id][MEM_HOST];
  PoolResidency& d = ah->resident[id][MEM_DEV];

  if (d != RES_M)
    return;

  transfer_d2h(ah, id);
  h = RES_M;
  d = RES_S;
}
