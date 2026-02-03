#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

static inline uint64_t __attribute__((always_inline, const)) get_hart_id(void) {
  uint64_t ret;
  __asm__("csrr %0, hartid" : "=r"(ret));
  return ret;
}

static inline void sb_l(volatile uint8_t* address, uint8_t value) {
  __asm volatile(
    "sbg %[val], %[addr]"
    : [addr] "=A" (*address)
    : [val]   "r" (value)
  );
}

static inline void sw_l(volatile uint32_t* address, uint32_t value) {
  __asm volatile(
    "amoswapl.w x0, %[val], %[addr]"
    : [addr] "=A" (*address)
    : [val]   "r" (value)
  );
}

#define MM_SIZE 512
#define NOINLINE __attribute__((noinline))

typedef struct matrix {
  float x[MM_SIZE][MM_SIZE];
} matrix;

static void NOINLINE zero_c(matrix* c) {
  uint64_t id = get_hart_id();
  int32_t i = id % MM_SIZE;
  int32_t chunk = MM_SIZE / (2048 / MM_SIZE);
  uint64_t base = (id / MM_SIZE) * chunk;
  for (int32_t j = 0; j < chunk; ++j) {
    c->x[i][base + j] = 0;
  }
}

static void NOINLINE copy_to_l2scp(matrix* dst, matrix* src) {
  uint64_t id = get_hart_id() & 63;
  int32_t base = id * (MM_SIZE / 64);
  for (int32_t i = base; i < base + (MM_SIZE / 64); ++i) {
    for (int32_t j = 0; j < MM_SIZE; ++j) {
      dst->x[i][j] = src->x[i][j];
    }
  }
}

static void NOINLINE matmul_simple(matrix* a, matrix* b, matrix* c) {
  for (int32_t i = 0; i < MM_SIZE; ++i) {
    for (int32_t j = 0; j < MM_SIZE; ++j) {
      float x = 0;
      for (int32_t k = 0; k < MM_SIZE; ++k) {
        x += a->x[i][k] * b->x[k][j];
      }
      c->x[i][j] = x;
    }
  }
}

static void NOINLINE matmul_simple_0(matrix* a, matrix* b, matrix* c) {
  int32_t id = get_hart_id();
  if (id != 0) return;
  for (int32_t i = 0; i < MM_SIZE; ++i) {
    for (int32_t j = 0; j < MM_SIZE; ++j) {
      float x = 0;
      for (int32_t k = 0; k < MM_SIZE; ++k) {
        x += a->x[i][k] * b->x[k][j];
      }
      c->x[i][j] = x;
    }
  }
}

static void NOINLINE matmul_parallel_i(matrix* a, matrix* b, matrix* c) {
  int32_t i = get_hart_id();
  if (i < MM_SIZE) {
    for (int32_t j = 0; j < MM_SIZE; ++j) {
      float x = 0;
      for (int32_t k = 0; k < MM_SIZE; ++k) {
        x += a->x[i][k] * b->x[k][j];
      }
      c->x[i][j] = x;
    }
  }
}

static void NOINLINE matmul_parallel_j(matrix* a, matrix* b, matrix* c) {
  int32_t j = get_hart_id();
  for (int32_t i = 0; i < MM_SIZE; ++i) {
    if (j < MM_SIZE) {
      float x = 0;
      for (int32_t k = 0; k < MM_SIZE; ++k) {
        x += a->x[i][k] * b->x[k][j];
      }
      c->x[i][j] = x;
    }
  }
}

static void NOINLINE matmul_parallel_j_fixed(matrix* a, matrix* b, matrix* c) {
  int32_t j = get_hart_id();
  for (int32_t i = 0; i < MM_SIZE; ++i) {
    if (j < MM_SIZE) {
      float x = 0;
      for (int32_t k = 0; k < MM_SIZE; ++k) {
        x += a->x[i][k] * b->x[k][j];
      }
      uint32_t xi;
      __builtin_memcpy(&xi, &x, 4);
      sw_l((uint32_t*)&c->x[i][j], xi);
    }
  }
}

