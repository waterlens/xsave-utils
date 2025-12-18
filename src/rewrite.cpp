#include <cstdint>
#include <cstdlib>
#include <pin.H>
#include <sde-init.H>

#include <atomic>
#include <cstring> // for memcpy
#include <iostream>
#include <unordered_map>

#define TEMP_BUFFER_SIZE (16 * 1024)

struct alignas(64) ThreadData {
  uint8_t temp_buffer[TEMP_BUFFER_SIZE];

  ADDRINT pending_original_ea;

  std::unordered_map<ADDRINT, uint8_t *> shadow_map;
};

static TLS_KEY tls_key;

std::atomic<uint64_t> g_interception_count(0);

inline ThreadData *get_thread_data(THREADID tid) {
  return static_cast<ThreadData *>(PIN_GetThreadData(tls_key, tid));
}

ADDRINT fast_redirect(THREADID tid, ADDRINT original_ea) {
  ThreadData *tdata = get_thread_data(tid);

  tdata->pending_original_ea = original_ea;

  std::cout << "[XSAVE-TOOL] TID:" << tid
            << " Intercepted XSAVE. Original Addr: 0x" << std::hex
            << original_ea << std::dec << std::endl;

  return (ADDRINT)(tdata->temp_buffer);
}

void print_buf(void *buffer) {
  for (size_t i = 0; i < 32; i++) {
    if (i % 16 == 0)
      std::cout << "    ";
    std::cout << std::hex << std::setw(2) << std::setfill('0')
              << static_cast<int>(((uint8_t *)buffer)[i]) << " ";
    if ((i + 1) % 16 == 0)
      std::cout << std::endl;
  }
  std::cout << std::dec;
}

void slow_commit(THREADID tid) {
  ThreadData *tdata = get_thread_data(tid);

  ADDRINT orig_addr = tdata->pending_original_ea;

  if (orig_addr == 0)
    return;

  uint8_t *persistent_shadow = nullptr;
  auto it = tdata->shadow_map.find(orig_addr);

  if (it != tdata->shadow_map.end()) {
    persistent_shadow = it->second;
  } else {
    persistent_shadow = new (std::align_val_t(64)) uint8_t[TEMP_BUFFER_SIZE];
    tdata->shadow_map[orig_addr] = persistent_shadow;
  }

  memcpy(persistent_shadow, tdata->temp_buffer, sizeof(tdata->temp_buffer));

  uint64_t current_count = ++g_interception_count;
  (void)current_count;
  std::cout << "[XSAVE-TOOL] TID:" << tid << " #" << current_count
            << " Intercepted XSAVE. Original Addr: 0x" << std::hex << orig_addr
            << " -> Committed to Shadow Buffer." << std::dec << std::endl;

  std::cout << "Shadow Buffer First 32 Bytes:" << std::endl;
  print_buf(tdata->temp_buffer);
  std::cout << "Original Buffer First 32 Bytes:" << std::endl;
  print_buf((void *)orig_addr);

  // PIN_SafeCopy((void*)orig_addr, tdata->temp_buffer, 512);

  // Cleanup state
  tdata->pending_original_ea = 0;
}

// Thread Start/Fini required for TLS management
void thread_start(THREADID tid, CONTEXT *ctxt, INT32 flags, VOID *v) {
  ThreadData *tdata = new ThreadData();
  // Initialize POD if necessary, vectors/maps init themselves
  tdata->pending_original_ea = 0;
  PIN_SetThreadData(tls_key, tdata, tid);
}

void thread_fini(THREADID tid, const CONTEXT *ctxt, INT32 code, VOID *v) {
  ThreadData *tdata = get_thread_data(tid);
  if (tdata) {
    // Cleanup map memory
    for (auto &pair : tdata->shadow_map) {
      delete[] pair.second;
    }
    delete tdata;
  }
}

// ========================================================================
// INSTRUMENTATION
// ========================================================================

void instr(INS ins, void *v) {
  xed_iclass_enum_t iclass = (xed_iclass_enum_t)INS_Opcode(ins);

  bool is_xsave =
      (iclass == XED_ICLASS_XSAVE || iclass == XED_ICLASS_XSAVE64 ||
       iclass == XED_ICLASS_XSAVEC || iclass == XED_ICLASS_XSAVEC64 ||
       iclass == XED_ICLASS_XSAVEOPT || iclass == XED_ICLASS_XSAVEOPT64);

  if (is_xsave && INS_IsMemoryWrite(ins)) {
    std::cout << "[DEBUG] Found XSAVE-family instruction at address: 0x"
              << std::hex << INS_Address(ins)
              << " Disassembly: " << INS_Disassemble(ins) << std::dec
              << std::endl;

    REG treg = PIN_ClaimToolRegister();
    INS_InsertCall(ins, IPOINT_BEFORE, (AFUNPTR)fast_redirect, IARG_THREAD_ID,
                   IARG_MEMORYWRITE_EA, IARG_RETURN_REGS, treg, IARG_END);
    INS_RewriteMemoryOperand(ins, 0, treg);
    INS_InsertCall(ins, IPOINT_AFTER, (AFUNPTR)slow_commit, IARG_THREAD_ID,
                   IARG_END);
  }
}

void fini(INT32, VOID *) {
  std::cout << "\n===============================================" << std::endl;
  std::cout << "XSAVE Tool Summary" << std::endl;
  std::cout << "-----------------------------------------------" << std::endl;
  std::cout << "Total XSAVE instructions intercepted: "
            << g_interception_count.load() << std::endl;
  std::cout << "===============================================\n" << std::endl;
}

/* ===================================================================== */
int main(int argc, char *argv[]) {
  PIN_InitSymbols();

  sde_pin_init(argc, argv);
  sde_init();

  tls_key = PIN_CreateThreadDataKey(NULL);
  if (tls_key == INVALID_TLS_KEY) {
    std::cerr << "number of already allocated keys reached the limit."
              << std::endl;
    return 1;
  }

  PIN_AddThreadStartFunction(thread_start, NULL);
  PIN_AddThreadFiniFunction(thread_fini, NULL);

  PIN_AddFiniFunction(fini, 0);

  INS_AddInstrumentFunction(instr, 0);

  // start program (never returns)
  PIN_StartProgram();
}
