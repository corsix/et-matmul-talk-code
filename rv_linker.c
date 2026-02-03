#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FATAL(fmt, ...) do {fprintf(stderr, "FATAL ERROR: " fmt " (raised at %s:%d)\n",##__VA_ARGS__,__FILE__,__LINE__); exit(1);} while(0)

typedef struct Elf64_Ehdr {
  uint8_t  e_ident[16];
  uint16_t e_type;
  uint16_t e_machine;
  uint32_t e_version;
  uint64_t e_entry;
  uint64_t e_phoff;
  uint64_t e_shoff;
  uint32_t e_flags;
  uint16_t e_ehsize;
  uint16_t e_phentsize;
  uint16_t e_phnum;
  uint16_t e_shentsize;
  uint16_t e_shnum;
  uint16_t e_shstrndx;
} Elf64_Ehdr;

#define EI_CLASS    4
#define ELFCLASS64  2
#define EI_DATA     5
#define ELFDATA2LSB 1
#define EI_VERSION  6
#define EV_CURRENT  1

#define ET_REL 1

#define EM_RISCV 243

#define EF_RISCV_RVC 1
#define EF_RISCV_FLOAT_ABI_SINGLE 2

typedef struct Elf64_Sym {
  uint32_t st_name;
  uint8_t  st_info;
  uint8_t  st_other; // low 2 bits used, remaining 6 spare
  uint16_t st_shndx;
  uint64_t st_value; // could repurpose high 32 bits
  uint64_t st_size; // can repurpose entirely?
} Elf64_Sym;

#define STO_SYM_WANTED_REGULAR  4 // Defined by us, not ELF
#define STO_SYM_WANTED_GP_RELOC 8 // Defined by us, not ELF

#define SHN_UNDEF  0
#define SHN_ABS    0xfff1

#define STB_LOCAL  0
#define STB_GLOBAL 1

#define STT_FUNC   2

typedef struct Elf64_Rela {
  uint64_t r_offset; // Reducible to 32 bits? Use spare 32 bits as post relaxation offset?
  uint64_t r_info; // 8 bit type, 24 bit spare, 32 bit symbol index
  int64_t  r_addend; // Reducible to 32 bits?
} Elf64_Rela;

#define R_RISCV_NONE 0
#define R_RISCV_64 2
#define R_RISCV_RELATIVE 3
#define R_RISCV_COPY 4
#define R_RISCV_JUMP_SLOT 5
#define R_RISCV_IRELATIVE 58
#define R_RISCV_BRANCH 16
#define R_RISCV_JAL 17
#define R_RISCV_CALL 18
#define R_RISCV_CALL_PLT 19
#define R_RISCV_GOT_HI20 20
#define R_RISCV_PCREL_HI20 23
#define R_RISCV_PCREL_LO12_I 24
#define R_RISCV_PCREL_LO12_S 25
#define R_RISCV_ADD8 33
#define R_RISCV_ADD16 34
#define R_RISCV_ADD32 35
#define R_RISCV_ADD64 36
#define R_RISCV_SUB8 37
#define R_RISCV_SUB16 38
#define R_RISCV_SUB32 39
#define R_RISCV_SUB64 40
#define R_RISCV_ALIGN 43
#define R_RISCV_RVC_BRANCH 44
#define R_RISCV_RVC_JUMP 45
#define R_RISCV_RELAX 51
#define R_RISCV_SUB6 52
#define R_RISCV_SET6 53
#define R_RISCV_SET8 54
#define R_RISCV_SET16 55
#define R_RISCV_SET32 56
#define R_RISCV_32_PCREL 57
#define R_RISCV_PLT32 59
#define R_RISCV_SET_ULEB128 60
#define R_RISCV_SUB_ULEB128 61

#define R_RISCV_RELAX_MARKER 128 // Ours, not standard

typedef struct Elf64_Shdr {
  uint32_t sh_name;
  uint32_t sh_type;
  uint64_t sh_flags; // Probably only want SHF_EXECINSTR from here, rest repurposable
  uint64_t sh_addr; // Repurposed to hold layout position
  uint64_t sh_offset;
  uint64_t sh_size;
  uint32_t sh_link;
  uint32_t sh_info;
  uint64_t sh_addralign; // Can be reduced down to three bits (1/2/4/8/16/32/64), rest repurposable
  uint64_t sh_entsize; // Can be thrown away after initial validation
} Elf64_Shdr;

#define SHT_SYMTAB 2
#define SHT_RELA   4
#define SHT_REL    9

#define SHF_RELAXABLE_RELOCS 1 // Defined by us, not ELF
#define SHF_SORTED_RELOCS    2 // Defined by us, not ELF
#define SHF_EXECINSTR        4

typedef struct section_xtra_t {
  uint16_t file_index;
  uint16_t relocs_section_index; // file-local
  uint32_t render_order; // or 0 if not used
} section_xtra_t;

#define SECTION_RENDER_ORDER_CODE 0x40000000
#define SECTION_RENDER_ORDER_GP   0x80000000
#define SECTION_RENDER_ORDER_DATA 0xC0000000

#define SECTION_RENDER_ORDER_ALIGN_SHIFT 27

typedef struct input_file_t {
  const char* path;
  uint32_t first_section;
  uint32_t first_symbol;
  const Elf64_Ehdr* ehdr;
  Elf64_Sym* syms;
  Elf64_Shdr* sects;
  const Elf64_Shdr* symtab;
  size_t file_size;
} input_file_t;

typedef struct sym_hash_table_t {
  uint32_t mask;
  uint64_t* entries;
} sym_hash_table_t;

typedef struct linker_ctx_t {
  input_file_t* input_files;
  section_xtra_t* sections;
  uint64_t root_sym;
  uint32_t n_rendered_sections;
  uint16_t n_input_files;
  uint8_t ctx_flags;
  sym_hash_table_t globals;
} linker_ctx_t;

#define CTX_FLAG_SEEN_RVC 1
#define CTX_FLAG_WANT_GP 2

