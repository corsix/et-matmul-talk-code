.option nopic

.section .text.matmul_parallel_i_asm, "ax", @progbits
.balign 32
.global matmul_parallel_i_asm
.type matmul_parallel_i_asm, @function
matmul_parallel_i_asm:
  csrr t5, hartid
  li t6, 512
  bge t5, t6, .L_matmul_parallel_i_asm_done
  slli t5, t5, 11
  add a0, a0, t5 # absorb i onto a
  add a2, a2, t5 # absorb i onto c
  li t3, 2048 # constant
  add t0, a0, t3 # a+MM_SIZE
  add t4, a2, t3 # c+MM_SIZE
.L_matmul_parallel_i_asm_j_loop:
  fmv.w.x f0, zero
  mv t1, a0 # a+k
  mv t2, a1 # b+k
.L_matmul_parallel_i_asm_k_loop:
  flw      f1, 0(t1)
  flw      f2, 0(t2)
  addi     t1, t1, 4
  fsgnjx.s f3, f1, f2
  add      t2, t2, t3
  fmadd.s  f0, f1, f2, f0
  bne      t1, t0, .L_matmul_parallel_i_asm_k_loop
  fsw f0, 0(a2)
  addi a2, a2, 4 # step j on c
  addi a1, a1, 4 # step j on b
  bne a2, t4, .L_matmul_parallel_i_asm_j_loop
.L_matmul_parallel_i_asm_done:
  ret
  .size	matmul_parallel_i_asm, .-matmul_parallel_i_asm

.section .text.matmul_parallel_ij_asm, "ax", @progbits
.balign 32
.global matmul_parallel_ij_asm
.type matmul_parallel_ij_asm, @function
matmul_parallel_ij_asm:
  csrr t5, hartid
  andi t6, t5, ~511
  andi t5, t5, 511
  add a1, a1, t6 # absorb j onto b
  slli t5, t5, 11
  add a2, a2, t6 # absorb j onto c
  add a0, a0, t5 # absorb i onto a
  add a2, a2, t5 # absorb i onto c
  li t3, 2048 # constant
  add t0, a0, t3 # a+MM_SIZE
  addi t4, a2, 512 # c+chunk
  .word 0x13
.L_matmul_parallel_ij_asm_j_loop:
  fmv.w.x f0, zero
  mv t1, a0 # a+k
  mv t2, a1 # b+k
.L_matmul_parallel_ij_asm_k_loop:
  flw      f1, 0(t1)
  flw      f2, 0(t2)
  addi     t1, t1, 4
  fsgnjx.s f3, f1, f2
  add      t2, t2, t3
  fmadd.s  f0, f1, f2, f0
  bne      t1, t0, .L_matmul_parallel_ij_asm_k_loop
  fsw f0, 0(a2)
  addi a2, a2, 4 # step j on c
  addi a1, a1, 4 # step j on b
  bne a2, t4, .L_matmul_parallel_ij_asm_j_loop
  ret
  .size	matmul_parallel_ij_asm, .-matmul_parallel_ij_asm

.section .text.matmul_parallel_ij_asm_b, "ax", @progbits
.balign 32
.global matmul_parallel_ij_asm_b
.type matmul_parallel_ij_asm_b, @function
matmul_parallel_ij_asm_b:
  csrr t6, hartid
  srli t5, t6, 2
  andi t6, t6, 3
  slli t6, t6, 9
  add a1, a1, t6 # absorb j onto b
  slli t5, t5, 11
  add a2, a2, t6 # absorb j onto c
  add a0, a0, t5 # absorb i onto a
  add a2, a2, t5 # absorb i onto c
  li t3, 2048 # constant
  add t0, a0, t3 # a+MM_SIZE
  addi t4, a2, 512 # c+chunk
  c.nop
.L_matmul_parallel_ij_asm_j_loop_b:
  fmv.w.x f0, zero
  mv t1, a0 # a+k
  mv t2, a1 # b+k
.L_matmul_parallel_ij_asm_k_loop_b:
  flw      f1, 0(t1)
  flw      f2, 0(t2)
  addi     t1, t1, 4
  fsgnjx.s f3, f1, f2
  add      t2, t2, t3
  fmadd.s  f0, f1, f2, f0
  bne      t1, t0, .L_matmul_parallel_ij_asm_k_loop_b
  fsw f0, 0(a2)
  addi a2, a2, 4 # step j on c
  addi a1, a1, 4 # step j on b
  bne a2, t4, .L_matmul_parallel_ij_asm_j_loop_b
  ret
  .size	matmul_parallel_ij_asm_b, .-matmul_parallel_ij_asm_b

