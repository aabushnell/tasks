#pragma once

#include <random>

#include "common.h"

class Scheduler {
public:
  virtual ~Scheduler() = default;

  virtual ExecID place(const TaskSpec& spec, const ArenaHeader& ah) = 0;
};

class PO2Scheduler : public Scheduler {
public:
  ExecID place(const TaskSpec& spec, const ArenaHeader& ah) override {
    ExecID valid[MAX_EXEC];
    size_t n_valid = 0;
    for (ExecID e = 0; e < ah.n_exec; e++) {
      if (!ah.exec_status[e].load(std::memory_order_acquire))
        continue;
      Target trg = ah.exec_type[e];
      if (spec.env[trg] != INVALID_ENV && spec.kernel[trg] != INVALID_KERNEL)
        valid[n_valid++] = e;
    }
    if (n_valid == 0) {
      fprintf(stderr, "[PO2Scheduler]: no currently valid executor for task %lu\n", spec.id);
      return 0;
    }

    ExecID a = valid[rng() % n_valid];
    ExecID b = valid[rng() % n_valid];
    if (ah.dispatch_ring[a].depth() <= ah.dispatch_ring[b].depth()) {
      return a;
    } else {
      return b;
    }
  }

private:
  std::mt19937 rng{ 36 };
};
