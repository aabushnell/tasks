#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "client/client.h"
#include "common.h"

BlockID Client::alloc_block(uint64_t size) {
  return node.alloc_block(size);
}

EnvID Client::declare_env(std::string_view ref) {
  return node.declare_env(std::string(ref));
}

void Client::submit(const TaskSpec& spec) {
  node.submit(spec);
}

void Client::submit_dyn(EnvID env[N_TARGETS], KernelID kernel[N_TARGETS],
                    std::initializer_list<Depend> deps) {
  submit_dyn(env, kernel, std::vector<Depend>(deps));
}

void Client::submit_dyn(EnvID env[N_TARGETS], KernelID kernel[N_TARGETS],
                    const std::vector<Depend>& deps) {
  if (deps.size() > INLINE_DEPS) {
    fprintf(stderr, "Client::submit: declared dependencies > inline cap (%zu)\n",
            deps.size());
    return;
  }

  TaskSpec spec{ };
  for (size_t i = 0; i < N_TARGETS; i++) {
    spec.env[i] = env[i];
    spec.kernel[i] = kernel[i];
  }
  spec.n_depends = (uint16_t)deps.size();
  memcpy(spec.dependencies, deps.data(), deps.size() * sizeof(Depend));

  node.submit(spec);
}

void* Client::block_ptr(BlockID id) const {
  ArenaHeader* ah = node.arena_header_ptr();
  return (uint8_t *)ah + ah->blocks[id].offset;
}