.section .text.matmul_parallel_ij_asm_2x2_b, "ax", @progbits
.balign 32
.global matmul_parallel_ij_asm_2x2_b
.type matmul_parallel_ij_asm_2x2_b, @function
matmul_parallel_ij_asm_2x2_b:
  csrr t6, hartid
  srli t5, t6, 3
  andi t6, t6, 7
  slli t6, t6, 8
  add a1, a1, t6 # absorb j onto b
  slli t5, t5, 12
  add a2, a2, t6 # absorb j onto c
  add a0, a0, t5 # absorb i onto a
  add a2, a2, t5 # absorb i onto c
  li t3, 2048 # constant
  c.nop
  add t0, a0, t3 # a+MM_SIZE
  addi t4, a2, 256 # c+chunk
.L_matmul_parallel_ij_asm_2x2_j_loop_b:
  fmv.w.x f0, zero # x00
  fmv.w.x f1, zero # x01
  fmv.w.x f2, zero # x10
  fmv.w.x f3, zero # x11
  mv t1, a0 # a+k
  mv t2, a1 # b+k
.L_matmul_parallel_ij_asm_2x2_k_loop_b:
  flw f4, 0(t1) # a00
  flw f8, 0(t2) # b00
  flw f9, 4(t2) # b01
  add a3, t1, t3
  flw f6, 0(a3) # a10
  flw f5, 4(t1) # a01
  add t2, t2, t3
  flw f10, 0(t2) # b10
  flw f11, 4(t2) # b11
  flw f7, 4(a3) # a11
  addi t1, t1, 8
  add t2, t2, t3
  fsgnjx.s f31, f4, f8
  fsgnjx.s f31, f9, f6
  fmadd.s  f0, f4, f8, f0
  fmadd.s  f1, f4, f9, f1
  fmadd.s  f2, f6, f8, f2
  fmadd.s  f3, f6, f9, f3
  fsgnjx.s f31, f5, f10
  fsgnjx.s f31, f11, f7
  fmadd.s  f0, f5, f10, f0
  fmadd.s  f1, f5, f11, f1
  fmadd.s  f2, f7, f10, f2
  fmadd.s  f3, f7, f11, f3
  bne      t1, t0, .L_matmul_parallel_ij_asm_2x2_k_loop_b
  fsw f0, 0(a2)
  fsw f1, 4(a2)
  add a3, a2, t3
  fsw f2, 0(a3)
  fsw f3, 4(a3)
  addi a2, a2, 8 # step j on c
  addi a1, a1, 8 # step j on b
  bne a2, t4, .L_matmul_parallel_ij_asm_2x2_j_loop_b
  ret
  .size	matmul_parallel_ij_asm_2x2_b, .-matmul_parallel_ij_asm_2x2_b

.section .text.matmul_vector_asm_b, "ax", @progbits
.balign 32
.global matmul_vector_asm_b
.type matmul_vector_asm_b, @function
matmul_vector_asm_b:
  csrr t6, hartid
  srli t5, t6, 2
  andi t6, t6, 3
  slli t6, t6, 9
  add a1, a1, t6 # absorb j onto b
  slli t5, t5, 11
  add a2, a2, t6 # absorb j onto c
  add a0, a0, t5 # absorb i onto a
  add a2, a2, t5 # absorb i onto c
  li t3, 2048 # constant
  c.nop
  add t0, a0, t3 # a+MM_SIZE
  addi t4, a2, 512 # c+chunk
.L_matmul_vector_asm_j_loop_b:
  fmv.w.x f0, zero # x00
  mv t1, a0 # a+k
  mv t2, a1 # b+k
.L_matmul_vector_asm_k_loop_b:
  fbc.ps f4, 0(t1) # a00
  flw.ps f8, 0(t2) # b00
  addi t1, t1, 4
  fsgnjx.ps f31, f4, f8
  add t2, t2, t3
  fmadd.ps  f0, f4, f8, f0
  bne      t1, t0, .L_matmul_vector_asm_k_loop_b
  fsw.ps f0, 0(a2)
  addi a2, a2, 32 # step j on c
  addi a1, a1, 32 # step j on b
  bne a2, t4, .L_matmul_vector_asm_j_loop_b
  ret
  .size	matmul_vector_asm_b, .-matmul_vector_asm_b

.section .text.matmul_vector_asm_2x2_b, "ax", @progbits
.balign 32
.global matmul_vector_asm_2x2_b
.type matmul_vector_asm_2x2_b, @function
matmul_vector_asm_2x2_b:
  csrr t6, hartid
  srli t5, t6, 3
  andi t6, t6, 7
  slli t6, t6, 8
  add a1, a1, t6 # absorb j onto b
  slli t5, t5, 12
  add a2, a2, t6 # absorb j onto c
  add a0, a0, t5 # absorb i onto a
  add a2, a2, t5 # absorb i onto c
  li t3, 2048 # constant
  c.nop
  add t0, a0, t3 # a+MM_SIZE
  addi t4, a2, 256 # c+chunk