static void NOINLINE matmul_parallel_ij(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  int32_t i = id % MM_SIZE;
  int32_t chunk = MM_SIZE / (2048 / MM_SIZE);
  int32_t base = (id / MM_SIZE) * chunk;
  for (int32_t j = base; j < base + chunk; ++j) {
    float x = 0;
    for (int32_t k = 0; k < MM_SIZE; ++k) {
      float a0 = a->x[i][k];
      float b0 = b->x[k][j];
      __asm volatile ("fmv.x.w x0, %[x];" : : [x]"f"(a0));
      __asm volatile ("fmv.x.w x0, %[x]; nop" : : [x]"f"(b0));
      x += a0 * b0;
    }
    //__asm volatile ("fmv.x.w x0, %[x]; nop" : : [x]"f"(x));
    c->x[i][j] = x;
  }
}

static void NOINLINE matmul_parallel_ij_b(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  int32_t i = id >> 2;
  int32_t chunk = MM_SIZE / (2048 / MM_SIZE);
  int32_t base = (id & 3) * chunk;
  for (int32_t j = base; j < base + chunk; ++j) {
    float x = 0;
    for (int32_t k = 0; k < MM_SIZE; ++k) {
      float a0 = a->x[i][k];
      float b0 = b->x[k][j];
      __asm volatile ("fmv.x.w x0, %[x];" : : [x]"f"(a0));
      __asm volatile ("fmv.x.w x0, %[x]; nop" : : [x]"f"(b0));
      x += a0 * b0;
    }
    //__asm volatile ("fmv.x.w x0, %[x]; nop" : : [x]"f"(x));
    c->x[i][j] = x;
  }
}

static void NOINLINE matmul_parallel_ij_2x2(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  int32_t i = (id % (MM_SIZE / 2)) * 2;
  int32_t chunk = MM_SIZE / (2048 / (MM_SIZE / 2));
  int32_t base = (id / (MM_SIZE / 2)) * chunk;
  for (int32_t j = base; j < base + chunk; j += 2) {
    float x00 = 0;
    float x01 = 0;
    float x10 = 0;
    float x11 = 0;
    for (int32_t k = 0; k < MM_SIZE; k += 2) {
      float a00 = a->x[i + 0][k + 0];
      float a01 = a->x[i + 0][k + 1];
      float a10 = a->x[i + 1][k + 0];
      float a11 = a->x[i + 1][k + 1];
      float b00 = b->x[k + 0][j + 0];
      float b01 = b->x[k + 0][j + 1];
      float b10 = b->x[k + 1][j + 0];
      float b11 = b->x[k + 1][j + 1];
      x00 = x00 + a00 * b00 + a01 * b10;
      x01 = x01 + a00 * b01 + a01 * b11;
      x10 = x10 + a10 * b00 + a11 * b10;
      x11 = x11 + a10 * b01 + a11 * b11;
    }
    c->x[i + 0][j + 0] = x00;
    c->x[i + 0][j + 1] = x01;
    c->x[i + 1][j + 0] = x10;
    c->x[i + 1][j + 1] = x11;
  }
}

static void NOINLINE matmul_parallel_ij_2x2_b(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  int32_t i = (id >> 3) * 2; // 8 bit
  int32_t chunk = MM_SIZE / (2048 / (MM_SIZE / 2));
  int32_t base = (id & 7) * chunk; // 3 bit
  for (int32_t j = base; j < base + chunk; j += 2) {
    float x00 = 0;
    float x01 = 0;
    float x10 = 0;
    float x11 = 0;
    for (int32_t k = 0; k < MM_SIZE; k += 2) {
      float a00 = a->x[i + 0][k + 0];
      float a01 = a->x[i + 0][k + 1];
      float a10 = a->x[i + 1][k + 0];
      float a11 = a->x[i + 1][k + 1];
      float b00 = b->x[k + 0][j + 0];
      float b01 = b->x[k + 0][j + 1];
      float b10 = b->x[k + 1][j + 0];
      float b11 = b->x[k + 1][j + 1];
      x00 = x00 + a00 * b00 + a01 * b10;
      x01 = x01 + a00 * b01 + a01 * b11;
      x10 = x10 + a10 * b00 + a11 * b10;
      x11 = x11 + a10 * b01 + a11 * b11;
    }
    c->x[i + 0][j + 0] = x00;
    c->x[i + 0][j + 1] = x01;
    c->x[i + 1][j + 0] = x10;
    c->x[i + 1][j + 1] = x11;
  }
}

