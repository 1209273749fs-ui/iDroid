// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of what kernel/avc.cpp does where the phone's decoder refuses a stream or breaks off:
// iOS's own decoder goes on behind the same object, and each frame is completed once. The guest's
// interfaces are made up here; the phone is the other end of a socket pair with its answers in it.
//   scripts/test-host.sh
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <string>
#include <thread>

#include "../../kernel/avc.cpp"

using namespace idroid::avc;

namespace {
int g_failures = 0;
void check(bool ok, const char* what) {
  printf("%s %s\n", ok ? "ok" : "FAIL", what);
  if (!ok) ++g_failures;
}

std::string g_log;  // what iOS's decoder was asked, and the frames that ours completed
int g_phone = -1;   // the phone's end
std::string g_answer;
int g_opens = 0, g_apple_start = 0;
bool g_apple_made = true;

struct Object {
  const void* vtable;
  int refs;
  alignas(16) char storage[8192];
};
int apple_invalidate(Ref) { return g_log += "I", 0; }
void (*g_in_start)() = nullptr, (*g_in_decode)() = nullptr;  // what happens during such a call
int apple_start(Ref, Ref session, Ref format) {
  if (g_in_start) g_in_start();
  return g_log += session && format ? "S" : "?", g_apple_start;
}
int apple_decode(Ref, Ref frame, Ref, unsigned, unsigned*) {
  g_log += "D" + std::to_string(reinterpret_cast<long>(frame));
  if (g_in_decode) g_in_decode();
  return 0;
}
int apple_finish(Ref) { return g_log += "F", 0; }
// With bits above an address, as a signed pointer has them.
uint64_t sign(const void* p) { return reinterpret_cast<uint64_t>(p) | 0x12ull << 55; }
uint64_t apple_base[10], apple_own[11], apple_table[3];

void release(Ref obj) {
  auto o = static_cast<Object*>(obj);
  if (!o || --o->refs) return;
  if (o->vtable == apple_table) g_log += "R";
  free(o);
}
int apple_factory(unsigned type, Ref, Ref* out) {
  if (!g_apple_made || type != 0x61766331u) return -1;
  auto o = static_cast<Object*>(calloc(1, sizeof(Object)));
  o->vtable = apple_table;
  o->refs = 1;
  *out = o;
  return 0;
}

int fake_open(const char*, int) {
  ++g_opens;
  int pair[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) return -1;
  if (g_phone >= 0) close(g_phone);
  g_phone = pair[1];
  if (write(g_phone, g_answer.data(), g_answer.size()) < 0) return -1;
  shutdown(g_phone, SHUT_WR);
  return pair[0];
}
int derived(Ref, const void* vtable, Ref, Ref* out) {
  auto o = static_cast<Object*>(calloc(1, sizeof(Object)));
  o->vtable = vtable;
  o->refs = 1;
  *out = o;
  return 0;
}
void* storage(Ref o) { return static_cast<Object*>(o)->storage; }
const void* vtable(Ref o) { return static_cast<Object*>(o)->vtable; }
Dimensions dimensions(Ref) { return {640, 360}; }
int parameter(Ref, Size at, const uint8_t** data, Size* size, Size* count, int* length) {
  static const uint8_t sets[2][4] = {{0x67, 77, 0, 30}, {0x68, 1, 2, 3}};
  if (data) *data = sets[at];
  if (size) *size = 4;
  if (count) *count = 2;
  if (length) *length = 4;
  return 0;
}
// A sample is a picture of one unit: its length, and a header that says whether it is an IDR.
uint8_t g_sample[8] = {0, 0, 0, 4};
Ref same(Ref r) { return r; }
// Constants are their own names here, and a dictionary the keys put into it.
std::string g_keys;
Ref constant_named(const char* name) {
  static const char* const names[] = {"kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder",
                                      "kVTDecompressionPropertyKey_RealTime", "kCFBooleanTrue", "kCFBooleanFalse"};
  static Ref values[4];
  for (int i = 0; i < 4; ++i)
    if (!strcmp(name, names[i])) return values[i] = const_cast<char*>(names[i]), &values[i];
  return nullptr;
}
uint8_t equal(Ref a, Ref b) { return a == b; }
Ref copied(Ref, long, Ref) { return calloc(1, sizeof(Object)); }
void put_in(Ref, Ref key, Ref) { g_keys += strstr(static_cast<const char*>(key), "Key_") + 4, g_keys += ' '; }
int apple_copy(Ref, Ref, Ref, Ref* out) { return g_log += "C", *out = nullptr, 0; }
int apple_set(Ref, Ref, Ref) { return g_log += "T", 0; }
Size sample_length(Ref) { return 8; }
int sample_bytes(Ref, Size, Size n, void* to) { return memcpy(to, g_sample, n), 0; }
Ref some() { return g_sample; }
Ref number(Ref, int, const void*) { return calloc(1, sizeof(Object)); }
Ref dictionary(Ref, Ref*, Ref*, long, Ref, Ref) { return calloc(1, sizeof(Object)); }
int zero() { return 0; }
int emit(Ref, Ref frame, int rc, unsigned, Ref) {
  g_log += (rc ? "e" : "o") + std::to_string(reinterpret_cast<long>(frame));
  return 0;
}
// A send to a link that was ended is an error and no signal, as in ikernel.
long quiet_send(int fd, const void* data, Size n, int) { return send(fd, data, n, MSG_NOSIGNAL); }
int* error() { return &errno; }
Ref g_key = g_sample;

Ref resolve(Ref, const char* name) {
  const std::string n = name;
#define IS(s, f) \
  if (n == s) return reinterpret_cast<Ref>(f)
  IS("open", fake_open);
  IS("send", quiet_send);
  IS("read", read);
  IS("close", close);
  IS("shutdown", shutdown);
  IS("malloc", malloc);
  IS("free", free);
  IS("CFRetain", same);
  IS("CFRelease", release);
  IS("CFNumberCreate", number);
  IS("CFDictionaryCreate", dictionary);
  IS("CMDerivedObjectCreate", derived);
  IS("CMBaseObjectGetDerivedStorage", storage);
  IS("CMBaseObjectGetVTable", vtable);
  IS("CMVideoFormatDescriptionGetDimensions", dimensions);
  IS("CMVideoFormatDescriptionGetH264ParameterSetAtIndex", parameter);
  IS("CMSampleBufferGetDataBuffer", same);
  IS("CMBlockBufferGetDataLength", sample_length);
  IS("CMBlockBufferCopyDataBytes", sample_bytes);
  IS("VTVideoDecoderGetClassID", some);
  IS("VTDecoderSessionEmitDecodedFrame", emit);
  IS("__error", error);
  IS("CFEqual", equal);
  IS("CFDictionaryCreateMutableCopy", copied);
  IS("CFDictionarySetValue", put_in);
  if (Ref known = constant_named(name)) return known;
#undef IS
  if (n[0] == 'k') return &g_key;
  return reinterpret_cast<Ref>(zero);
}

Ref frame(long n) { return reinterpret_cast<Ref>(n); }
Ref made(const char* answer, size_t n) {
  g_answer.assign(answer, n);
  g_log.clear();
  Ref out = nullptr;
  check(create(0x61766331u, nullptr, &out) == 0 && out, "a decoder is made");
  return out;
}
const Decoder& ours(Ref o) { return *static_cast<const Table*>(vtable(o))->video; }
void ended(Ref o) {
  const Base& b = *static_cast<const Table*>(vtable(o))->base;
  b.invalidate(o);
  b.finalize(o);
}
int decoded(Ref o, long n, bool idr) {
  g_sample[4] = idr ? 0x65 : 0x41;
  g_sample[2] = 0;
  g_sample[3] = 4;
  return ours(o).decodeFrame(o, frame(n), g_sample, 0, nullptr);
}
}  // namespace