static input_file_t* sym_input_file(linker_ctx_t* ctx, uint32_t sym_idx) {
  input_file_t* files = ctx->input_files;
  uint32_t n_files = ctx->n_input_files;
  // Invariants: files[0].first_symbol <= sym_idx < files[n_files - 1].first_symbol
  while (n_files >= 2) {
    uint32_t mid = n_files / 2;
    if ((uint32_t)files[mid].first_symbol <= sym_idx) {
      files += mid;
      n_files -= mid;
    } else {
      n_files = mid;
    }
  }
  return files;
}

static uint32_t str_hash(const char* s) {
  uint32_t hash = 1;
  char c;
  do {
    c = *s++;
    hash += (unsigned char)c;
    hash += hash << 10;
    hash ^= hash >> 6;
  } while (c);
  hash += hash << 3;
  hash ^= hash >> 11;
  hash += hash << 15;
  return hash;
}

static void table_insert(sym_hash_table_t* table, uint64_t kv) {
  uint32_t mask = table->mask;
  uint64_t* entries = table->entries;
  for (uint32_t d = 0;; ++d) {
    uint32_t idx = ((uint32_t)kv + d) & mask;
    uint64_t slot = entries[idx];
    if (!slot) {
      entries[idx] = kv;
      return;
    } else {
      uint32_t d2 = (idx - (uint32_t)slot) & mask;
      if (d2 < d) {
        entries[idx] = kv;
        kv = slot;
        d = d2;
      }
    }
  }
}

static uint64_t globals_lookup(linker_ctx_t* ctx, const char* name) {
  uint32_t n_found = 0;
  uint32_t name_hash = str_hash(name);
  uint32_t mask = ctx->globals.mask;
  uint64_t* entries = ctx->globals.entries;
  uint32_t d = 0;
  uint64_t found;
  for (;; ++d) {
    uint32_t idx = ((uint32_t)name_hash + d) & mask;
    uint64_t slot = entries[idx];
    if (!slot) break;
    if ((uint32_t)slot == name_hash) {
      uint32_t v = slot >> 32;
      input_file_t* f = sym_input_file(ctx, v);
      uint64_t str_base = f->sects[f->symtab->sh_link].sh_offset;
      const Elf64_Sym* sym = &f->syms[v -= f->first_symbol];
      if (strcmp(name, (const char*)f->ehdr + str_base + sym->st_name) == 0) {
        uint64_t f_idx = f - ctx->input_files;
        found = v | (f_idx << 32);
        ++n_found;
      }
    } else if (((idx - (uint32_t)slot) & mask) < d) {
      break;
    }
  }
  if (n_found == 0) {
    FATAL("Symbol %s is not defined in any input files", name);
  } else if (n_found != 1) {
    FATAL("Symbol %s is defined in multiple input files", name);
  }
  return found;
}

static bool write_all(int fd, char* buf, size_t n) {
  while (n) {
    ssize_t s = write(fd, buf, n);
    if (s >= 0) {
      n -= (size_t)s;
      buf += s;
      if (s == 0) return false;
    } else if (errno != EINTR) {
      return false;
    }
  }
  return true;
}

static input_file_t* read_input_elf(input_file_t* dst, const char* path, uint32_t* n_global_out) {
  int fd = open(path, O_RDONLY | O_CLOEXEC);
  if (fd < 0) FATAL("Could not open file %s", path);

  size_t sz = 0;
  size_t capacity = 0;
  {
    struct stat st;
    if (fstat(fd, &st) == 0) capacity = st.st_size + 1;
  }
  if (capacity < 64) capacity = 64;
  char* buffer = malloc(capacity);
  for (;;) {
    ssize_t n = read(fd, buffer + sz, capacity - sz);
    if (n >= 0) {
      sz += (size_t)n;
      if (sz >= capacity) {
        capacity += (capacity >> 1);
        buffer = realloc(buffer, capacity);
      }
      if (n == 0) break;
    } else if (errno != EINTR) {
      FATAL("Could not read %s", path);
    }
  }
  buffer[sz] = '\0'; // Ensures any string we read is nul-terminated.

  Elf64_Ehdr* ehdr = (Elf64_Ehdr*)buffer;
  if (sz < sizeof(*ehdr)
  || memcmp(ehdr->e_ident, "\177ELF", 4) != 0
  || ehdr->e_ident[EI_VERSION] != EV_CURRENT
  || ehdr->e_version != EV_CURRENT) {
    FATAL("File %s does not start with an ELF header", path);
  }
  if (ehdr->e_ident[EI_CLASS] != ELFCLASS64
  || ehdr->e_ident[EI_DATA] != ELFDATA2LSB
  || ehdr->e_type != ET_REL
  || ehdr->e_machine != EM_RISCV
  || ehdr->e_ehsize != sizeof(*ehdr)
  || ehdr->e_shentsize != sizeof(Elf64_Shdr)
  || ehdr->e_flags & ~(uint32_t)(EF_RISCV_RVC | EF_RISCV_FLOAT_ABI_SINGLE)
  ) {
    FATAL("File %s does not contain 64-bit little-endian RISCV code", path);
  }
  uint32_t e_shnum = ehdr->e_shnum;
  if (ehdr->e_shoff > sz || (sz - ehdr->e_shoff) / sizeof(Elf64_Shdr) < e_shnum) {
    FATAL("File %s is too small to contain %u ELF section headers", path, (unsigned)e_shnum);
  }
  dst->path = path;
  dst->ehdr = ehdr;
  struct Elf64_Shdr* sects = (Elf64_Shdr*)(buffer + ehdr->e_shoff);
  dst->sects = sects;
  dst->file_size = sz;

  struct Elf64_Shdr* symtab = NULL;
  for (struct Elf64_Shdr* itr = sects, *end = sects + e_shnum; itr != end; ++itr) {
    if (itr->sh_type == SHT_SYMTAB) {
      if (symtab) FATAL("File %s contains multiple symbol tables", path);
      symtab = itr;
    }
  }
  if (symtab && symtab->sh_size) {
    if (symtab->sh_entsize != sizeof(struct Elf64_Sym)) {
      FATAL("File %s has unexpected ELF symbol size", path);
    }
    uint64_t n_syms = symtab->sh_size / sizeof(struct Elf64_Sym);
    if (symtab->sh_offset > sz || (sz - symtab->sh_offset) / sizeof(struct Elf64_Sym) < n_syms) {
      FATAL("File %s is too small to contain %llu ELF symbols", path, (long long unsigned)n_syms);
    }
    dst->symtab = symtab;
    dst->syms = (Elf64_Sym*)(buffer + symtab->sh_offset);
    uint32_t n_global = 0;
    for (Elf64_Sym* itr = dst->syms, *end = itr + n_syms; itr != end; ++itr) {
      itr->st_other &=~ (STO_SYM_WANTED_REGULAR | STO_SYM_WANTED_GP_RELOC);
      if (itr->st_shndx == SHN_UNDEF) {
        itr->st_value = 0; // Will change to non-zero when we find the definition
      } else if ((itr->st_info >> 4) == STB_GLOBAL && itr->st_name) {
        n_global += 1;
      }
    }
    *n_global_out += n_global;
  } else {
    static const Elf64_Shdr no_symtab = {0};
    dst->symtab = &no_symtab;
    dst->syms = NULL;
  }

  close(fd);
  return dst;
}

