#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <et_ioctl.h>
#include <esperanto/device-apis/operations-api/device_ops_api_spec.h>
#include <esperanto/device-apis/operations-api/device_ops_api_rpc_types.h>

#define FATAL(fmt, ...) do {fprintf(stderr, "FATAL ERROR: " fmt " (raised at %s:%d)\n",##__VA_ARGS__,__FILE__,__LINE__); exit(1);} while(0)

static const uint8_t rv_code[] = {
#include "link.h"
};

static uint64_t host_nanos64() {
  struct timespec ts;
  if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
    FATAL("Could not query time using clock_gettime");
  }
  return ts.tv_sec * 1000000000ull + ts.tv_nsec;
}

static uint16_t sq_push(int fd, struct cmn_header_t* msg, uint8_t flags) {
  struct cmd_desc msg_desc = {
    .cmd = msg,
    .size = msg->size,
    .flags = flags,
  };
  uint16_t tag = msg->tag_id = (uint16_t)rand();
  for (;;) {
    if (ioctl(fd, ETSOC1_IOCTL_PUSH_SQ, &msg_desc) < 0) {
      if (errno == EAGAIN) continue;
      FATAL("Could not issue ETSOC1_IOCTL_PUSH_SQ");
    }
    return tag;
  }
}


static void cq_pop_until(int fd, struct rsp_desc* dst, uint16_t kind, uint16_t tag) {
  for (;;) {
    if (ioctl(fd, ETSOC1_IOCTL_POP_CQ, dst) < 0) {
      if (errno == EAGAIN) continue;
      FATAL("Could not issue ETSOC1_IOCTL_POP_CQ");
    }
    struct cmn_header_t* hdr = (struct cmn_header_t*)dst->rsp;
    if (hdr->msg_id == kind && hdr->tag_id == tag) break;
  }
}

static uint16_t async_memcpy_from_device(int fd, void* dst, uint64_t src, size_t size) {
  struct {
    struct cmn_header_t header;
    struct dma_read_node node;
  } __attribute__((packed, aligned(8))) dma_cmd = {
    .header = {
      .size = sizeof(dma_cmd),
      .msg_id = DEV_OPS_API_MID_DEVICE_OPS_DMA_READLIST_CMD,
    },
    .node = {
      .dst_host_virt_addr = (uint64_t)(uintptr_t)dst,
      .src_device_phy_addr = src,
      .size = size,
    }
  };
  return sq_push(fd, &dma_cmd.header, CMD_DESC_FLAG_DMA);
}

static uint16_t async_memcpy_to_device(int fd, uint64_t dst, void* src, size_t size) {
  struct {
    struct cmn_header_t header;
    struct dma_write_node node;
  } __attribute__((packed, aligned(8))) dma_cmd = {
    .header = {
      .size = sizeof(dma_cmd),
      .msg_id = DEV_OPS_API_MID_DEVICE_OPS_DMA_WRITELIST_CMD,
    },
    .node = {
      .src_host_virt_addr = (uint64_t)(uintptr_t)src,
      .dst_device_phy_addr = dst,
      .size = size,
    }
  };
  return sq_push(fd, &dma_cmd.header, CMD_DESC_FLAG_DMA);
}

typedef struct execution_context_t {
    uint64_t type;
    uint64_t cycles;
    uint64_t hart_id;
    uint64_t sepc;
    uint64_t sstatus;
    uint64_t stval;
    uint64_t scause;
    int64_t user_error;
    uint64_t gpr[31];
} __attribute__((packed, aligned(64))) execution_context_t;

#define MM_SIZE 512

typedef struct matrix {
  float x[MM_SIZE][MM_SIZE];
} matrix;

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

const char* impl_names[] = {
#define ID(x) #x
IMPLS(ID)
#undef ID
};

typedef struct etdev_t {
  int fd;
  uint32_t dma_buf_size;
  char* dma_buf;
  struct rsp_desc rsp_desc;
  char rsp_buf[256];
} etdev_t;

