#include <cstdint>
#include <cstdio>
#include <memory>
#include <sched.h>

#include "common.h"
#include "node.h"

namespace {

ExecID get_cuda_exec(const ArenaHeader* ah) {
  for (ExecID e = 0; e < ah->n_exec; e++)
    if (ah->exec_type[e] == TARGET_CUDA)
      return e;
  return INVALID_EXEC;
}

bool stage_writebacks(ArenaHeader* ah, LocalDAG& dag, TaskID id,
                      const TaskSpec& task, Target trg) {
  // NOTE: temporary patch (for CPU <-> GPU arch)
  if (trg != TARGET_CPU)
    return false;

  ExecID gpu = get_cuda_exec(ah);
  if (gpu == INVALID_EXEC)
    return false;

  bool staged = false;
  for (int i = 0; i < task.n_depends; i++) {
    BlockID b = task.dependencies[i].id;
    if (ah->resident[b][MEM_HOST] != RES_I)
      continue;

    // TODO: add dedup logic here

    fprintf(stderr, "[stage]: task %lu <- wb block %u\n", id, b);
    TaskID wb = dag.inject_writeback(b, id, dag.get_invalidator(b));
    const TaskSpec wb_spec = dag.spec(wb);
    while (!ah->dispatch_ring[gpu].push(wb_spec))
      sched_yield();
    staged = true;
  }
  return staged;
}

} // namespace

RTNode::RTNode(ArenaHeader *ah, std::unique_ptr<EnvSource> env_src,
               std::unique_ptr<Scheduler> sched)
  : ah(ah), reg(ah, std::move(env_src)), sched(std::move(sched)) {}

BlockID RTNode::alloc_block(uint64_t size) {
  BlockID id = reg.blocks.new_block(size);
  if (id != INVALID_BLOCK)
    dag.new_block_hook(id);
  return id;
}

EnvID RTNode::declare_env(const std::string& ref) {
  return reg.envs.resolve_or_insert(ref);
}

void RTNode::submit(const TaskSpec& spec) {
  dag.submit_hook(spec);
}

void RTNode::dispatch_ready_tasks() {
  auto ready = dag.take_ready_tasks();
  for (auto it = ready.rbegin(); it != ready.rend(); it++) {
    const TaskID id = *it;
    TaskSpec task = dag.spec(*it);
    ExecID tgt = sched->place(task, *ah);

    if (stage_writebacks(ah, dag, id, task, ah->exec_type[tgt]))
      continue;

    task.enqueue_ts = now_ns();
    while (!ah->dispatch_ring[tgt].push(task))
      sched_yield();
  }
}

void RTNode::join_completed_tasks() {
  TaskTrace tr;
  while (ah->completion_ring.pop(tr))
    dag.completion_hook(tr);
}

void RTNode::dump_dot(std::ostream& os) const {
  dag.dump_dot(os, [this](EnvID env, KernelID k) {
    return reg.envs.get_kernel_name(env, k);
  });
}

void RTNode::dump_jsonl(std::ostream& os) const {
  dag.dump_jsonl(os, [this](EnvID env, KernelID k) {
    return reg.envs.get_kernel_name(env, k);
  });
}