static const char* sym_name(input_file_t* f, const Elf64_Sym* sym) {
  if (sym->st_name && f->symtab->sh_link < f->ehdr->e_shnum) {
    uint64_t str_base = f->sects[f->symtab->sh_link].sh_offset;
    if (str_base < f->file_size && sym->st_name < (f->file_size - str_base)) {
      return (const char*)f->ehdr + str_base + sym->st_name;
    }
  }
  return "?";
}

static const char* sect_name(input_file_t* f, const Elf64_Shdr* sect) {
  if (sect->sh_name && f->ehdr->e_shstrndx < f->ehdr->e_shnum) {
    uint64_t str_base = f->sects[f->ehdr->e_shstrndx].sh_offset;
    if (str_base < f->file_size && sect->sh_name < (f->file_size - str_base)) {
      return (const char*)f->ehdr + str_base + sect->sh_name;
    }
  }
  return "?";
}

static int sort_rela_ascending_offset(const void* lhs_, const void* rhs_) {
  const struct Elf64_Rela* lhs = (const struct Elf64_Rela*)lhs_;
  const struct Elf64_Rela* rhs = (const struct Elf64_Rela*)rhs_;
  return (lhs->r_offset > rhs->r_offset) - (lhs->r_offset < rhs->r_offset);
}

static int sort_u64_ascending(const void* lhs, const void* rhs) {
  uint64_t lval = *(const uint64_t*)lhs;
  uint64_t rval = *(const uint64_t*)rhs;
  return (lval > rval) - (lval < rval);
}

static int ceil_log2(uint32_t x) {
  int n = (int)(sizeof(unsigned int) * __CHAR_BIT__ - 1) ^ __builtin_clz(x | 1);
  return n + ((x & (x - 1u)) != 0);
}

#define RVC_INSN_NOP 1
#define RV_INSN_NOP 0x13

static uint64_t trim_nops(char* contents, uint64_t pos, uint64_t size) {
  uint64_t result = pos;
  while (pos < size) {
    uint8_t x = (uint8_t)contents[pos];
    if ((x & 3) != 3) {
      pos += 2;
      if (x == (uint8_t)RVC_INSN_NOP && pos <= size && (contents + pos)[-1] == (char)(uint8_t)(RVC_INSN_NOP >> 8)) {
        continue;
      }
    } else {
      pos += 4;
      if (x == (uint8_t)RV_INSN_NOP && pos <= size && (contents + pos)[-3] == (char)(uint8_t)(RV_INSN_NOP >> 8)) {
        continue;
      }
    }
    result = pos;
  }
  return result;
}

static struct Elf64_Rela* final_reloc_before(struct Elf64_Rela* relocs, uint32_t n_reloc, uint32_t pos) {
  // Want: result[0].offset < pos <= result[1].offset
  if (pos <= (uint32_t)relocs->r_offset) {
    return NULL;
  }
  if ((uint32_t)((relocs + n_reloc)[-1].r_offset) < pos) {
    return relocs + n_reloc - 1;
  }
  // Invariants: relocs[0].offset < pos, pos <= relocs[n_reloc - 1].offset
  while (n_reloc >= 2) {
    uint32_t mid = n_reloc / 2;
    if ((uint32_t)relocs[mid].r_offset < pos) {
      relocs += mid;
      n_reloc -= mid;
    } else {
      n_reloc = mid;
    }
  }
  return relocs;
}

static struct Elf64_Rela* find_pcrel_hi(struct Elf64_Rela* relocs, uint32_t n_reloc, uint32_t pos) {
  struct Elf64_Rela* itr = final_reloc_before(relocs, n_reloc, pos);
  if (itr) ++itr; else itr = relocs;
  for (struct Elf64_Rela* end = relocs + n_reloc; itr < end && itr->r_offset == pos; ++itr) {
    if ((itr->r_info & (0xffffffff - R_RISCV_RELAX_MARKER)) == R_RISCV_PCREL_HI20) {
      return itr;
    }
  }
  return NULL;
}