static void NOINLINE matmul_vector(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  int32_t i = id % MM_SIZE;
  int32_t chunk = MM_SIZE / (2048 / MM_SIZE);
  int32_t base = (id / MM_SIZE) * chunk;
  for (int32_t j = base; j < base + chunk; j += 8) {
    __asm volatile("fbci.pi f0, 0" : : : "f0");
    for (int32_t k = 0; k < MM_SIZE; ++k) {
      __asm volatile("fbc.ps f1, %[addr]" : : [addr]"m"(a->x[i][k]) : "f1");
      __asm volatile("flw.ps f2, %[addr]" : : [addr]"m"(b->x[k][j]) : "f2");
      __asm volatile("fmadd.ps f0, f1, f2, f0" : : : "f0");
    }
    __asm volatile("fsw.ps f0, %[addr]" : : [addr]"m"(c->x[i][j]));
  }
}

static void NOINLINE matmul_vector_4x4(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  int32_t i = (id >> 4) * 4; // 7 bits
  int32_t chunk = 32;
  int32_t base = (id & 15) * chunk; // 4 bits?
  for (int32_t j = base; j < base + chunk; j += 8*4) {
    __asm volatile("fbci.pi f0, 0" : : : "f0");
    __asm volatile("fbci.pi f1, 0" : : : "f1");
    __asm volatile("fbci.pi f2, 0" : : : "f2");
    __asm volatile("fbci.pi f3, 0" : : : "f3");
    __asm volatile("fbci.pi f4, 0" : : : "f4");
    __asm volatile("fbci.pi f5, 0" : : : "f5");
    __asm volatile("fbci.pi f6, 0" : : : "f6");
    __asm volatile("fbci.pi f7, 0" : : : "f7");
    __asm volatile("fbci.pi f8, 0" : : : "f8");
    __asm volatile("fbci.pi f9, 0" : : : "f9");
    __asm volatile("fbci.pi f10, 0" : : : "f10");
    __asm volatile("fbci.pi f11, 0" : : : "f11");
    __asm volatile("fbci.pi f12, 0" : : : "f12");
    __asm volatile("fbci.pi f13, 0" : : : "f13");
    __asm volatile("fbci.pi f14, 0" : : : "f14");
    __asm volatile("fbci.pi f15, 0" : : : "f15");
    for (int32_t k = 0; k < MM_SIZE; k += 4) {
      float* a0 = &a->x[i][k];
      float* b0 = &b->x[k][j];
      float* a1 = a0 + MM_SIZE;
      float* a2 = a1 + MM_SIZE;
      float* a3 = a2 + MM_SIZE;
      float* b1 = b0 + MM_SIZE;
      float* b2 = b1 + MM_SIZE;
      float* b3 = b2 + MM_SIZE;
      __asm volatile("fbc.ps f16, %[addr]" : : [addr]"m"(a0[0]) : "f16");
      __asm volatile("flw.ps f17, %[addr]" : : [addr]"m"(b0[0*8]) : "f17");
      __asm volatile("flw.ps f18, %[addr]" : : [addr]"m"(b0[1*8]) : "f18");
      __asm volatile("flw.ps f19, %[addr]" : : [addr]"m"(b0[2*8]) : "f19");
      __asm volatile("flw.ps f20, %[addr]" : : [addr]"m"(b0[3*8]) : "f20");
      __asm volatile("fbc.ps f21, %[addr]" : : [addr]"m"(a1[0]) : "f21");
      __asm volatile("fbc.ps f22, %[addr]" : : [addr]"m"(a2[0]) : "f22");
      __asm volatile("fbc.ps f23, %[addr]" : : [addr]"m"(a3[0]) : "f23");
      __asm volatile("fbc.ps f24, %[addr]" : : [addr]"m"(a0[1]) : "f24");
      __asm volatile("flw.ps f25, %[addr]" : : [addr]"m"(b1[0*8]) : "f25");
      __asm volatile("flw.ps f26, %[addr]" : : [addr]"m"(b1[1*8]) : "f26");
      __asm volatile("flw.ps f27, %[addr]" : : [addr]"m"(b1[2*8]) : "f27");
      __asm volatile("flw.ps f28, %[addr]" : : [addr]"m"(b1[3*8]) : "f28");
      __asm volatile("fbc.ps f29, %[addr]" : : [addr]"m"(a1[1]) : "f29");
      __asm volatile("fbc.ps f30, %[addr]" : : [addr]"m"(a2[1]) : "f30");
      __asm volatile("fbc.ps f31, %[addr]" : : [addr]"m"(a3[1]) : "f31");
      __asm volatile("fmadd.ps f0, f16, f17, f0" : : : "f0");
      __asm volatile("fmadd.ps f1, f16, f18, f1" : : : "f1");
      __asm volatile("fmadd.ps f2, f16, f19, f2" : : : "f2");
      __asm volatile("fmadd.ps f3, f16, f20, f3" : : : "f3");
      __asm volatile("fbc.ps f16, %[addr]" : : [addr]"m"(a0[2]) : "f16");
      __asm volatile("fmadd.ps f4, f21, f17, f4" : : : "f4");
      __asm volatile("fmadd.ps f5, f21, f18, f5" : : : "f5");
      __asm volatile("fmadd.ps f6, f21, f19, f6" : : : "f6");
      __asm volatile("fmadd.ps f7, f21, f20, f7" : : : "f7");
      __asm volatile("flw.ps f21, %[addr]" : : [addr]"m"(b2[0*8]) : "f21");
      __asm volatile("fmadd.ps f8, f22, f17, f8" : : : "f8");
      __asm volatile("fmadd.ps f9, f22, f18, f9" : : : "f9");
      __asm volatile("fmadd.ps f10, f22, f19, f10" : : : "f10");
      __asm volatile("fmadd.ps f11, f22, f20, f11" : : : "f11");
      __asm volatile("flw.ps f22, %[addr]" : : [addr]"m"(b2[1*8]) : "f22");
      __asm volatile("fmadd.ps f12, f23, f17, f12" : : : "f12");
      __asm volatile("flw.ps f17, %[addr]" : : [addr]"m"(b2[2*8]) : "f17");
      __asm volatile("fmadd.ps f13, f23, f18, f13" : : : "f13");
      __asm volatile("flw.ps f18, %[addr]" : : [addr]"m"(b2[3*8]) : "f18");
      __asm volatile("fmadd.ps f14, f23, f19, f14" : : : "f14");
      __asm volatile("fbc.ps f19, %[addr]" : : [addr]"m"(a1[2]) : "f19");
      __asm volatile("fmadd.ps f15, f23, f20, f15" : : : "f15");
      __asm volatile("fbc.ps f20, %[addr]" : : [addr]"m"(a2[2]) : "f20");
      __asm volatile("fbc.ps f23, %[addr]" : : [addr]"m"(a3[2]) : "f23");
      __asm volatile("fmadd.ps f0, f24, f25, f0" : : : "f0");
      __asm volatile("fmadd.ps f1, f24, f26, f1" : : : "f1");
      __asm volatile("fmadd.ps f2, f24, f27, f2" : : : "f2");
      __asm volatile("fmadd.ps f3, f24, f28, f3" : : : "f3");
      __asm volatile("fbc.ps f24, %[addr]" : : [addr]"m"(a0[3]) : "f24");
      __asm volatile("fmadd.ps f4, f29, f25, f4" : : : "f4");
      __asm volatile("fmadd.ps f5, f29, f26, f5" : : : "f5");
      __asm volatile("fmadd.ps f6, f29, f27, f6" : : : "f6");
      __asm volatile("fmadd.ps f7, f29, f28, f7" : : : "f7");
      __asm volatile("flw.ps f29, %[addr]" : : [addr]"m"(b3[0*8]) : "f29");
      __asm volatile("fmadd.ps f8, f30, f25, f8" : : : "f8");
      __asm volatile("fmadd.ps f9, f30, f26, f9" : : : "f9");
      __asm volatile("fmadd.ps f10, f30, f27, f10" : : : "f10");
      __asm volatile("fmadd.ps f11, f30, f28, f11" : : : "f11");
      __asm volatile("flw.ps f30, %[addr]" : : [addr]"m"(b3[1*8]) : "f30");
      __asm volatile("fmadd.ps f12, f31, f25, f12" : : : "f12");
      __asm volatile("flw.ps f25, %[addr]" : : [addr]"m"(b3[2*8]) : "f25");
      __asm volatile("fmadd.ps f13, f31, f26, f13" : : : "f13");
      __asm volatile("flw.ps f26, %[addr]" : : [addr]"m"(b3[3*8]) : "f26");
      __asm volatile("fmadd.ps f14, f31, f27, f14" : : : "f14");
      __asm volatile("fbc.ps f27, %[addr]" : : [addr]"m"(a1[3]) : "f27");
      __asm volatile("fmadd.ps f15, f31, f28, f15" : : : "f15");
      __asm volatile("fbc.ps f28, %[addr]" : : [addr]"m"(a2[3]) : "f28");
      __asm volatile("fbc.ps f31, %[addr]" : : [addr]"m"(a3[3]) : "f31");
      __asm volatile("fmadd.ps f0, f16, f21, f0" : : : "f0");
      __asm volatile("fmadd.ps f1, f16, f22, f1" : : : "f1");
      __asm volatile("fmadd.ps f2, f16, f17, f2" : : : "f2");
      __asm volatile("fmadd.ps f3, f16, f18, f3" : : : "f3");
      __asm volatile("fmadd.ps f4, f19, f21, f4" : : : "f4");
      __asm volatile("fmadd.ps f5, f19, f22, f5" : : : "f5");
      __asm volatile("fmadd.ps f6, f19, f17, f6" : : : "f6");
      __asm volatile("fmadd.ps f7, f19, f18, f7" : : : "f7");
      __asm volatile("fmadd.ps f8, f20, f21, f8" : : : "f8");
      __asm volatile("fmadd.ps f9, f20, f22, f9" : : : "f9");
      __asm volatile("fmadd.ps f10, f20, f17, f10" : : : "f10");
      __asm volatile("fmadd.ps f11, f20, f18, f11" : : : "f11");
      __asm volatile("fmadd.ps f12, f23, f21, f12" : : : "f12");
      __asm volatile("fmadd.ps f13, f23, f22, f13" : : : "f13");
      __asm volatile("fmadd.ps f14, f23, f17, f14" : : : "f14");
      __asm volatile("fmadd.ps f15, f23, f18, f15" : : : "f15");
      __asm volatile("fmadd.ps f0, f24, f29, f0" : : : "f0");
      __asm volatile("fmadd.ps f1, f24, f30, f1" : : : "f1");
      __asm volatile("fmadd.ps f2, f24, f25, f2" : : : "f2");
      __asm volatile("fmadd.ps f3, f24, f26, f3" : : : "f3");
      __asm volatile("fmadd.ps f4, f27, f29, f4" : : : "f4");
      __asm volatile("fmadd.ps f5, f27, f30, f5" : : : "f5");
      __asm volatile("fmadd.ps f6, f27, f25, f6" : : : "f6");
      __asm volatile("fmadd.ps f7, f27, f26, f7" : : : "f7");
      __asm volatile("fmadd.ps f8, f28, f29, f8" : : : "f8");
      __asm volatile("fmadd.ps f9, f28, f30, f9" : : : "f9");
      __asm volatile("fmadd.ps f10, f28, f25, f10" : : : "f10");
      __asm volatile("fmadd.ps f11, f28, f26, f11" : : : "f11");
      __asm volatile("fmadd.ps f12, f31, f29, f12" : : : "f12");
      __asm volatile("fmadd.ps f13, f31, f30, f13" : : : "f13");
      __asm volatile("fmadd.ps f14, f31, f25, f14" : : : "f14");
      __asm volatile("fmadd.ps f15, f31, f26, f15" : : : "f15");
    }
    float* c0 = &c->x[i][j];
    __asm volatile("fsw.ps f0, %[addr]" : : [addr]"m"(c0[0*8]));
    __asm volatile("fsw.ps f1, %[addr]" : : [addr]"m"(c0[1*8]));
    __asm volatile("fsw.ps f2, %[addr]" : : [addr]"m"(c0[2*8]));
    __asm volatile("fsw.ps f3, %[addr]" : : [addr]"m"(c0[3*8]));
    float* c1 = c0 + MM_SIZE;
    __asm volatile("fsw.ps f4, %[addr]" : : [addr]"m"(c1[0*8]));
    __asm volatile("fsw.ps f5, %[addr]" : : [addr]"m"(c1[1*8]));
    __asm volatile("fsw.ps f6, %[addr]" : : [addr]"m"(c1[2*8]));
    __asm volatile("fsw.ps f7, %[addr]" : : [addr]"m"(c1[3*8]));
    float* c2 = c1 + MM_SIZE;
    __asm volatile("fsw.ps f8, %[addr]" : : [addr]"m"(c2[0*8]));
    __asm volatile("fsw.ps f9, %[addr]" : : [addr]"m"(c2[1*8]));
    __asm volatile("fsw.ps f10, %[addr]" : : [addr]"m"(c2[2*8]));
    __asm volatile("fsw.ps f11, %[addr]" : : [addr]"m"(c2[3*8]));
    float* c3 = c2 + MM_SIZE;
    __asm volatile("fsw.ps f12, %[addr]" : : [addr]"m"(c3[0*8]));
    __asm volatile("fsw.ps f13, %[addr]" : : [addr]"m"(c3[1*8]));
    __asm volatile("fsw.ps f14, %[addr]" : : [addr]"m"(c3[2*8]));
    __asm volatile("fsw.ps f15, %[addr]" : : [addr]"m"(c3[3*8]));
  }
}