static etdev_t* etdev_init(void) {
  int fd = open("/dev/et0_ops", O_RDWR | O_CLOEXEC);
  if (fd < 0) FATAL("Could not open PCIe device");

  uint64_t dma_size = 4u << 20;
  char* dma_buf = mmap(NULL, dma_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (dma_buf == MAP_FAILED) FATAL("Could not allocate %llu byte DMA buffer", (long long unsigned)dma_size);

  etdev_t* dev = (etdev_t*)malloc(sizeof(etdev_t));
  dev->fd = fd;
  dev->dma_buf_size = dma_size;
  dev->dma_buf = dma_buf;

  dev->rsp_desc.rsp = dev->rsp_buf;
  dev->rsp_desc.size = sizeof(dev->rsp_buf);
  dev->rsp_desc.cq_index = 0;

  return dev;
}

static void etdev_free(etdev_t* dev) {
  munmap(dev->dma_buf, dev->dma_buf_size);
  close(dev->fd);
  free(dev);
}

static void etdev_memcpy_h2d(etdev_t* dev, uint64_t dst, const void* src, size_t size) {
  if (size) {
    uint32_t dma_size = dev->dma_buf_size;
    char* dma_buf = dev->dma_buf;
    for (;;) {
      uint32_t chunk = dma_size >= size ? size : dma_size;
      memcpy(dma_buf, src, chunk);
      uint16_t tag = async_memcpy_to_device(dev->fd, dst, dma_buf, chunk);
      cq_pop_until(dev->fd, &dev->rsp_desc, DEV_OPS_API_MID_DEVICE_OPS_DMA_WRITELIST_RSP, tag);
      size -= chunk;
      if (size == 0) break;
      dst += chunk;
      src += chunk;
    }
  }
}

static char* etdev_peek_memory(etdev_t* dev, uint64_t addr, size_t size) {
  if (size > dev->dma_buf_size) FATAL("Cannot peek %llu bytes, as it exceeds DMA buffer size %llu", (long long unsigned)size, (long long unsigned)dev->dma_buf_size);
  uint16_t tag = async_memcpy_from_device(dev->fd, dev->dma_buf, addr, size);
  cq_pop_until(dev->fd, &dev->rsp_desc, DEV_OPS_API_MID_DEVICE_OPS_DMA_READLIST_RSP, tag);
  return dev->dma_buf;
}

void fill_m(matrix* m) {
  for (int32_t i = 0; i < MM_SIZE; ++i) {
    for (int32_t j = 0; j < MM_SIZE; ++j) {
      m->x[i][j] = 1 + (rand() & 7);
    }
  }
}

void mm_ref(matrix* a, matrix* b, matrix* c) {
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

int main() {
  matrix* cpu_ref = (matrix*)malloc(sizeof(matrix) * 3);
  matrix* cpu_a = cpu_ref;
  matrix* cpu_b = cpu_a + 1;
  matrix* cpu_c = cpu_b + 1;
  fill_m(cpu_a);
  fill_m(cpu_b);
  mm_ref(cpu_a, cpu_b, cpu_c);

  etdev_t* dev = etdev_init();

  struct dev_config dev_config;
  struct dram_info dram_info;
  if (ioctl(dev->fd, ETSOC1_IOCTL_GET_DEVICE_CONFIGURATION, &dev_config) < 0) FATAL("Could not issue ETSOC1_IOCTL_GET_DEVICE_CONFIGURATION");
  if (ioctl(dev->fd, ETSOC1_IOCTL_GET_USER_DRAM_INFO, &dram_info) < 0) FATAL("Could not issue ETSOC1_IOCTL_GET_USER_DRAM_INFO");

  printf("Device Config:\n  %u MB SCP, %u MB L2, %u MB L3\n  %u minions at %u Mhz, plus sync at shire #%u\n  %u MB of host-managed DRAM, starting at 0x%llx\n  %ux %u MB maximum DMA\n", (unsigned)(dev_config.total_scp_size >> 10), (unsigned)(dev_config.total_l2_size >> 10), (unsigned)(dev_config.total_l3_size >> 10), (unsigned)(32 * __builtin_popcountl(dev_config.cm_shire_mask)), (unsigned)dev_config.minion_boot_freq, (unsigned)dev_config.sync_min_shire_id, (unsigned)(dram_info.size >> 20), (unsigned long long)dram_info.base, (unsigned)dram_info.dma_max_elem_count, (unsigned)(dram_info.dma_max_elem_size >> 20));

  uint64_t code_pos = dram_info.base;
  uint64_t kernel_arg_pos = (code_pos + sizeof(rv_code) + 63) &~ 63ull;
  uint64_t bufs_pos = (kernel_arg_pos + sizeof(kernel_args_t) + 63) &~ 63ull;
  uint64_t gpu_a = bufs_pos;
  uint64_t gpu_b = gpu_a + sizeof(float) * MM_SIZE * MM_SIZE;
  uint64_t gpu_c = gpu_b + sizeof(float) * MM_SIZE * MM_SIZE;

  etdev_memcpy_h2d(dev, code_pos, rv_code, sizeof(rv_code));
  etdev_memcpy_h2d(dev, gpu_a, cpu_a, sizeof(float) * MM_SIZE * MM_SIZE);
  etdev_memcpy_h2d(dev, gpu_b, cpu_b, sizeof(float) * MM_SIZE * MM_SIZE);

  struct {
    struct device_ops_kernel_launch_cmd_t launch;
    kernel_args_t args;
  } __attribute__((packed, aligned(8))) launch_cmd = {
    .launch = {
      .command_info = {
        .cmd_hdr = {
          .size = sizeof(launch_cmd),
          .msg_id = DEV_OPS_API_MID_DEVICE_OPS_KERNEL_LAUNCH_CMD,
          .flags = CMD_FLAGS_KERNEL_LAUNCH_ARGS_EMBEDDED,
        }
      },
      .code_start_address = code_pos,
      .pointer_to_args = kernel_arg_pos,
      .shire_mask = 0xffffffff,
    },
    .args = {
      .impl = kernel_impl_noop,
      .iters = 1,
      .a = (matrix*)gpu_a,
      .b = (matrix*)gpu_b,
      .c = (matrix*)gpu_c,
    }
  };

  uint16_t tag = sq_push(dev->fd, &launch_cmd.launch.command_info.cmd_hdr, 0);
  cq_pop_until(dev->fd, &dev->rsp_desc, DEV_OPS_API_MID_DEVICE_OPS_KERNEL_LAUNCH_RSP, tag);
  struct device_ops_kernel_launch_rsp_t* krsp = (struct device_ops_kernel_launch_rsp_t*)dev->rsp_buf;
  if (krsp->status != DEV_OPS_API_KERNEL_LAUNCH_RESPONSE_KERNEL_COMPLETED) {
    FATAL("Failed to run kernel (status %u)", (unsigned)krsp->status);
  }
  uint64_t noop_dur = krsp->device_cmd_execute_dur;
  printf("Noop -> %llu cycles\n", (long long unsigned)noop_dur);

  launch_cmd.args.impl = kernel_impl_zero_c;
  tag = sq_push(dev->fd, &launch_cmd.launch.command_info.cmd_hdr, 0);
  cq_pop_until(dev->fd, &dev->rsp_desc, DEV_OPS_API_MID_DEVICE_OPS_KERNEL_LAUNCH_RSP, tag);
  if (krsp->status != DEV_OPS_API_KERNEL_LAUNCH_RESPONSE_KERNEL_COMPLETED) {
    FATAL("Failed to run kernel (status %u)", (unsigned)krsp->status);
  }
  printf("Zero C -> %llu cycles\n", (long long unsigned)krsp->device_cmd_execute_dur);

  launch_cmd.args.impl = kernel_impl_copy_a_b_to_l2scp;
  tag = sq_push(dev->fd, &launch_cmd.launch.command_info.cmd_hdr, 0);
  cq_pop_until(dev->fd, &dev->rsp_desc, DEV_OPS_API_MID_DEVICE_OPS_KERNEL_LAUNCH_RSP, tag);
  if (krsp->status != DEV_OPS_API_KERNEL_LAUNCH_RESPONSE_KERNEL_COMPLETED) {
    FATAL("Failed to run kernel (status %u)", (unsigned)krsp->status);
  }
  printf("Copy A/B -> %llu cycles\n", (long long unsigned)krsp->device_cmd_execute_dur);

  kernel_impl_e mm_impls[] = {
    kernel_impl_zero_c,
    //kernel_impl_simple,
    //kernel_impl_simple_0,
    kernel_impl_parallel_i,
    kernel_impl_parallel_i_asm,
    kernel_impl_parallel_j,
    kernel_impl_parallel_j_fixed,
    kernel_impl_parallel_ij,
    kernel_impl_parallel_ij_b,
    kernel_impl_parallel_ij_asm,
    kernel_impl_parallel_ij_asm_b,
    kernel_impl_parallel_ij_2x2,
    kernel_impl_parallel_ij_2x2_b,
    kernel_impl_parallel_ij_asm_2x2_b,
    kernel_impl_vector,
    kernel_impl_vector_asm_b,
    kernel_impl_vector_asm_2x2_b,
    kernel_impl_vector_4x4,
    kernel_impl_vector_asm_4x4_b,
    kernel_impl_matmul_tensor,
    kernel_impl_matmul_tensor_coop,
    kernel_impl_matmul_tensor_v2,
  };
  const char* mem_names[] = {
    "Uncached",
    "DRAM / L3",
    "L2Scp",
  };
  for (uint32_t shared_cached = 0; shared_cached < 2; ++shared_cached) {
    launch_cmd.args.shared_cached = shared_cached;
    for (uint32_t mem_type = 1; mem_type < 3; ++mem_type) {
      printf("--- From %s, %s ---\n", mem_names[mem_type], shared_cached ? "shared L1" : "split L1");
      switch (mem_type) {
      case 0:
        launch_cmd.args.a = (matrix*)(gpu_a | 0x4000000000ULL);
        launch_cmd.args.b = (matrix*)(gpu_b | 0x4000000000ULL);
        break;
      case 1:
        launch_cmd.args.a = (matrix*)gpu_a;
        launch_cmd.args.b = (matrix*)gpu_b;
        break;
      case 2:
        launch_cmd.args.a = (matrix*)0xbf800000;
        launch_cmd.args.b = (matrix*)(0xbf800000 + sizeof(matrix));
        break;
      }
      for (size_t i = 0; i < sizeof(mm_impls)/sizeof(*mm_impls); ++i) {
        if (shared_cached && mm_impls[i] >= kernel_impl_matmul_tensor) continue;
        launch_cmd.args.impl = kernel_impl_zero_c;
        tag = sq_push(dev->fd, &launch_cmd.launch.command_info.cmd_hdr, 0);
        cq_pop_until(dev->fd, &dev->rsp_desc, DEV_OPS_API_MID_DEVICE_OPS_KERNEL_LAUNCH_RSP, tag);
        if (krsp->status != DEV_OPS_API_KERNEL_LAUNCH_RESPONSE_KERNEL_COMPLETED) {
          FATAL("Failed to run kernel (status %u)", (unsigned)krsp->status);
        }

        launch_cmd.args.iters = 1;
        launch_cmd.args.impl = mm_impls[i];
        uint64_t t0 = host_nanos64();
        tag = sq_push(dev->fd, &launch_cmd.launch.command_info.cmd_hdr, 0);
        cq_pop_until(dev->fd, &dev->rsp_desc, DEV_OPS_API_MID_DEVICE_OPS_KERNEL_LAUNCH_RSP, tag);
        uint64_t t1 = host_nanos64();
        if (krsp->status != DEV_OPS_API_KERNEL_LAUNCH_RESPONSE_KERNEL_COMPLETED) {
          FATAL("Failed to run kernel (status %u)", (unsigned)krsp->status);
        }
        long long unsigned wall = t1 - t0;
        if (wall < 200000000) {
          launch_cmd.args.iters = (200000000 / wall) + 1;
          t0 = host_nanos64();
          tag = sq_push(dev->fd, &launch_cmd.launch.command_info.cmd_hdr, 0);
          cq_pop_until(dev->fd, &dev->rsp_desc, DEV_OPS_API_MID_DEVICE_OPS_KERNEL_LAUNCH_RSP, tag);
          t1 = host_nanos64();
          if (krsp->status != DEV_OPS_API_KERNEL_LAUNCH_RESPONSE_KERNEL_COMPLETED) {
            FATAL("Failed to run kernel (status %u)", (unsigned)krsp->status);
          }
          wall = t1 - t0;
        }
        long long unsigned dur = krsp->device_cmd_execute_dur;
        wall = (long long unsigned)((double)wall * (1. - (double)noop_dur / (double)dur));
        dur -= noop_dur;      
        wall = (long long unsigned)((double)dur * (1e9 / 650e6)); // Assume 650 MHz
        matrix* gpu_res = (matrix*)etdev_peek_memory(dev, gpu_c, sizeof(matrix));
        bool ok = memcmp(gpu_res, cpu_c, sizeof(matrix)) == 0;
        printf("Matmul impl %s -> %llu cycles, %.1f ms wall (%.1f Mhz), %.5g GFLOPs [%s, n=%d]\n",
          impl_names[mm_impls[i]], dur / launch_cmd.args.iters, (double)wall * 1e-6, (double)dur / (double)wall * 1e3, (double)(2. * MM_SIZE * MM_SIZE * MM_SIZE * launch_cmd.args.iters) / (double)wall,
          ok ? "OK" : "Wrong", launch_cmd.args.iters);
      }
    }
  }
  
  free(cpu_ref);
  etdev_free(dev);
  return 0;
}