static void want_sym(linker_ctx_t* ctx, input_file_t* f, uint32_t idx, uint16_t why) {
  Elf64_Sym* sym;
  for (;;) {
    sym = &f->syms[idx];
    uint16_t old_wanted = sym->st_other;
    if ((old_wanted | why) == old_wanted) return;
    sym->st_other = old_wanted | why;
    if (sym->st_shndx != SHN_UNDEF) break;
    uint64_t st_value = sym->st_value;
    if (st_value) { non_local_sym:
      f = ctx->input_files + (st_value >> 32);
      idx = (uint32_t)st_value;
      continue;
    }
    if (sym->st_name && f->symtab->sh_link < f->ehdr->e_shnum) {
      uint64_t str_base = f->sects[f->symtab->sh_link].sh_offset;
      if (str_base < f->file_size && sym->st_name < (f->file_size - str_base)) {
        sym->st_value = st_value = globals_lookup(ctx, (const char*)f->ehdr + str_base + sym->st_name);
        goto non_local_sym;
      }
    }
    FATAL("File %s has unresolved symbol with invalid name", f->path);
  }

  // Go from symbol to section
  idx = sym->st_shndx;
  uint32_t e_shnum = f->ehdr->e_shnum;
  if (idx == SHN_ABS || idx >= e_shnum) {
    FATAL("File %s has %s symbol %s", f->path, idx == SHN_ABS ? "absolute" : "out of bounds", sym_name(f, sym));
  }

  section_xtra_t* sx = &ctx->sections[f->first_section + idx];
  uint32_t sx_render_order = sx->render_order;
  if (sx_render_order) {
    // Already seen this section, so we're done (other than maybe moving from SECTION_RENDER_ORDER_DATA to SECTION_RENDER_ORDER_GP)
    if ((why & STO_SYM_WANTED_GP_RELOC) && (sx_render_order >= SECTION_RENDER_ORDER_DATA)) {
      sx->render_order = sx_render_order ^ SECTION_RENDER_ORDER_DATA ^ SECTION_RENDER_ORDER_GP ^ (7u << SECTION_RENDER_ORDER_ALIGN_SHIFT);
    }
    return;
  }
  // Compute the render order (visitation order in low bits, then alignment, then overall category)
  sx_render_order = ctx->n_rendered_sections++;
  Elf64_Shdr* sect = &f->sects[idx];
  if (sect->sh_addralign > 64) {
    FATAL("File %s contains section %s with required alignment %llu greater than maximum supported 64", f->path, sect_name(f, sect), (long long unsigned)sect->sh_addralign);
  }
  if (sect->sh_size != 0) {
    if (sect->sh_offset > f->file_size || (f->file_size - sect->sh_offset) < sect->sh_size) {
      FATAL("File %s contains section %s with content beyond end of file", f->path, sect_name(f, sect));
    }
  }
  uint64_t sh_flags = sect->sh_flags;
  sh_flags &=~ (uint64_t)(SHF_RELAXABLE_RELOCS | SHF_SORTED_RELOCS);
  sect->sh_flags = sh_flags;
  if (sh_flags & SHF_EXECINSTR) {
    sx_render_order ^= SECTION_RENDER_ORDER_CODE;
    uint32_t ilen = (f->ehdr->e_flags & EF_RISCV_RVC) ? 2 : 4;
    if (sect->sh_addralign < ilen) {
      sect->sh_addralign = ilen;
    }
  } else {
    sx_render_order ^= SECTION_RENDER_ORDER_DATA ^ ((uint32_t)ceil_log2(sect->sh_addralign) ^ 7u) << SECTION_RENDER_ORDER_ALIGN_SHIFT;
    if (why & STO_SYM_WANTED_GP_RELOC) {
      sx_render_order ^= SECTION_RENDER_ORDER_DATA ^ SECTION_RENDER_ORDER_GP ^ (7u << SECTION_RENDER_ORDER_ALIGN_SHIFT);
    }
  }
  sx->render_order = sx_render_order;

  if (sx->relocs_section_index == 0) {
    // Section has no relocations, so we're done.
    return;
  }

  const Elf64_Shdr* rsect = &f->sects[sx->relocs_section_index];
  if (rsect->sh_type != SHT_RELA || rsect->sh_entsize != sizeof(struct Elf64_Rela)) {
    FATAL("File %s uses unexpected format of relocations in %s", f->path, sect_name(f, rsect));
  }
  uint32_t n_reloc = rsect->sh_size / sizeof(struct Elf64_Rela);
  if (rsect->sh_offset > f->file_size || (f->file_size - rsect->sh_offset) < n_reloc * sizeof(struct Elf64_Rela)) {
    FATAL("File %s has relocation section %s pointing beyond the end of the file", f->path, sect_name(f, rsect));
  }
  uint64_t rmaxpos = 0;
  for (struct Elf64_Rela* itr = (struct Elf64_Rela*)((char*)f->ehdr + rsect->sh_offset), *end = itr + n_reloc; itr != end; ++itr) {
    uint32_t kind = (uint32_t)itr->r_info;
    uint16_t inner_why = STO_SYM_WANTED_REGULAR;
    uint64_t rlen = 4;
    uint32_t rsym = (uint32_t)(itr->r_info >> 32);
    switch (kind) {
    case R_RISCV_NONE:
      continue;
    case R_RISCV_BRANCH:
    case R_RISCV_JAL:
      break;
    case R_RISCV_CALL:
      // Normalise to R_RISCV_CALL_PLT
      itr->r_info += R_RISCV_CALL_PLT - R_RISCV_CALL;
      // fallthrough
    case R_RISCV_CALL_PLT:
      rlen = 8;
      break;
    case R_RISCV_PCREL_HI20:
      sh_flags |= SHF_SORTED_RELOCS;
      inner_why |= STO_SYM_WANTED_GP_RELOC;
      break;
    case R_RISCV_PCREL_LO12_I:
    case R_RISCV_PCREL_LO12_S:
      sh_flags |= SHF_SORTED_RELOCS;
      break;
    case R_RISCV_ADD32:
    case R_RISCV_SUB32:
      break;
    case R_RISCV_ALIGN:
      sh_flags |= SHF_RELAXABLE_RELOCS | SHF_SORTED_RELOCS;
      rlen = itr->r_addend;
      break;
    case R_RISCV_RVC_BRANCH:
    case R_RISCV_RVC_JUMP:
      rlen = 2;
      break;
    case R_RISCV_RELAX:
      sh_flags |= SHF_RELAXABLE_RELOCS | SHF_SORTED_RELOCS;
      continue;
    default:
      FATAL("File %s has unsupported relocation kind %u in section %s", f->path, (unsigned)kind, sect_name(f, rsect));
      break;
    }
    rlen += itr->r_offset;
    if (rlen > rmaxpos) {
      rmaxpos = rlen;
    }
    if (rsym) {
      if (rsym >= f->symtab->sh_size / sizeof(struct Elf64_Sym)) {
        FATAL("File %s has relocation in section %s with out of bounds symbol index", f->path, sect_name(f, rsect));
      }
      want_sym(ctx, f, rsym, inner_why);
    }
  }
  if (rmaxpos > sect->sh_size) {
    FATAL("File %s has section %s with out of bounds relocations", f->path, sect_name(f, sect));
  }
  sect->sh_flags = sh_flags;
  if (sh_flags & SHF_EXECINSTR) {
    sect->sh_size = trim_nops((char*)f->ehdr + sect->sh_offset, rmaxpos, sect->sh_size);
  }
  if (sh_flags & SHF_SORTED_RELOCS) {
    // Stable sort relocs: annotate offset with original index
    struct Elf64_Rela* relocs = (struct Elf64_Rela*)((char*)f->ehdr + rsect->sh_offset);
    for (uint32_t i = 0; i < n_reloc; ++i) {
      struct Elf64_Rela* r = relocs + i;
      uint32_t kind = (uint32_t)r->r_info;
      if (r->r_offset != (uint32_t)r->r_offset) {
        FATAL("File %s has relocation in section %s with offset larger than 32 bits", f->path, sect_name(f, rsect));
      }
      r->r_offset = (r->r_offset << 32) | (kind == R_RISCV_RELAX ? 0 : i + 1);
    }
    qsort(relocs, n_reloc, sizeof(*relocs), sort_rela_ascending_offset);
    // Restore offsets, merge R_RISCV_RELAX onto affected relocations.
    uint64_t prev_offset = ~0u;
    bool prev_relaxed = false;
    for (uint32_t i = 0; i < n_reloc; ++i) {
      struct Elf64_Rela* r = relocs + i;
      uint64_t offset = r->r_offset >> 32;
      uint32_t kind = (uint32_t)r->r_info;
      r->r_offset = offset;
      if (offset != prev_offset) {
        prev_offset = offset;
        prev_relaxed = false;
      }
      switch (kind) {
      case R_RISCV_RELAX:
        r->r_info = R_RISCV_NONE;
        prev_relaxed = true;
        break;
      case R_RISCV_PCREL_HI20:
      case R_RISCV_CALL_PLT:
        if (prev_relaxed) {
          r->r_info |= R_RISCV_RELAX_MARKER;
        }
        break;
      }
    }
    // Resolve PCREL_LO12.
    for (uint32_t i = 0; i < n_reloc; ++i) {
      struct Elf64_Rela* r = relocs + i;
      uint32_t kind = (uint32_t)r->r_info;
      switch (kind) {
      case R_RISCV_PCREL_LO12_I:
      case R_RISCV_PCREL_LO12_S: {
        if (r->r_addend != 0) {
          FATAL("File %s has pcrel_lo relocation in section %s with non-zero addend", f->path, sect_name(f, sect));
        }
        const struct Elf64_Sym* hi_sym = &f->syms[r->r_info >> 32];
        if (hi_sym->st_shndx != idx) {
          FATAL("File %s has pcrel_lo relocation in section %s referencing a symbol in a different section", f->path, sect_name(f, sect));
        }
        struct Elf64_Rela* hi = find_pcrel_hi(relocs, n_reloc, hi_sym->st_value);
        if (!hi) {
          FATAL("File %s has pcrel_lo relocation in section %s without matching pcrel_hi at %u", f->path, sect_name(f, sect), (unsigned)hi_sym->st_value);
        }
        r->r_info = kind + ((hi - relocs) << 32);
        break; }
      }
    }
  }
}

