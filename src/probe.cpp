#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>

// Intrinsics headers
#include <cpuid.h>
#include <immintrin.h>
#include <x86intrin.h>

// --- Configuration ---
constexpr size_t BUFFER_SIZE = 64 * 1024; // 64KB buffer
constexpr uint8_t SENTINEL_VAL = 0xCC;

// --- XFEATURE Masks (from Intel SDM) ---
constexpr uint64_t XFEATURE_MASK_X87 = (1ULL << 0);
constexpr uint64_t XFEATURE_MASK_SSE = (1ULL << 1);
constexpr uint64_t XFEATURE_MASK_AVX = (1ULL << 2); // YMM Hi128

// MPX Flags [4:3] - Reused by APX/AVX10 contexts in newer uArchs
constexpr uint64_t XFEATURE_MASK_MPX_BNDREGS = (1ULL << 3); // Legacy MPX
constexpr uint64_t XFEATURE_MASK_MPX_BNDCSR = (1ULL << 4);  // Legacy MPX

constexpr uint64_t XFEATURE_MASK_OPMASK = (1ULL << 5);     // AVX512 k0-k7
constexpr uint64_t XFEATURE_MASK_ZMM_HI256 = (1ULL << 6);  // ZMM0-15 Hi256
constexpr uint64_t XFEATURE_MASK_HI16_ZMM = (1ULL << 7);   // ZMM16-31 Full
constexpr uint64_t XFEATURE_MASK_XTILECFG = (1ULL << 17);  // AMX Tile Config
constexpr uint64_t XFEATURE_MASK_XTILEDATA = (1ULL << 18); // AMX Tile Data

constexpr uint64_t XFEATURE_MASK_APX = (1ULL << 19);

// --- Global Feature Flags ---
bool g_has_apx = false;
bool g_has_avx10 = false;

// --- Helper Functions ---

void cpuid(int leaf, int subleaf, int data[4]) {
  __cpuid_count(leaf, subleaf, data[0], data[1], data[2], data[3]);
}

// Detect APX and AVX10 capabilities
void check_extended_features() {
  int regs[4];
  // CPUID Leaf 7, Subleaf 1 contains APX and AVX10 flags
  cpuid(7, 1, regs);

  // Bit 19: AVX10
  g_has_avx10 = (regs[3] >> 19) & 1; // EDX[19]

  // Bit 21: APX_F (Advanced Performance Extensions)
  g_has_apx = (regs[3] >> 21) & 1; // EDX[21]

  if (g_has_avx10) {
    std::cout << " [INFO] AVX10 Detected." << std::endl;
    // Optional: Check AVX10 version in Leaf 0x24 if needed
  }
  if (g_has_apx) {
    std::cout << " [INFO] APX Detected." << std::endl;
  }
}

// Read XCR0 (Extended Control Register 0)
uint64_t get_xcr0() {
  int regs[4];
  cpuid(1, 0, regs);
  // Check OSXSAVE (ECX bit 27)
  if (!((regs[2] >> 27) & 1)) {
    return 0;
  }
  return _xgetbv(0);
}

// --- Pollution Functions ---

// 1. Pollute AVX (YMM High 128 bits)
__attribute__((target("avx"))) void pollute_avx() {
  std::cout << "    -> Polluting AVX State (YMM0-15)..." << std::endl;
  __m256 val = _mm256_set1_ps(12345.6789f);
  asm volatile("" : : "m"(val));
}

// 2. Pollute AVX-512 / AVX10 Vector State
__attribute__((target("avx512f"))) void pollute_avx512() {
  std::cout << "    -> Polluting AVX-512/AVX10 State..." << std::endl;
  __m512i zmm0_val = _mm512_set1_epi32(0x51251200);
  __m512i zmm16_val = _mm512_set1_epi32(0x51251216);

  asm volatile("vmovdqa64 %0, %%zmm16" ::"m"(zmm16_val) : "zmm16");
  asm volatile("" ::"m"(zmm0_val));
}