static void NOINLINE matmul_tensor(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  if (id & 1) return;
  id >>= 1;
  int32_t j = (id & 0x01f) * 16;
  int32_t i = (id >> 5) * 16;
  register uint64_t stride __asm("x31") = offsetof(matrix, x[1][0]);
  for (int32_t k = 0; k < MM_SIZE; k += 16) {
    __asm volatile(
      "csrw tensor_load, %[load_a_cmd]\n" // 16 cache lines
      "csrw tensor_load, %[load_b_cmd]\n" // 16 cache lines
      "csrw tensor_wait, %[wait_a_cmd]\n"
      "csrw tensor_fma, %[fma_cmd]\n" // 512 cycles
      "csrw tensor_wait, %[wait_matmul_cmd]\n"
      : "+r" (stride)
      : [load_a_cmd] "r" (15 | (uintptr_t)&a->x[i][k])
      , [load_b_cmd] "r" ((1ull << 52) | 15 | (uintptr_t)&b->x[k][j])
      , [wait_a_cmd] "r" (0)
      , [fma_cmd] "r" ((3ull << 55) | (15ull << 51) | (15ull << 47) | (1ull << 20) | (k == 0))
      , [wait_matmul_cmd] "r" (7)
      : "memory"
    );
  }
  __asm volatile(
    "csrw tensor_store, %[store_cmd]\n"
    : "+r" (stride)
    : [store_cmd] "r" ((3ull << 55) | (15ull << 51) | (uintptr_t)&c->x[i][j])
    : "memory"
  );
}