static uint64_t* calculate_section_order(linker_ctx_t* ctx, uint32_t n_sections) {
  uint64_t* arr = (uint64_t*)malloc(sizeof(uint64_t) * ctx->n_rendered_sections);
  section_xtra_t* sections = ctx->sections;
  for (uint32_t i = 0; i < n_sections; ++i) {
    uint32_t render_order = sections[i].render_order;
    if (render_order) {
      arr[render_order & ((1u << SECTION_RENDER_ORDER_ALIGN_SHIFT) - 1u)] = (((uint64_t)render_order) << 32) + i;
    }
  }

  qsort(arr, ctx->n_rendered_sections, sizeof(uint64_t), sort_u64_ascending);

  // Align first data section to 64 bytes, to separate it from code sections
  for (uint32_t i = 0; i < ctx->n_rendered_sections; ++i) {
    if (arr[i] >= (((uint64_t)SECTION_RENDER_ORDER_GP) << 32)) {
      i = (uint32_t)arr[i];
      input_file_t* f = ctx->input_files + sections[i].file_index;
      f->sects[i - f->first_section].sh_addralign = 64;
      break;
    }
  }

  return arr;
}

static uint64_t layout_init_stub(linker_ctx_t* ctx) {
  uint64_t pos = 0;
  if (ctx->ctx_flags & CTX_FLAG_WANT_GP) {
    pos += 4; // for the auipc
    // TODO maybe 4 more if need addi
  }
  return pos + (ctx->ctx_flags & CTX_FLAG_SEEN_RVC) ? 14 : 20;
}

typedef enum render_outcome_e {
  render_outcome_ok,
  render_outcome_need_relayout,
  render_outcome_failed,
} render_outcome_e;

