#include <cstdio>
#include <unordered_map>
#include <vector>

#include "dag.h"
#include "common.h"

namespace {

std::unordered_map<TaskID, const TaskTrace*> by_id(
    const std::vector<TaskTrace>& traces) {
  std::unordered_map<TaskID, const TaskTrace*> m;
  m.reserve(traces.size());
  for (auto& tr : traces)
    m.emplace(tr.id, &tr);
  return m;
}

} // namespace

void LocalDAG::new_block_hook(BlockID) {
  frontier.push_back({ });
}

void LocalDAG::submit_hook(const TaskSpec& in) {
  TaskVertex task;
  task.spec = in;
  task.spec.id = next_task_id++;

  task.n_pending = infer_edges(task);

  vertices.push_back(std::move(task));
  if (vertices.back().n_pending == 0)
    ready_tasks.push_back(vertices.back().spec.id);
}

TaskID LocalDAG::inject_writeback(BlockID block, TaskID blocked) {
  TaskVertex aux;
  aux.spec = {};
  aux.spec.is_compute = false;
  aux.spec.n_depends = 1;
  aux.spec.dependencies[0] = { .id = block, .mode = Ref };
  for (int a = 0; a < N_TARGETS; a++) {
    aux.spec.env[a]    = INVALID_ENV;
    aux.spec.kernel[a] = INVALID_KERNEL;
  }
  aux.spec.id = next_task_id++;
  aux.spec.enqueue_ts = now_ns();

  link_pred(frontier[block].producer, aux);

  TaskVertex& blk = vertices[blocked - 1];
  link_pred(aux.spec.id, blk);

  vertices.push_back(std::move(aux));
  TaskID aux_id = vertices.back().spec.id;
  if (vertices.back().n_pending == 0)
    ready_tasks.push_back(aux_id);
  return aux_id;
}

std::vector<TaskID> LocalDAG::completion_hook(const TaskTrace& tr) {
  std::vector<TaskID> newly_ready;
  traces.push_back(tr);

  if (tr.kind != TRACE_KERNEL_EXEC)
    return newly_ready;

  n_completed++;

  for (TaskID s_id : vertices[tr.id - 1].successors) {
    TaskVertex& succ = vertices[s_id - 1];
    if (--succ.n_pending == 0) {
      ready_tasks.push_back(s_id);
      newly_ready.push_back(s_id);
    }
  }
  return newly_ready;
}

std::vector<TaskID> LocalDAG::take_ready_tasks() {
  std::vector<TaskID> out;
  out.swap(ready_tasks);
  return out;
}

void LocalDAG::dump_dot(std::ostream& os, const NameResolver& get_name) const {
  const auto done = by_id(traces);

  auto task_name = [&](const TaskVertex& t) {
    std::string out;
    for (int trg = 0; trg < N_TARGETS; trg++) {
      if (t.spec.env[trg] == INVALID_ENV)
        continue;
      if (!out.empty())
        out += " / ";
      out += get_name
        ? get_name(t.spec.env[trg], t.spec.kernel[trg])
        : "env" + std::to_string(t.spec.env[trg]) +
          " k"  + std::to_string(t.spec.kernel[trg]);
    }
    return out.empty() ? std::string("?") : out;
  };

  os << "digraph rt_dag {\n  rankdir=LR;\n  node [fontname=monospace];\n";
  for (const TaskVertex& t : vertices) {
    char deps[8 * INLINE_DEPS] = { 0 };
    char* p = deps;
    for (int i = 0; i < t.spec.n_depends; i++)
      p += snprintf(p, 8, "b%u%c ", t.spec.dependencies[i].id,
                    t.spec.dependencies[i].mode == Mut ? 'm' : 'r');

    os << "  t" << t.spec.id << " [label=\"task " << t.spec.id
       << "\\n" << task_name(t) << "\\n"
       << deps << "\"";
    if (done.count(t.spec.id))
      os << ", style=filled, fillcolor=gray85";
    os << "];\n";
    for (TaskID s : t.successors)
      os << "  t" << t.spec.id << " -> t" << s << ";\n";
  }
  os << "}\n";
}