static void NOINLINE matmul_tensor_coop(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  if (id & 1) return;
  id >>= 1;
  int32_t j = (id & 0x01f) * 16;
  int32_t i = (id >> 5) * 16;
  uint64_t coop_base = 0x0ff00 | (0x10000 << ((id >> 3) & 3));
  register uint64_t stride __asm("x31") = offsetof(matrix, x[1][0]);
  for (int32_t k = 0; k < MM_SIZE; k += 16) {
    __asm volatile(
      "csrw tensor_coop, %[coop_cfg]\n"
      "csrw tensor_load, %[load_a_cmd]\n" // 16 cache lines
      "csrw tensor_load, %[load_b_cmd]\n" // 16 cache lines
      "csrw tensor_wait, %[wait_a_cmd]\n"
      "csrw tensor_fma, %[fma_cmd]\n" // 512 cycles
      "csrw tensor_wait, %[wait_matmul_cmd]\n"
      : "+r" (stride)
      : [coop_cfg] "r" (coop_base/* | (k >> 4)*/)
      , [load_a_cmd] "r" ((1ull << 62) | 15 | (uintptr_t)&a->x[i][k])
      , [load_b_cmd] "r" ((1ull << 52) | 15 | (uintptr_t)&b->x[k][j])
      , [wait_a_cmd] "r" (0)
      , [fma_cmd] "r" ((3ull << 55) | (15ull << 51) | (15ull << 47) | (1ull << 20) | (k == 0))
      , [wait_matmul_cmd] "r" (7)
      : "memory"
    );
  }
  __asm volatile(
    "csrw tensor_store, %[store_cmd]\n"
    : "+r" (stride)
    : [store_cmd] "r" ((3ull << 55) | (15ull << 51) | (uintptr_t)&c->x[i][j])
    : "memory"
  );
}