.L_matmul_vector_asm_2x2_j_loop_b:
  fmv.w.x f0, zero # x00
  fmv.w.x f1, zero # x01
  fmv.w.x f2, zero # x10
  fmv.w.x f3, zero # x11
  mv t1, a0 # a+k
  mv t2, a1 # b+k
.L_matmul_vector_asm_2x2_k_loop_b:
  fbc.ps f4, 0(t1) # a00
  flw.ps f8, 0(t2) # b00
  flw.ps f9, 32(t2) # b01
  add a3, t1, t3
  fbc.ps f6, 0(a3) # a10
  fbc.ps f5, 4(t1) # a01
  add t2, t2, t3
  flw.ps f10, 0(t2) # b10
  flw.ps f11, 32(t2) # b11
  fbc.ps f7, 4(a3) # a11
  addi t1, t1, 8
  add t2, t2, t3
  fsgnjx.ps f31, f4, f8
  fsgnjx.ps f31, f9, f6
  fmadd.ps  f0, f4, f8, f0
  fmadd.ps  f1, f4, f9, f1
  fmadd.ps  f2, f6, f8, f2
  fmadd.ps  f3, f6, f9, f3
  fsgnjx.ps f31, f5, f10
  fsgnjx.ps f31, f11, f7
  fmadd.ps  f0, f5, f10, f0
  fmadd.ps  f1, f5, f11, f1
  fmadd.ps  f2, f7, f10, f2
  fmadd.ps  f3, f7, f11, f3
  bne      t1, t0, .L_matmul_vector_asm_2x2_k_loop_b
  fsw.ps f0, 0(a2)
  fsw.ps f1, 32(a2)
  add a3, a2, t3
  fsw.ps f2, 0(a3)
  fsw.ps f3, 32(a3)
  addi a2, a2, 64 # step j on c
  addi a1, a1, 64 # step j on b
  bne a2, t4, .L_matmul_vector_asm_2x2_j_loop_b
  ret
  .size	matmul_vector_asm_2x2_b, .-matmul_vector_asm_2x2_b

.section .text.matmul_vector_asm_4x4_b, "ax", @progbits
.balign 32
.global matmul_vector_asm_4x4_b
.type matmul_vector_asm_4x4_b, @function
matmul_vector_asm_4x4_b:
  csrr a4, hartid
  srli t5, a4, 4
  andi a4, a4, 15
  slli a4, a4, 7
  add a1, a1, a4 # absorb j onto b
  slli t5, t5, 13
  add a2, a2, a4 # absorb j onto c
  add a0, a0, t5 # absorb i onto a
  add a2, a2, t5 # absorb i onto c
  li a7, 4096
  srli t3, a7, 1 # constant
  add a0, a0, t3
  add a1, a1, t3
  add t0, a0, t3 # a+MM_SIZE
  fbci.pi f0, 0
  fbci.pi f1, 0
  fbci.pi f2, 0
  fbci.pi f3, 0
  fbci.pi f4, 0
  fbci.pi f5, 0
  fbci.pi f6, 0
  fbci.pi f7, 0
  fbci.pi f8, 0
  fbci.pi f9, 0
  fbci.pi f10, 0
  fbci.pi f11, 0
  fbci.pi f12, 0
  fbci.pi f13, 0
  fbci.pi f14, 0
  fbci.pi f15, 0
.L_matmul_vector_asm_4x4_k_loop_b:
  fbc.ps f16, -2048(a0)
  flw.ps f17, -2048(a1)
  flw.ps f18, -2016(a1)
  flw.ps f19, -1984(a1)
  flw.ps f20, -1952(a1)
  fbc.ps f21, 0(a0)
  add a5, a0, a7
  fbc.ps f22, -2048(a5)
  fbc.ps f23, 0(a5)
  fbc.ps f24, -2044(a0)
  flw.ps f25, 0(a1)
  flw.ps f26, 32(a1)
  flw.ps f27, 64(a1)
  flw.ps f28, 96(a1)
  fbc.ps f29, 4(a0)
  fbc.ps f30, -2044(a5)
  fbc.ps f31, 4(a5)
.option push
.option norvc
  add a3, a1, a7
