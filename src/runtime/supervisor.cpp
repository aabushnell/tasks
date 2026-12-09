#include <algorithm>
#include <sys/wait.h>
#include <unistd.h>

#include "executor.h"
#include "gpu_executor.h"
#include "supervisor.h"
#include "common.h"

void Supervisor::start(ExecPoolConfig cfg) {
  this->cfg = cfg;
  spawn_executors(cfg.n_exec);

  thread = std::thread([this] {
    run();
  });
}

void Supervisor::spawn_executors(size_t n) {
  ArenaHeader* ah = node.arena_header_ptr();

  // NOTE: for now...
  //  fixed single slot reserved for GPU
  size_t n_cpu = n > 1 ? n - 1 : 0;
  if (n_cpu == 0) {
    // NOTE: interpreted as unspecified:
    //        => hardware #cores
    long hw = sysconf(_SC_NPROCESSORS_ONLN);
    n_cpu = (int)std::min<long>(std::max(1L, hw - 1), MAX_EXEC - 1);
  }
  ah->n_exec = n_cpu + 1;

  if (ah->n_exec > MAX_EXEC) {
    fprintf(stderr, "[supervisor]: executor count %u exceeds MAX_EXEC\n", ah->n_exec);
    _exit(1);
  }

  // CPU executors: id \in [0, n_cpu)
  for (size_t e = 0; e < n_cpu; e++) {
    ah->exec_type[e] = TARGET_CPU;
    pid_t pid = fork();
    if (pid == 0)
      executor_main(ah, e);         // [[noreturn]]
    exec_pids.push_back(pid);
  }

  ExecID gpu_e = (ExecID)n_cpu;
  ah->exec_type[gpu_e] = TARGET_CUDA;
  pid_t pid = fork();
  if (pid == 0)
    gpu_executor_main(ah, gpu_e);   // [[noreturn]]
  exec_pids.push_back(pid);

  // NOTE: readiness barrier
  for (ExecID e = 0; e < (ExecID)ah->n_exec; e++) {
    while (!ah->exec_status[e].load(std::memory_order_acquire)) {
      pid_t r = waitpid(exec_pids[e], nullptr, WNOHANG);
      if (r == exec_pids[e]) {
        fprintf(stderr, "[supervisor]: executor %u died during init\n", e);
        break;
      }
      sched_yield();
    }
  }
}

void Supervisor::run() {
  while (!stop.load(std::memory_order_acquire) && node.alive() > 0) {
    node.dispatch_ready_tasks();
    node.join_completed_tasks();
    sched_yield();
  }
}

void Supervisor::join() {
  if (thread.joinable())
    thread.join();
  reap_executors();
}

void Supervisor::reap_executors() {
  node.arena_header_ptr()->shutdown.store(1, std::memory_order_release);
  for (pid_t pid : exec_pids)
    waitpid(pid, nullptr, 0);
  exec_pids.clear();
}