static void NOINLINE matmul_tensor_v2(matrix* a, matrix* b, matrix* c) {
  uint64_t id = get_hart_id();
  if (id & 1) return;
  id >>= 1;
  int32_t j = (id & 0x01f) * 16;
  int32_t i = (id >> 5) * 16;
  int32_t k = 0;
  register uint64_t stride __asm("x31") = offsetof(matrix, x[1][0]);
  uint64_t fma_cmd = (3ull << 55) | (15ull << 51) | (15ull << 47) | (1ull << 20) | 1;
  __asm volatile(
    "csrw tensor_load, %[load_a_cmd]\n" // 16 cache lines
    : "+r" (stride)
    : [load_a_cmd] "r" (15 | (fma_cmd << 49) | (uintptr_t)&a->x[i][k])
    : "memory"
  );
  for (; k < MM_SIZE-16; k += 16) {
    uint64_t next_fma_cmd = fma_cmd ^ 0x100;
    __asm volatile(
      "csrw tensor_load, %[load_b_cmd]\n" // 16 cache lines
      "csrwi tensor_wait, %[wait_a_cmd]\n"
      "csrw tensor_fma, %[fma_cmd]\n" // 512 cycles
      "csrw tensor_load, %[load_a_cmd]\n" // 16 cache lines
      : "+r" (stride)
      : [load_a_cmd] "r" (15 | (next_fma_cmd << 49) | (uintptr_t)&a->x[i][k+16])
      , [load_b_cmd] "r" ((1ull << 52) | 15 | (uintptr_t)&b->x[k][j])
      , [wait_a_cmd] "K" (0)
      , [fma_cmd] "r" (fma_cmd)
      , [wait_matmul_cmd] "K" (7)
      : "memory"
    );
    fma_cmd = next_fma_cmd & ~1ull;
  }
  __asm volatile(
    "csrw tensor_load, %[load_b_cmd]\n" // 16 cache lines
    "csrwi tensor_wait, %[wait_a_cmd]\n"
    "csrw tensor_fma, %[fma_cmd]\n" // 512 cycles
    "csrw tensor_store, %[store_cmd]\n"
    : "+r" (stride)
    : [load_b_cmd] "r" ((1ull << 52) | 15 | (uintptr_t)&b->x[k][j])
    , [wait_a_cmd] "K" (0)
    , [fma_cmd] "r" (fma_cmd)
    , [wait_matmul_cmd] "K" (7)
    , [store_cmd] "r" ((3ull << 55) | (15ull << 51) | (uintptr_t)&c->x[i][j])
    : "memory"
  );
}