.option pop
  fmadd.ps f0, f16, f17, f0
  fmadd.ps f1, f16, f18, f1
  fmadd.ps f2, f16, f19, f2
  fmadd.ps f3, f16, f20, f3
  fbc.ps f16, -2040(a0)
  fmadd.ps f4, f21, f17, f4
  fmadd.ps f5, f21, f18, f5
  fmadd.ps f6, f21, f19, f6
  fmadd.ps f7, f21, f20, f7
  flw.ps f21, -2048(a3)
  fmadd.ps f8, f22, f17, f8
  fmadd.ps f9, f22, f18, f9
  fmadd.ps f10, f22, f19, f10
  fmadd.ps f11, f22, f20, f11
  flw.ps f22, -2016(a3)
  fmadd.ps f12, f23, f17, f12
  flw.ps f17, -1984(a3)
  fmadd.ps f13, f23, f18, f13
  flw.ps f18, -1952(a3)
  fmadd.ps f14, f23, f19, f14
  fbc.ps f19, 8(a0)
  fmadd.ps f15, f23, f20, f15
  fbc.ps f20, -2040(a5)
  fbc.ps f23, 8(a5)
  fmadd.ps f0, f24, f25, f0
  fmadd.ps f1, f24, f26, f1
  fmadd.ps f2, f24, f27, f2
  fmadd.ps f3, f24, f28, f3
  fbc.ps f24, -2036(a0)
  fmadd.ps f4, f29, f25, f4
  fmadd.ps f5, f29, f26, f5
  fmadd.ps f6, f29, f27, f6
  fmadd.ps f7, f29, f28, f7
  flw.ps f29, 0(a3)
  fmadd.ps f8, f30, f25, f8
  fmadd.ps f9, f30, f26, f9
  fmadd.ps f10, f30, f27, f10
  fmadd.ps f11, f30, f28, f11
  flw.ps f30, 32(a3)
  fmadd.ps f12, f31, f25, f12
  flw.ps f25, 64(a3)
  fmadd.ps f13, f31, f26, f13
  flw.ps f26, 96(a3)
  fmadd.ps f14, f31, f27, f14
  fbc.ps f27, 12(a0)
  fmadd.ps f15, f31, f28, f15
  fbc.ps f28, -2036(a5)
  fbc.ps f31, 12(a5)
  fmadd.ps f0, f16, f21, f0
  fmadd.ps f1, f16, f22, f1
  fmadd.ps f2, f16, f17, f2
  fmadd.ps f3, f16, f18, f3
  fmadd.ps f4, f19, f21, f4
  fmadd.ps f5, f19, f22, f5
  fmadd.ps f6, f19, f17, f6
  fmadd.ps f7, f19, f18, f7
  fmadd.ps f8, f20, f21, f8
  fmadd.ps f9, f20, f22, f9
  fmadd.ps f10, f20, f17, f10
  fmadd.ps f11, f20, f18, f11
  fmadd.ps f12, f23, f21, f12
  fmadd.ps f13, f23, f22, f13
  fmadd.ps f14, f23, f17, f14
  fmadd.ps f15, f23, f18, f15
  fmadd.ps f0, f24, f29, f0
  fmadd.ps f1, f24, f30, f1
  fmadd.ps f2, f24, f25, f2
  fmadd.ps f3, f24, f26, f3
  fmadd.ps f4, f27, f29, f4
  fmadd.ps f5, f27, f30, f5
  fmadd.ps f6, f27, f25, f6
  fmadd.ps f7, f27, f26, f7
  fmadd.ps f8, f28, f29, f8
  fmadd.ps f9, f28, f30, f9
  fmadd.ps f10, f28, f25, f10
  fmadd.ps f11, f28, f26, f11
  fmadd.ps f12, f31, f29, f12
  fmadd.ps f13, f31, f30, f13
  fmadd.ps f14, f31, f25, f14
  fmadd.ps f15, f31, f26, f15
  add a1, a3, a7
  addi a0, a0, 16
  
  #fsgnjx.ps f31, f4, f8
  #fsgnjx.ps f31, f9, f6
  bne      a0, t0, .L_matmul_vector_asm_4x4_k_loop_b

  fsw.ps f0, 0(a2)
  fsw.ps f1, 32(a2)
  fsw.ps f2, 64(a2)
  fsw.ps f3, 96(a2)
  add a3, a2, a7
  fsw.ps f4, -2048(a3)
  fsw.ps f5, -2016(a3)
  fsw.ps f6, -1984(a3)
  fsw.ps f7, -1952(a3)
  fsw.ps f8, 0(a3)
  fsw.ps f9, 32(a3)
  fsw.ps f10, 64(a3)
  fsw.ps f11, 96(a3)
  add a3, a3, t3
  fsw.ps f12, 0(a3)
  fsw.ps f13, 32(a3)
  fsw.ps f14, 64(a3)
  fsw.ps f15, 96(a3)
  ret
  .size	matmul_vector_asm_4x4_b, .-matmul_vector_asm_4x4_b
