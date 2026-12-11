#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>

using TaskID    = uint64_t;
using BlockID   = uint32_t;
using KernelID  = uint32_t;
using EnvID     = uint32_t;
using UserID    = uint32_t;
using ExecID    = uint32_t;
using PoolID    = uint8_t;

enum Target : uint8_t {
  TARGET_CPU,
  TARGET_CUDA,
  N_TARGETS
};

constexpr size_t    ARENA_SIZE      = 1ull << 35; /* ~32GB */
constexpr size_t    DEV_ARENA_SIZE  = 1ull << 32; /* ~4GB */
constexpr size_t    DISP_CAP        = 1024;
constexpr size_t    CMPL_CAP        = 4096;
constexpr int       MAX_EXEC        = 16;
constexpr int       MAX_BLOCKS      = 64;
constexpr int       MAX_ENVS        = 32;
constexpr int       MAX_POOLS       = 2;
constexpr size_t    ENV_PATH_LEN    = 192;
constexpr uint16_t  INLINE_DEPS     = 24;

constexpr BlockID   INVALID_BLOCK   = UINT32_MAX;
constexpr KernelID  INVALID_KERNEL  = UINT32_MAX;
constexpr EnvID     INVALID_ENV     = UINT32_MAX;
constexpr ExecID    INVALID_EXEC    = UINT32_MAX;

inline uint64_t now_ns() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

enum AccessMode : uint8_t { Ref, Mut };

struct Depend {
  BlockID id;
  AccessMode mode;
};

struct TaskSpec {
  TaskID    id;
  UserID    user;
  uint64_t  enqueue_ts;
  bool      is_compute = true;

  EnvID     env[N_TARGETS];
  KernelID  kernel[N_TARGETS];

  uint16_t  n_depends;
  Depend    dependencies[INLINE_DEPS];
};

inline bool valid_target(const TaskSpec& t, Target trg) {
  return t.env[trg] != INVALID_ENV;
}

// NOTE: currently unused
enum SubmissionType : uint8_t { S_Alloc, S_Declare, S_Submit };

struct Submission {
  SubmissionType type;
  uint32_t reply_slot;
  union {
    struct {
      uint64_t size;
    } alloc;
    struct {
      char ref[ENV_PATH_LEN];
    } env_ref;
    TaskSpec task;
  };
};
// end-NOTE:

enum TraceKind : uint32_t {
  TRACE_KERNEL_EXEC   = 0,
  // auxiliary tasks
  TRACE_H2D_TRANSFER  = 1,
  TRACE_D2H_TRANSFER  = 2,
};

struct TaskTrace {
  TaskID id;
  TraceKind kind = TRACE_KERNEL_EXEC;

  // executor fingerprint
  Target exec_trg = N_TARGETS;
  ExecID exec_id = 0;

  // timestamps
  uint64_t enqueue_ts;
  uint64_t pop_ts;
  uint64_t start_ts;
  uint64_t end_ts;

  // completion stamp
  uint32_t status;
};

struct BlockDesc {
  uint64_t offset;
  uint64_t size;
};

struct EnvDesc {
  char path[ENV_PATH_LEN];
};

enum PoolResidency : uint8_t { RES_I = 0, RES_S, RES_M };
constexpr PoolID MEM_HOST = 0;
constexpr PoolID MEM_DEV = 1;

// supervisor -> executor
template <class T, size_t Cap> struct SPSCRing {
  T slots[Cap];

  alignas(64) std::atomic<uint64_t> head{0};
  alignas(64) std::atomic<uint64_t> tail{0};

  bool push(const T &v) {
    auto h = head.load(std::memory_order_relaxed);
    if (h - tail.load(std::memory_order_acquire) >= Cap)
      return false;
    slots[h % Cap] = v;
    head.store(h + 1, std::memory_order_release);
    return true;
  }

  bool pop(T &v) {
    auto t = tail.load(std::memory_order_relaxed);
    if (head.load(std::memory_order_acquire) == t)
      return false;
    v = slots[t % Cap];
    tail.store(t + 1, std::memory_order_release);
    return true;
  }

  uint64_t depth() const {
    return head.load(std::memory_order_acquire)
           - tail.load(std::memory_order_acquire);
  }
};

// executors -> supervisor
template <class T, size_t Cap> struct MPSCRing {
  T slots[Cap];
  std::atomic<uint8_t> rdy[Cap];

  alignas(64) std::atomic<uint64_t> head{0};
  alignas(64) uint64_t tail{0};

  void push(const T &v) {
    // WARNING: overflow unchecked for now
    auto h = head.fetch_add(1, std::memory_order_acq_rel);
    slots[h % Cap] = v;
    rdy[h % Cap].store(1, std::memory_order_release);
  }

  bool pop(T &v) {
    if (!rdy[tail % Cap].load(std::memory_order_acquire))
      return false;
    v = slots[tail % Cap];
    rdy[tail % Cap].store(0, std::memory_order_release);
    ++tail;
    return true;
  }
};

// NOTE: ArenaHeader sits at base of shared memory;
//    block-data sits below it
struct ArenaHeader {
  // synchronization primitives
  alignas(64) std::atomic<uint8_t> shutdown{ 0 };
  std::atomic<uint8_t> exec_status[MAX_EXEC];

  // shared meta-data
  uint32_t n_exec = 0;
  Target exec_type[MAX_EXEC];

  uint32_t n_blocks = 0;
  BlockDesc blocks[MAX_BLOCKS];

  uint32_t n_envs = 0;
  EnvDesc envs[MAX_ENVS];

  // cache coherence
  PoolResidency resident[MAX_BLOCKS][MAX_POOLS];
  uintptr_t dev_ptr[MAX_BLOCKS];

  // communication channels
  SPSCRing<TaskSpec, DISP_CAP> dispatch_ring[MAX_EXEC];
  MPSCRing<TaskTrace, CMPL_CAP> completion_ring;
};

// ptr offset to arena block-data section
inline uint64_t arena_data_offset() {
  return (sizeof(ArenaHeader) + 4095) & ~4095ull;
}