typedef struct {
  uint16_t impl;
  uint16_t shared_cached;
  int iters;
  matrix *a, *b, *c;
} kernel_args_t;

#include "play_kernel.h"

typedef enum kernel_impl_e {
#define ID(x) x
IMPLS(ID)
#undef ID
} kernel_impl_e;

#define PRV_U 0ull
#define ESR_SHIRE_REGION \
    0x0100340000ULL // Shire ESR Region is at region [21:20] == 2'b11 and [19:17] == 2'b010
#define ESR_SHIRE_FCC_CREDINC_0_REGNO  0x18
#define ESR_SHIRE_FCC_CREDINC_0_PROT   PRV_U
#define ESR_REGION_PROT_SHIFT \
    30 // Bits to shift to get the ESR Region Protection defined in bits [31:30]
#define ESR_REGION_SHIRE_SHIFT 22 // Bits to shift to get Shire, Shire is defined by bits [19:22]
#define ESR_SHIRE(shire, name)                              \
    ((ESR_SHIRE_REGION) |                                   \
     ((ESR_SHIRE_##name##_PROT) << ESR_REGION_PROT_SHIFT) | \
     ((shire) << ESR_REGION_SHIRE_SHIFT) | ((ESR_SHIRE_##name##_REGNO) << 3))

#define SEND_FCC(shire, thread, fcc, bitmask) \
    (*((volatile uint64_t *)ESR_SHIRE(shire, FCC_CREDINC_0) + (thread * 2) + fcc) = bitmask)
#define WAIT_FCC(fcc) __asm volatile("csrwi fcc, %0" : : "I"(fcc))

static inline __attribute__((always_inline)) int64_t syscall(
    uint64_t syscall, uint64_t arg1, uint64_t arg2, uint64_t arg3)
{
    register uint64_t a0 __asm("a0") = syscall;
    register uint64_t a1 __asm("a1") = arg1;
    register uint64_t a2 __asm("a2") = arg2;
    register uint64_t a3 __asm("a3") = arg3;

    __asm volatile("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a3) : "memory");

    return (int64_t)a0;
}

#define SYSCALL_CACHE_CONTROL 301

int entry(kernel_args_t* args) {
  if (args->shared_cached) {
    uint64_t hartid = get_hart_id();
    if (hartid & 1) {
      WAIT_FCC(0);
    } else {
      syscall(SYSCALL_CACHE_CONTROL, 0, 0, 0);
      SEND_FCC(0xFF, 1, 0, 1 << ((hartid >> 1) & 31));
    }
  }
  int iters = args->iters;
  switch (args->impl) {
  case kernel_impl_noop:
    break;
  case kernel_impl_zero_c:
    zero_c(args->c);
    break;
  case kernel_impl_copy_a_b_to_l2scp: {
    matrix* dst = (matrix*)0xbf800000;
    copy_to_l2scp(dst, args->a);
    copy_to_l2scp(dst + 1, args->b);
    break; }
  case kernel_impl_simple:
    do { matmul_simple(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_simple_0:
    do { matmul_simple_0(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_i:
    do { matmul_parallel_i(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_i_asm:
    void matmul_parallel_i_asm(matrix* a, matrix* b, matrix* c);
    do { matmul_parallel_i_asm(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_j:
    do { matmul_parallel_j(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_j_fixed:
    do { matmul_parallel_j_fixed(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_ij:
    do { matmul_parallel_ij(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_ij_b:
    do { matmul_parallel_ij_b(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_ij_asm:
    void matmul_parallel_ij_asm(matrix* a, matrix* b, matrix* c);
    do { matmul_parallel_ij_asm(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_ij_asm_b:
    void matmul_parallel_ij_asm_b(matrix* a, matrix* b, matrix* c);
    do { matmul_parallel_ij_asm_b(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_ij_2x2:
    do { matmul_parallel_ij_2x2(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_ij_2x2_b:
    do { matmul_parallel_ij_2x2_b(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_parallel_ij_asm_2x2_b:
    void matmul_parallel_ij_asm_2x2_b(matrix* a, matrix* b, matrix* c);
    do { matmul_parallel_ij_asm_2x2_b(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_vector:
    do { matmul_vector(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_vector_asm_b:
    void matmul_vector_asm_b(matrix* a, matrix* b, matrix* c);
    do { matmul_vector_asm_b(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_vector_asm_2x2_b:
    void matmul_vector_asm_2x2_b(matrix* a, matrix* b, matrix* c);
    do { matmul_vector_asm_2x2_b(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_vector_4x4:
    do { matmul_vector_4x4(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_vector_asm_4x4_b:
    void matmul_vector_asm_4x4_b(matrix* a, matrix* b, matrix* c);
    do { matmul_vector_asm_4x4_b(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_matmul_tensor:
    do { matmul_tensor(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_matmul_tensor_coop:
    do { matmul_tensor_coop(args->a, args->b, args->c); } while (--iters);
    break;
  case kernel_impl_matmul_tensor_v2:
    do { matmul_tensor_v2(args->a, args->b, args->c); } while (--iters);
    break;
  }
  return 0;
}
