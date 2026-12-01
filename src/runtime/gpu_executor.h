#pragma once

struct ArenaHeader;

[[noreturn]] void gpu_executor_main(ArenaHeader* ah, int idx);
