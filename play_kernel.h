#define IMPLS(X) \
  X(kernel_impl_noop), \
  X(kernel_impl_zero_c), \
  X(kernel_impl_copy_a_b_to_l2scp), \
  X(kernel_impl_simple), \
  X(kernel_impl_simple_0), \
  X(kernel_impl_parallel_i), \
  X(kernel_impl_parallel_i_asm), \
  X(kernel_impl_parallel_j), \
  X(kernel_impl_parallel_j_fixed), \
  X(kernel_impl_parallel_ij), \
  X(kernel_impl_parallel_ij_b), \
  X(kernel_impl_parallel_ij_asm), \
  X(kernel_impl_parallel_ij_asm_b), \
  X(kernel_impl_parallel_ij_2x2), \
  X(kernel_impl_parallel_ij_2x2_b), \
  X(kernel_impl_parallel_ij_asm_2x2_b), \
  X(kernel_impl_vector), \
  X(kernel_impl_vector_asm_b), \
  X(kernel_impl_vector_asm_2x2_b), \
  X(kernel_impl_vector_4x4), \
  X(kernel_impl_vector_asm_4x4_b), \
  X(kernel_impl_matmul_tensor), \
  X(kernel_impl_matmul_tensor_coop), \
  X(kernel_impl_matmul_tensor_v2), \