void LocalDAG::dump_jsonl(std::ostream& os, const NameResolver& get_name) const {
  const auto done = by_id(traces);

  auto join = [](std::ostream& o, const std::vector<TaskID>& v) {
    for (size_t i = 0; i < v.size(); i++)
      o << (i ? "," : "") << v[i];
  };

  for (const TaskVertex& t : vertices) {
    os << "{\"type\":\"" << (t.spec.is_compute ? "task" : "writeback")
       << "\",\"id\":" << t.spec.id;

    os << ",\"candidates\":[";
    bool first = true;
    for (int trg = 0; trg < N_TARGETS; trg++) {
      if (t.spec.env[trg] == INVALID_ENV)
        continue;
      os << (first ? "" : ",") << "{\"env\":" << t.spec.env[trg]
         << ",\"kernel\":" << t.spec.kernel[trg];
      if (get_name)
        os << ",\"kernel_name\":\""
           << get_name(t.spec.env[trg], t.spec.kernel[trg]) << "\"";
      os << "}";
      first = false;
    }
    os << "]";

    os << ",\"user\":"   << t.spec.user;
    os << ",\"preds\":["; join(os, t.predecessors);
    os << "],\"succ\":[";  join(os, t.successors);
    os << "],\"deps\":[";

    for (int i = 0; i < t.spec.n_depends; i++) {
      const Depend& d = t.spec.dependencies[i];
      os << (i ? "," : "") << "{\"block\":" << d.id << ",\"mode\":\""
         << (d.mode == Mut ? "mut" : "ref") << "\"}";
    }
    os << "]";

    if (auto it = done.find(t.spec.id); it != done.end()) {
      const TaskTrace& tr = *it->second;
      os << ",\"trace\":{\"enqueue_ts\":" << tr.enqueue_ts;
      os << ",\"pop_ts\":"   << tr.pop_ts;
      os << ",\"start_ts\":" << tr.start_ts;
      os << ",\"end_ts\":"   << tr.end_ts;
      os << ",\"status\":"   << tr.status << "}";
    }
    os << "}\n";
  }

  for (const TaskTrace& tr : traces) {
    if (tr.kind == TRACE_KERNEL_EXEC)
      continue;
    os << "{\"type\":\"transfer\",\"kind\":\""
       << (tr.kind == TRACE_H2D_TRANSFER ? "h2d" : "d2h") << "\"";
    os << ",\"pop_ts\":"   << tr.pop_ts;
    os << ",\"start_ts\":" << tr.start_ts;
    os << ",\"end_ts\":"   << tr.end_ts;
    os << ",\"status\":"   << tr.status << "}\n";
  }

  os << "{\"type\":\"summary\",\"tasks\":" << vertices.size()
     << ",\"completed\":" << n_completed
     << ",\"transfers\":"
     << [this] {
          size_t n = 0;
          for (const auto& tr : traces)
            if (tr.kind != TRACE_KERNEL_EXEC) n++;
          return n;
        }()
     << "}\n";
}

void LocalDAG::link_pred(TaskID pred, TaskVertex& task) {
  if (!pred || pred == task.spec.id)
    return;
  auto& ps = task.predecessors;
  if (std::find(ps.begin(), ps.end(), pred) != ps.end())
    return;
  ps.push_back(pred);
  vertices[pred - 1].successors.push_back(task.spec.id);
  task.n_pending++;
}

uint32_t LocalDAG::infer_edges(TaskVertex& task) {
  auto add_pred_dedup = [&](TaskID pred) {
    if (!pred || pred == task.spec.id)
      return;
    auto& ps = task.predecessors;
    if (std::find(ps.begin(), ps.end(), pred) != ps.end())
      return;
    ps.push_back(pred);
    vertices[pred - 1].successors.push_back(task.spec.id);
  };

  for (size_t i = 0; i < task.spec.n_depends; i++) {
    const Depend& dep = task.spec.dependencies[i];
    BlockCursor& block = frontier[dep.id];

    add_pred_dedup(block.producer);
    if (dep.mode == Mut) {
      for (TaskID cons : block.consumers)
        add_pred_dedup(cons);
    }
  }

  for (size_t i = 0; i < task.spec.n_depends; i++) {
    const Depend& dep = task.spec.dependencies[i];
    BlockCursor& block = frontier[dep.id];

    if (dep.mode == Mut) {
      block.consumers.clear();
      block.producer = task.spec.id;
    } else {
      block.consumers.push_back(task.spec.id);
    }
  }

  return (uint32_t)task.predecessors.size();
}