// 3. Pollute AMX (Tile State)
__attribute__((target("amx-tile"))) void pollute_amx() {
  std::cout << "    -> Polluting AMX State (Tiles)..." << std::endl;
  struct tile_config {
    uint8_t palette_id;
    uint8_t start_row;
    uint8_t reserved[14];
    uint16_t colsb[16];
    uint8_t rows[16];
  };
  tile_config cfg = {};
  cfg.palette_id = 1;
  cfg.rows[0] = 16;
  cfg.colsb[0] = 64;
  _tile_loadconfig(&cfg);
  uint8_t tile_buffer[1024];
  memset(tile_buffer, 0xAA, 1024);
  _tile_loadd(0, tile_buffer, 64);
}

// 4. Pollute APX (Advanced Performance Extensions)
// Attempts to dirty the new GPRs (R16-R31) which might trigger state changes
// in the reused MPX area or extended XSAVE areas.
__attribute__((target("apxf")))
void pollute_apx() {
  std::cout << "    -> Polluting APX State (R16-R31)..." << std::endl;
  // Inline assembly to write to r16 and r17
  // We use hex constants to ensure identifiable patterns in memory
  asm volatile("movq $0xA11A11A11A11A11A, %%r16 \n\t"
               "movq $0xB22B22B22B22B22B, %%r17 \n\t" ::
                   : "r16", "r17");
  std::cout << "       (R16/R17 modified via inline asm)" << std::endl;
}

int main() {
  std::cout << "================================================" << std::endl;
  std::cout << "      XSAVE State Pollution (APX/AVX10)         " << std::endl;
  std::cout << "================================================" << std::endl;

  void *buffer = aligned_alloc(64, BUFFER_SIZE);
  if (!buffer)
    return -1;
  std::memset(buffer, SENTINEL_VAL, BUFFER_SIZE);

  // 1. Detect HW Features
  check_extended_features();

  // 2. Check XCR0
  uint64_t xcr0 = get_xcr0();
  std::cout << "Detected XCR0: 0x" << std::hex << xcr0 << std::dec << std::endl;

  if (xcr0 == 0) {
    std::cerr << "FATAL: XSAVE not enabled." << std::endl;
    free(buffer);
    return -1;
  }

  // 3. Pollute based on features
  if ((xcr0 & XFEATURE_MASK_AVX))
    pollute_avx();

  uint64_t avx512_mask =
      XFEATURE_MASK_OPMASK | XFEATURE_MASK_ZMM_HI256 | XFEATURE_MASK_HI16_ZMM;
  if ((xcr0 & avx512_mask) == avx512_mask)
    pollute_avx512();

  uint64_t amx_mask = XFEATURE_MASK_XTILECFG | XFEATURE_MASK_XTILEDATA;
  if ((xcr0 & amx_mask) == amx_mask)
    pollute_amx();

  uint64_t apx_mask = XFEATURE_MASK_APX;
  if ((xcr0 & apx_mask) == apx_mask)
    pollute_apx();

  uint64_t mpx_mask = XFEATURE_MASK_MPX_BNDREGS | XFEATURE_MASK_MPX_BNDCSR;
  if ((xcr0 & mpx_mask) == mpx_mask) {
    std::cout << "    -> [Legacy MPX] Bits [4:3] detected in XCR0."
              << std::endl;
  }

  std::cout << "================================================" << std::endl;
  std::cout << ">>> Executing XSAVE64..." << std::endl;

  _xsave64(buffer, 0xFFFFFFFFFFFFFFFF);

  // 4. Analyze Buffer
  uint8_t *byte_ptr = static_cast<uint8_t *>(buffer);
  size_t first_mod = BUFFER_SIZE, last_mod = 0;
  bool modified = false;

  for (size_t i = 0; i < BUFFER_SIZE; i++) {
    if (byte_ptr[i] != SENTINEL_VAL) {
      if (!modified)
        first_mod = i;
      last_mod = i;
      modified = true;
    }
  }

  if (!modified) {
    std::cout << "[!] WARNING: No changes detected." << std::endl;
  } else {
    std::cout << "XSAVE Analysis:" << std::endl;
    std::cout << "  Start: " << std::setw(6) << first_mod << " (0x" << std::hex
              << first_mod << ")" << std::dec << std::endl;
    std::cout << "  End:   " << std::setw(6) << last_mod << " (0x" << std::hex
              << last_mod << ")" << std::dec << std::endl;
  }
  std::cout << "------------------------------------------------" << std::endl;

  free(buffer);
  return 0;
}