int main() {
  apple_base[3] = sign(reinterpret_cast<void*>(apple_invalidate));
  apple_base[6] = sign(reinterpret_cast<void*>(apple_copy));
  apple_base[7] = sign(reinterpret_cast<void*>(apple_set));
  apple_own[1] = sign(reinterpret_cast<void*>(apple_start));
  apple_own[2] = sign(reinterpret_cast<void*>(apple_decode));
  apple_own[7] = sign(reinterpret_cast<void*>(apple_finish));
  apple_table[1] = sign(apple_base);
  apple_table[2] = sign(apple_own);
  active.resolve = reinterpret_cast<uintptr_t>(resolve);
  active.factory = reinterpret_cast<uintptr_t>(apple_factory);
  static Object session_object{nullptr, 1000, {}}, format_object{nullptr, 1000, {}};
  Ref session = &session_object, format = &format_object;
  int status;

  {
    Ref o = made("", 0);
    check(ours(o).startSession(o, session, format) == 0, "a stream that the phone refuses starts all the same");
    check(decoded(o, 1, true) == 0 && decoded(o, 2, false) == 0 && ours(o).finishDelayedFrames(o) == 0,
          "and is decoded");
    ended(o);
    check(g_log == "SD1D2FIR", "by iOS's own decoder, which is ended with ours");
  }
  {
    g_apple_made = false;
    Ref o = made("", 0);
    check(ours(o).startSession(o, session, format) == kUnsupported, "with none to go on the refusal is told");
    ended(o);
    g_apple_made = true;
    g_apple_start = -12910;
    o = made("", 0);
    check(ours(o).startSession(o, session, format) == kUnsupported && g_log == "SIR",
          "one that refuses as well is given back");
    ended(o);
    g_apple_start = 0;
  }
  // The status, then the end of the link.
  {
    Ref o = made("\0\0\0\0", 4);
    check(ours(o).startSession(o, session, format) == 0 && g_log.empty(), "the phone takes a stream");
    status = decoded(o, 1, true);
    check(status == 0 && g_log == "SD1", "and breaks off at the first picture: iOS decodes that very one");
    ended(o);
    check(g_log == "SD1IR", "and no frame twice");
  }
  {
    Ref o = made("\0\0\0\0\0\0\0\0", 8);  // and an answer without a picture to the first
    check(ours(o).startSession(o, session, format) == 0 && decoded(o, 1, true) == 0 && g_log.empty(),
          "a picture is on its way");
    status = decoded(o, 2, false);
    check(status == kFailed && g_log == "e1", "broken off between: the one on its way is completed, this one failed");
    check(decoded(o, 3, false) == kFailed && g_log == "e1", "nor can another that depends on them begin");
    check(decoded(o, 4, true) == 0 && decoded(o, 5, false) == 0 && g_log == "e1SD4D5", "the next IDR can");
    ended(o);
  }
  {
    Ref o = made("\0\0\0\0", 4);
    check(ours(o).startSession(o, session, format) == 0, "a third");
    static_cast<const Table*>(vtable(o))->base->invalidate(o);
    check(decoded(o, 1, true) == kFailed && g_log.empty(), "a session that was ended makes no decoder");
    static_cast<const Table*>(vtable(o))->base->finalize(o);
  }
  {
    Ref o = made("\0\0\0\0", 4);
    check(ours(o).startSession(o, session, format) == 0 && decoded(o, 1, true) == 0, "a third break");
    ended(o);
    broken_off = kMostBreaks;
    const int opens = g_opens;
    o = made("\0\0\0\0", 4);
    check(g_opens == opens && vtable(o) == apple_table, "after three the phone is not asked, not even for a link");
    release(o);
    broken_off = 0;
  }
  // The session ends while a call is under way: from another thread, and from inside the call.
  static Ref ending;
  static auto end = [] { static_cast<const Table*>(vtable(ending))->base->invalidate(ending); };
  auto elsewhere = [] { std::thread(end).join(); };
  auto done = [](Ref o) { static_cast<const Table*>(vtable(o))->base->finalize(o); };
  for (void (*how)() : {static_cast<void (*)()>(elsewhere), static_cast<void (*)()>([] { end(); })}) {
    ending = made("", 0);
    g_in_start = how;
    check(ours(ending).startSession(ending, session, format) != 0 && g_log == "SI",
          "ended while iOS's decoder starts: no success, and that decoder ended once");
    g_in_start = nullptr;
    check(decoded(ending, 1, true) == kFailed && ours(ending).finishDelayedFrames(ending) == kFailed && g_log == "SI",
          "and it is asked nothing more");
    done(ending);
    check(g_log == "SIR", "and let go once");

    ending = made("\0\0\0\0", 4);
    check(ours(ending).startSession(ending, session, format) == 0, "one more");
    g_in_start = how;
    check(decoded(ending, 1, true) != 0 && g_log == "SI", "ended while a picture is handed over: not decoded");
    g_in_start = nullptr;
    done(ending);
    broken_off = 0;

    ending = made("", 0);
    check(ours(ending).startSession(ending, session, format) == 0, "one more");
    g_in_decode = how;
    decoded(ending, 1, true);
    check(g_log == "SD1I", "ended while it decodes: ended once, after that picture");
    g_in_decode = nullptr;
    end();
    check(decoded(ending, 2, false) == kFailed && g_log == "SD1I", "a second end changes nothing");
    done(ending);
  }
  // What a session is asked about itself, decoded by the phone and then by iOS.
  for (bool phone : {true, false}) {
    Ref o = phone ? made("\0\0\0\0", 4) : made("", 0);
    check(ours(o).startSession(o, session, format) == 0, phone ? "on the phone" : "in iOS's decoder");
    const Base& b = *static_cast<const Table*>(vtable(o))->base;
    auto key = [](const char* name) { return *static_cast<Ref*>(constant_named(name)); };
    Ref yes = key("kCFBooleanTrue"), no = key("kCFBooleanFalse"), out = nullptr;
    Ref hardware = key(kUsingHardware), real_time = key(kRealTime), other = const_cast<char*>("other");
    g_keys.clear();
    check(ours(o).supportedProperties(o, &out) == 0 && out &&
              g_keys == "UsingHardwareAcceleratedVideoDecoder RealTime ", "it lists both properties");
    release(out);
    check(b.copy(o, hardware, nullptr, &out) == 0 && out == yes, "hardware decodes it");
    check(b.set(o, hardware, no) == -12901, "which nobody changes");
    check(b.set(o, real_time, no) == 0 && b.copy(o, real_time, nullptr, &out) == 0 && out == no, "real time is kept");
    g_log.clear();
    const int got = b.copy(o, other, nullptr, &out), put = b.set(o, other, yes);
    check(phone ? got == kNoProperty && put == kNoProperty && g_log.empty() : !got && !put && g_log == "CT",
          "another is iOS's decoder's, where there is one");
    b.invalidate(o);
    check(b.copy(o, hardware, nullptr, &out) != 0 && !out && b.set(o, real_time, yes) != 0 && b.set(o, hardware, yes) != 0,
          "an ended session answers nothing");
    b.finalize(o);
  }
  {
    Ref o = made("\0\0\0\0", 4);
    ours(o).startSession(o, session, format);
    const Base& b = *static_cast<const Table*>(vtable(o))->base;
    b.set(o, *static_cast<Ref*>(constant_named(kRealTime)), *static_cast<Ref*>(constant_named("kCFBooleanFalse")));
    check(decoded(o, 1, true) == 0 && g_log == "STD1", "iOS's decoder is told what was said before it took over");
    ended(o);
  }
  // Without an order: whatever comes first, one start is met by one end and nothing follows it.
  bool good = true;
  for (int i = 0; i < 300 && good; ++i) {
    g_answer.clear();
    g_log.clear();
    create(0x61766331u, nullptr, &ending);
    std::thread other(end);
    const int rc = ours(ending).startSession(ending, session, format);
    if (!rc) decoded(ending, 1, true);
    other.join();
    done(ending);
    good = g_log.empty() || g_log == "SIR" || g_log == "SD1IR" || (g_log == "R");
    if (!good) printf("  %s\n", g_log.c_str());
  }
  check(good, "300 ends at any moment");
  if (g_failures) return fprintf(stderr, "%d failure(s)\n", g_failures), 1;
  puts("all avc fallback tests passed");
  return 0;
}
