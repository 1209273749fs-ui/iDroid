// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/gpu_shm_rpc.h"
#include <cassert>
#include <thread>

using namespace idroid::gpulink;
static ShmRpc rpc;

int main() {
  alarm(12);
  shm_rpc_init(&rpc);
  rpc.req_seq.store(UINT32_MAX - 2);
  rpc.req_prod.store(UINT32_MAX - 7);
  rpc.req_cons.store(UINT32_MAX - 7);
  constexpr unsigned count = 2048;
  std::thread server([] {
    for (unsigned i = 0; i < count; ++i) {
      auto cons = rpc.req_cons.load();
      while (rpc.req_prod.load() == cons) std::this_thread::yield();
      ShmRpcRecordHead head;
      memcpy(&head, rpc.req_ring + (cons & kShmRpcRingMask), sizeof head);
      if (!head.record_len) {
        cons += kShmRpcRingBytes - (cons & kShmRpcRingMask);
        memcpy(&head, rpc.req_ring, sizeof head);
      }
      assert(head.seq && head.record_len >= sizeof head + sizeof(Request));
      rpc.req_cons.store(cons + head.record_len);
      if (i % 32 < 4) usleep(200);
      rpc.reply.struct_out_size = sizeof i;
      memcpy(rpc.reply_struct, &i, sizeof i);
      rpc.reply_seq.store(head.seq);
      if (rpc.client_sleeping.load()) shm_rpc_futex_wake(&rpc.reply_seq);
    }
    while (rpc.req_prod.load() == rpc.req_cons.load()) std::this_thread::yield();
    rpc.closed.store(1);
    shm_rpc_futex_wake(&rpc.reply_seq);
  });
  Request rq{};
  Reply rp{};
  std::vector<uint8_t> out;
  bool submitted = false;
  auto call = [&](bool visible) {
    submitted = false;
    return shm_rpc_exchange(&rpc, rq, nullptr, rp, out, &submitted, [] { return false; }, -1, visible);
  };
  for (unsigned i = 0; i < count; ++i) {
    bool ok = call(i % 128 < 64);
    assert(ok && submitted && out.size() == sizeof i && !memcmp(out.data(), &i, sizeof i));
  }
  bool ok = call(false);
  assert(!ok && submitted);
  server.join();
  ok = call(true);
  assert(!ok && !submitted);
}