static uint64_t sym_position(linker_ctx_t* ctx, input_file_t* f, uint32_t idx) {
  const Elf64_Sym* sym = &f->syms[idx];
  while (sym->st_shndx == SHN_UNDEF) {
    f = ctx->input_files + (sym->st_value >> 32);
    sym = &f->syms[(uint32_t)sym->st_value];
  }
  const Elf64_Shdr* sect = &f->sects[sym->st_shndx];
  if (sect->sh_flags & SHF_RELAXABLE_RELOCS) {
    section_xtra_t* sx = &ctx->sections[f->first_section + sym->st_shndx];
    struct Elf64_Shdr* rsect = &f->sects[sx->relocs_section_index];
    uint32_t n_reloc = rsect->sh_size / sizeof(struct Elf64_Rela);
    struct Elf64_Rela* relocs = (struct Elf64_Rela*)((char*)f->ehdr + rsect->sh_offset);
    uint64_t st_value = sym->st_value;
    struct Elf64_Rela* r = final_reloc_before(relocs, n_reloc, st_value);
    uint64_t adj = r ? r->r_offset >> 32 : 0;
    return sect->sh_addr + st_value - adj;
  } else {
    return sect->sh_addr + sym->st_value;
  }
}

static uint32_t imm_i(uint32_t x) {
  return x << 20;
}

static uint32_t imm_s(uint32_t x) {
  return ((x & 0x1f) << 7) + ((x & 0xfe0) << 20);
}

static uint32_t imm_b(uint32_t x) {
  return ((x & 0x800) >> 4) + ((x & 0x1e) << 7)
    + ((x & 0x7e0) << 20) + ((x & 0x1000) << 19);
}

static uint32_t imm_j(uint32_t x) {
  return (x & 0xff000) + ((x & 0x800) << 9)
    + ((x & 0x7fe) << 20) + ((x & 0x100000) << 11);
}

static uint16_t imm_cb(uint16_t x) {
  return ((x & 0x20) >> 3) + ((x & 0x6) << 2) + ((x & 0xc0) >> 1)
    + ((x & 0x18) << 7) + ((x & 0x100) << 4);
}

static uint16_t imm_cj(uint16_t x) {
  return ((x & 0x20) >> 3) + ((x & 0xe) << 2) + ((x & 0x80) >> 1)
    + ((x & 0xb40) << 1) + ((x & 0x400) >> 2) + ((x & 0x10) << 7);
}

#define S_OK(x, n) ((uint32_t)((int32_t)(x) >> ((n) - 1)) + 1u <= 1u)

static render_outcome_e render_init_stub(linker_ctx_t* ctx, char* rendered) {
  uint32_t pos = 0;
  if (ctx->ctx_flags & CTX_FLAG_WANT_GP) {
    FATAL("TODO: render gp init");
  }
  uint32_t delta_pos = sym_position(ctx, ctx->input_files + (ctx->root_sym >> 32), (uint32_t)ctx->root_sym) - pos;
  if (!S_OK(delta_pos, 21)) {
    FATAL("TODO: relayout");
  }
  *(uint32_t*)(rendered + pos) = imm_j(delta_pos) + 0xef; // call
  pos += 4;
  if (ctx->ctx_flags & CTX_FLAG_SEEN_RVC) {
    memcpy(rendered + pos,
      "\x01\x46"     // c.li a2, 0
      "\xaa\x85"     // c.mv a1, a0
      "\x21\x45"     // c.li a0, 8
      "\x73\x00\x00" // ecall
      , 10);
  } else {
    memcpy(rendered + pos,
      "\x13\x06\x00\x00" // li a2, 0
      "\x93\x05\x05\x00" // mv a1, a0
      "\x13\x05\x80\x00" // li a0, 8
      "\x73\x00\x00"     // ecall
      , 16);
  }
  return render_outcome_ok;
}

static uint64_t layout_section(linker_ctx_t* ctx, uint64_t pos, uint32_t section_idx, uint64_t* render_slack) {
  section_xtra_t* sx = &ctx->sections[section_idx];
  input_file_t* f = &ctx->input_files[sx->file_index];
  struct Elf64_Shdr* shdr = &f->sects[section_idx - f->first_section];
  {
    uint64_t align = shdr->sh_addralign;
    if (align > 1) {
      align -= 1;
      pos = (pos + align) &~ align;
    }
  }
  shdr->sh_addr = pos;
  uint64_t size_decrease = 0;
  if (shdr->sh_flags & SHF_RELAXABLE_RELOCS) {
    struct Elf64_Shdr* rsect = &f->sects[sx->relocs_section_index];
    uint32_t n_reloc = rsect->sh_size / sizeof(struct Elf64_Rela);
    for (struct Elf64_Rela* itr = (struct Elf64_Rela*)((char*)f->ehdr + rsect->sh_offset), *end = itr + n_reloc; itr != end; ++itr) {
      uint32_t kind = (uint32_t)itr->r_info;
      uint32_t offset = (uint32_t)itr->r_offset;
      switch (kind) {
      case R_RISCV_PCREL_HI20 | R_RISCV_RELAX_MARKER:
      case R_RISCV_CALL_PLT | R_RISCV_RELAX_MARKER:
        size_decrease += 4;
        break;
      case R_RISCV_ALIGN: {
        uint64_t apos = pos + offset - size_decrease;
        uint32_t align = (uint32_t)itr->r_addend;
        uint64_t mask = (1ull << ceil_log2(align)) - 1u;
        uint64_t bpos = (apos + mask) &~ mask;
        size_decrease += align - (bpos - apos);
        break; }
      }
      itr->r_offset = offset + (size_decrease << 32);
    }
  }
  pos += shdr->sh_size - size_decrease;
  if (size_decrease > *render_slack) {
    *render_slack = size_decrease;
  }
  return pos;
}

static void rewrite_align(uint16_t* where, uint32_t rpos, uint32_t length) {
  if ((length & 2) && (rpos & 2)) {
    *where++ = RVC_INSN_NOP;
    rpos += 2;
    length -= 2;
  }
  while (length >= 4) {
    *where++ = (uint16_t)RV_INSN_NOP;
    *where++ = (uint16_t)(RV_INSN_NOP >> 16);
    rpos += 4;
    length -= 4;
  }
  if (length & 2) {
    *where = RVC_INSN_NOP;
  }
}

