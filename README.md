Requirements:
1. An ET-SoC-1 PCIe card
2. et-platform toolchain installed in usual `/opt/et` location
3. `ninja` and `gcc` installed

To use:
```
ninja play.bin
/opt/et/bin/dev_mngt_service -m DM_CMD_SET_MODULE_ACTIVE_POWER_MANAGEMENT -p 0
/opt/et/bin/dev_mngt_service -m DM_CMD_SET_FREQUENCY -f 650,400
./play.bin
```

Most matmul implementations get run four times, covering (source matrices from DRAM / L3 / L2, source matrices from L2Scp) x (L1D$ shared by both harts, L1D$ split per hart). The implementations which require tensor extensions only get run twice, as they require L1D$ to be split.

The implementations presented in the talk correspond to:
1. `matmul_simple` from `play_kernel.c` (this one takes a long time to run, so uncomment `kernel_impl_simple` in `play.c` to run it), from DRAM, shared L1
2. `matmul_parallel_i` and `matmul_parallel_j` and `matmul_parallel_j_fixed` from `play_kernel.c` and `matmul_parallel_i_asm` from `play_kernel_asm.s`, from DRAM, shared L1
3. `matmul_parallel_ij_asm_b` from `play_kernel_asm.s`, from DRAM, shared L1
4. `matmul_vector_asm_b` from `play_kernel_asm.s`, from DRAM, shared L1
5. `matmul_vector_asm_b` from `play_kernel_asm.s`, from L2Scp, shared L1
6. `matmul_vector_asm_2x2_b` from `play_kernel_asm.s`, from L2Scp, shared L1
7. `matmul_vector_asm_4x4_b` from `play_kernel_asm.s`, from L2Scp, shared L1
8. `matmul_tensor` from `play_kernel.c`, from L2Scp, split L1
9. `matmul_tensor_v2` from `play_kernel.c`, from L2Scp, split L1

File quick reference:
* `play.c` is the main host-side code
* `play_kernel.c` and `play_kernel_asm.s` are device-side code
* `rv_linker.c` is used at build-time for linking device-side code (nothing special here; I just didn't feel like using the binutils linker or the llvm linker)
