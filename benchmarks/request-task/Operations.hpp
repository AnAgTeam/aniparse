#pragma once
#include <cstdint>

namespace request_task_benchmark {
// A complete operation includes creation, execution, retrieval and destruction.
using Operation = std::uint64_t (*)(unsigned depth, bool fails);
std::uint64_t legacy(unsigned depth, bool fails);
std::uint64_t manual(unsigned depth, bool fails);
std::uint64_t checked(unsigned depth, bool fails);
std::uint64_t exceptions(unsigned depth, bool fails);
std::uint64_t short_circuit(unsigned depth, bool fails);
std::uint64_t experiment_manual(unsigned depth, bool fails);
}