static render_outcome_e render_section(linker_ctx_t* ctx, char* rendered, uint32_t section_idx) {
  section_xtra_t* sx = &ctx->sections[section_idx];
  input_file_t* f = &ctx->input_files[sx->file_index];
  struct Elf64_Shdr* shdr = &f->sects[section_idx - f->first_section];
  uint32_t pos = shdr->sh_addr;
  render_outcome_e outcome = render_outcome_ok;
  memcpy(rendered + pos, (const char*)f->ehdr + shdr->sh_offset, shdr->sh_size);
  if (sx->relocs_section_index != 0) {
    // Apply relocations
    const Elf64_Shdr* rsect = &f->sects[sx->relocs_section_index];
    uint32_t n_reloc = rsect->sh_size / sizeof(struct Elf64_Rela);
    uint32_t size_decrease = 0;
    struct Elf64_Rela* relocs = (struct Elf64_Rela*)((char*)f->ehdr + rsect->sh_offset);
    for (struct Elf64_Rela* itr = relocs, *end = itr + n_reloc; itr != end; ++itr) {
      uint32_t kind = (uint32_t)itr->r_info;
      uint32_t rpos = pos + (uint32_t)itr->r_offset;
      uint32_t* rptr = (uint32_t*)(rendered + rpos);
      uint16_t* rptr16 = (uint16_t*)rptr;
      rpos -= size_decrease;
      switch (kind) {
      case R_RISCV_NONE:
        break;
      case R_RISCV_BRANCH:
        *rptr = (*rptr & 0x1fff07f) + imm_b(sym_position(ctx, f, itr->r_info >> 32) + itr->r_addend - rpos);
        break;
      case R_RISCV_JAL:
        *rptr = (*rptr & 0xfff) + imm_j(sym_position(ctx, f, itr->r_info >> 32) + itr->r_addend - rpos);
        break;
      // TODO R_RISCV_CALL_PLT
      case R_RISCV_PCREL_HI20:
        *rptr = (*rptr & 0xfff) + ((sym_position(ctx, f, itr->r_info >> 32) + itr->r_addend - rpos + 0x800) & 0xfffff000);
        break;
      case R_RISCV_PCREL_LO12_I:
      case R_RISCV_PCREL_LO12_S: {
        struct Elf64_Rela* hi = &relocs[itr->r_info >> 32];
        uint64_t target = sym_position(ctx, f, hi->r_info >> 32) + hi->r_addend;
        if (hi->r_info & R_RISCV_RELAX_MARKER) {
          // TODO
          hi->r_info -= R_RISCV_RELAX_MARKER;
          outcome = render_outcome_need_relayout;
        } else {
          uint32_t hi_rpos = pos + (uint32_t)hi->r_offset;
          if (hi != relocs) hi_rpos -= (uint32_t)(hi[-1].r_offset >> 32);
          uint32_t delta = target - hi_rpos;
          if (kind == R_RISCV_PCREL_LO12_I) {
            *rptr = (*rptr & 0xfffff) + imm_i(delta);
          } else {
            *rptr = (*rptr & 0x1fff07f) + imm_s(delta);
          }
        }
        break; }
      case R_RISCV_ADD32:
        *rptr += sym_position(ctx, f, itr->r_info >> 32) + itr->r_addend;
        break;
      case R_RISCV_SUB32:
        *rptr -= sym_position(ctx, f, itr->r_info >> 32) + itr->r_addend;
        break;
      case R_RISCV_ALIGN: {
        uint32_t trim = (itr->r_offset >> 32) - size_decrease;
        if (trim) {
          rewrite_align((uint16_t*)((char*)rptr + trim), rpos, itr->r_addend - trim);
        }
        break; }
      case R_RISCV_RVC_BRANCH:
        *rptr16 = (*rptr16 & 0xe383) + imm_cb(sym_position(ctx, f, itr->r_info >> 32) + itr->r_addend - rpos);
        break;
      case R_RISCV_RVC_JUMP:
        *rptr16 = (*rptr16 & 0xe003) + imm_cj(sym_position(ctx, f, itr->r_info >> 32) + itr->r_addend - rpos);
        break;
      case R_RISCV_CALL_PLT | R_RISCV_RELAX_MARKER: {
        // AUIPC, JALR -> JAL
        uint32_t delta = sym_position(ctx, f, itr->r_info >> 32) + itr->r_addend - rpos;
        rptr[1] = (rptr[1] & 0xfff) + imm_j(delta) + 8;
        if (!S_OK(delta, 21)) {
          itr->r_info -= R_RISCV_RELAX_MARKER;
          outcome = render_outcome_need_relayout;
        }
        break; }
      case R_RISCV_PCREL_HI20 | R_RISCV_RELAX_MARKER:
        // AUIPC -> nothing
        break;
      default:
        FATAL("TODO: render relocation kind %u", (unsigned)kind);
      }
      size_decrease = (uint32_t)(itr->r_offset >> 32);
    }
    if (size_decrease) {
      // If there were relaxations, apply all the byte range deletions.
      uint32_t cut = 0;
      size_decrease = 0;
      rendered += pos;
      for (const struct Elf64_Rela* itr = relocs, *end = itr + n_reloc; itr != end; ++itr) {
        uint32_t next_size_decrease = (uint32_t)(itr->r_offset >> 32);
        if (size_decrease != next_size_decrease) {
          uint32_t next_cut = (uint32_t)itr->r_offset;
          if (size_decrease != 0 && cut != next_cut) {
            memmove(rendered + cut - size_decrease, rendered + cut, next_cut - cut);
          }
          cut = next_cut - size_decrease + next_size_decrease;
          size_decrease = next_size_decrease;
        }
      }
      memmove(rendered + cut - size_decrease, rendered + cut, (uint32_t)shdr->sh_size - cut);
      memset(rendered + shdr->sh_size - size_decrease, 0, size_decrease);
    }
  }
  return outcome;
}

static void emit_bytes(uint8_t* src, uint32_t n, FILE* f) {
  if (n) {
    uint32_t i = 0;
    uint8_t b;
    for (;;) {
      b = src[i];
      if (++i >= n) break;
      fprintf(f, "0x%02x, ", b);
      if (!(i & 127)) fprintf(f, "\n");
    }
    fprintf(f, "0x%02x\n", b);
  }
}

int main(int argc, const char** argv) {
  linker_ctx_t ctx;

  ctx.input_files = (input_file_t*)calloc((size_t)argc, sizeof(input_file_t));
  ctx.ctx_flags = 0;
  uint32_t n_input_files = 0;
  uint64_t n_sections = 0;
  uint64_t n_symbols = 0;
  for (int i = 1; i < argc; ++i) {
    const char* arg = argv[i];
    input_file_t* f = read_input_elf(ctx.input_files + n_input_files, arg, &ctx.globals.mask);
    f->first_section = n_sections;
    f->first_symbol = n_symbols;
    n_sections += f->ehdr->e_shnum;
    n_symbols += f->symtab->sh_size / sizeof(struct Elf64_Sym);
    ++n_input_files;
    if (f->ehdr->e_flags & EF_RISCV_RVC) {
      ctx.ctx_flags |= CTX_FLAG_SEEN_RVC;
    }
  }
  if (!n_input_files) FATAL("No input files specified");
  ctx.n_input_files = n_input_files;
  ctx.n_rendered_sections = 0;
  ctx.sections = calloc(n_sections, sizeof(section_xtra_t));
  ctx.globals.mask = (1u << ceil_log2(ctx.globals.mask + (ctx.globals.mask >> 2) + 1)) - 1;
  ctx.globals.entries = calloc(ctx.globals.mask + 1u, sizeof(uint64_t));

  // Associate relocation sections with the section they act upon
  for (uint32_t i = 0; i < n_input_files; ++i) {
    input_file_t* f = &ctx.input_files[i];
    for (uint32_t itr = f->first_section, end = itr + f->ehdr->e_shnum; itr != end; ++itr) {
      ctx.sections[itr].file_index = i;
    }
    const Elf64_Shdr* sects = f->sects;
    const Elf64_Shdr* end = sects + f->ehdr->e_shnum;
    for (const Elf64_Shdr* itr = sects; itr != end; ++itr) {
      if (itr->sh_type == SHT_REL || itr->sh_type == SHT_RELA) {
        if (itr->sh_info < f->ehdr->e_shnum) {
          section_xtra_t* target = ctx.sections + f->first_section + itr->sh_info;
          if (target->relocs_section_index) {
            FATAL("Section %s in %s has too many relocation lists (e.g. both %s and %s)", sect_name(f, f->sects + itr->sh_info), f->path, sect_name(f, itr), sect_name(f, f->sects + target->relocs_section_index));
          }
          target->relocs_section_index = itr - sects;
        }
      }
    }
  }

  // Populate globals hash table
  for (uint32_t i = 0; i < n_input_files; ++i) {
    input_file_t* f = ctx.input_files + i;
    const Elf64_Shdr* symtab = f->symtab;
    uint64_t n_file_symbols = symtab->sh_size / sizeof(struct Elf64_Sym);
    if (symtab->sh_info < n_file_symbols && symtab->sh_link < f->ehdr->e_shnum) {
      const Elf64_Sym* syms = f->syms;
      const Elf64_Sym* end = syms + n_file_symbols;
      uint64_t str_base = f->sects[symtab->sh_link].sh_offset;
      for (const Elf64_Sym* itr = syms + symtab->sh_info; itr != end; ++itr) {
        if (itr->st_shndx != SHN_UNDEF && (itr->st_info >> 4) == STB_GLOBAL && itr->st_name) {
          if (str_base < f->file_size && itr->st_name < (f->file_size - str_base)) {
            uint32_t hash = str_hash((const char*)f->ehdr + str_base + itr->st_name);
            uint64_t sidx = f->first_symbol + (itr - syms);
            table_insert(&ctx.globals, hash + (sidx << 32));
          }
        }
      }
    }
  }

  // Look for root function symbol, trace what we need from there
  ctx.root_sym = globals_lookup(&ctx, "entry");
  want_sym(&ctx, ctx.input_files + (ctx.root_sym >> 32), (uint32_t)ctx.root_sym, STO_SYM_WANTED_REGULAR);

  uint64_t* render_order = calculate_section_order(&ctx, n_sections);
  uint32_t n_rendered_sections = ctx.n_rendered_sections;

  uint64_t rendered_size;
  uint64_t render_slack;
  char* rendered = NULL;
  for (;;) {
    rendered_size = layout_init_stub(&ctx);
    render_slack = 0;
    for (uint32_t i = 0; i < n_rendered_sections; ++i) {
      rendered_size = layout_section(&ctx, rendered_size, (uint32_t)render_order[i], &render_slack);
    }
    rendered = realloc(rendered, rendered_size + render_slack);
    memset(rendered, 0, rendered_size);
    render_outcome_e outcome = render_init_stub(&ctx, rendered);
    for (uint32_t i = 0; i < n_rendered_sections; ++i) {
      render_outcome_e o2 = render_section(&ctx, rendered, (uint32_t)render_order[i]);
      if (o2 > outcome) outcome = o2;
    }
    if (outcome == render_outcome_ok) break;
    if (outcome == render_outcome_need_relayout) continue;
    FATAL("Failed to render");
  }

  printf("Rendered size is %u bytes\n", (unsigned)rendered_size);

  int fd = open("link.out", O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0) FATAL("Could not open output file");
  if (!write_all(fd, rendered, rendered_size)) FATAL("Could not write to output file");
  close(fd);

  FILE* f = fopen("link.h", "w");
  if (!f) FATAL("Could not open output file");
  emit_bytes((uint8_t*)rendered, rendered_size, f);
  fclose(f);

  free(rendered);
  free(render_order);
  free(ctx.globals.entries);
  free(ctx.sections);
  for (uint32_t i = 0; i < n_input_files; ++i) {
    free((void*)ctx.input_files[i].ehdr);
  }
  free(ctx.input_files);

  return 0;
}
